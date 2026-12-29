#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <img_converters.h>
#include <esp_timer.h>
#include "camera_setup.h"
#include "renderer.h"
#include "screen.h"
#include "samples.h"

namespace {
constexpr int sdSelect = 21;
const char* const styles[] = {"ANIME", "LINES", "CEL"};
constexpr int maxJpeg = 48 * 1024;
constexpr int frameBytes = Anime::pixels * sizeof(uint16_t);

// One job owns the buffers until display and SD operations have completed.
// Each queue transfers ownership to the next task.
struct Job {
  char command;
  uint8_t style;
  bool live;
  const char* error;
  uint32_t captureUs;
  uint32_t decodeUs;
  uint32_t renderUs;
  int evaluations;
};
QueueHandle_t toCapture, toRender, toOutput;
TaskHandle_t captureHandle, renderHandle, outputHandle;
SemaphoreHandle_t available;
uint16_t original[Anime::pixels], styled[Anime::pixels];
uint8_t jpegCopy[maxJpeg];
size_t jpegSize = 0;
bool live = false;
uint8_t mode = 0;
bool sdReady = false;

uint32_t elapsed(int64_t start) {
  return static_cast<uint32_t>(esp_timer_get_time() - start);
}

bool isQVGA(const uint8_t* data, size_t length) {
  if (length < 4 || data[0] != 0xff || data[1] != 0xd8) return false;
  size_t offset = 2;
  while (offset + 3 < length && data[offset++] == 0xff) {
    while (offset < length && data[offset] == 0xff) ++offset;
    if (length - offset < 3) return false;
    const uint8_t marker = data[offset++];
    const size_t size = (data[offset] << 8) | data[offset + 1];
    if (size < 2 || size > length - offset || marker == 0xda) return false;
    if (marker == 0xc0 && size >= 8) {
      const int h = (data[offset + 3] << 8) | data[offset + 4];
      const int w = (data[offset + 5] << 8) | data[offset + 6];
      return w == 320 && h == 240;
    }
    offset += size;
  }
  return false;
}

void loadImage(Job& job, const uint8_t* data, size_t size) {
  if (size > maxJpeg || !isQVGA(data, size)) {
    job.error = "Expected baseline 320x240 JPEG up to 48 KiB";
    return;
  }
  // Decode in scratch space so a bad capture cannot damage the last photo.
  const int64_t start = esp_timer_get_time();
  if (!jpg2rgb565(data, size, reinterpret_cast<uint8_t*>(styled), JPG_SCALE_2X)) {
    job.error = "JPEG decode failed; select a style to redraw the last good photo";
    if (jpegSize) Anime::apply(original, styled, mode);
    return;
  }
  memcpy(original, styled, frameBytes);
  memcpy(jpegCopy, data, size);
  jpegSize = size;
  live = job.command == 'c';
  job.decodeUs = elapsed(start);
}

void captureTask(void*) {
  bool ready = false;
  for (;;) {
    Job job{};
    xQueueReceive(toCapture, &job, portMAX_DELAY);
    if (job.command == 'c') {
      if (!ready) ready = initCamera() == ESP_OK;
      if (ready) {
        const int64_t start = esp_timer_get_time();
        camera_fb_t* fb = esp_camera_fb_get();
        job.captureUs = elapsed(start);
        if (fb) {
          loadImage(job, fb->buf, fb->len);
          esp_camera_fb_return(fb);
        } else {
          job.error = "No frame. Enable Camera and allow access, then send c again";
        }
      } else {
        job.error = "Camera initialization failed";
      }
    } else if (job.command == 'd') {
      loadImage(job, Samples::turtle, sizeof(Samples::turtle));
    } else if (job.command == 'p') {
      loadImage(job, Samples::park, sizeof(Samples::park));
    }
    if (!job.error && !jpegSize) job.error = "Capture a photo or send d first";
    job.live = live;
    if (!job.error && job.command >= '1' && job.command <= '3') mode = job.command - '1';
    job.style = mode;
    xQueueSend(toRender, &job, portMAX_DELAY);
  }
}

void benchmark() {
  uint64_t total = 0;
  volatile unsigned checksum = 0;
  for (int pass = 0; pass <= 4; ++pass) {
    const int64_t start = esp_timer_get_time();
    checksum += Anime::lines();
    if (pass) total += elapsed(start);
    delay(5);
  }
  Serial.printf("[BENCH] 4 frames after warmup | patch + INT8 + checksum mean=%uus checksum=%u\n",
                unsigned(total / 4), unsigned(checksum));
}

void renderTask(void*) {
  for (;;) {
    Job job{};
    xQueueReceive(toRender, &job, portMAX_DELAY);
    if (!job.error && job.command == 'b') {
      benchmark();
    } else if (!job.error && job.command != 's') {
      const int64_t start = esp_timer_get_time();
      job.evaluations = Anime::apply(original, styled, job.style);
      job.renderUs = elapsed(start);
    }
    xQueueSend(toOutput, &job, portMAX_DELAY);
  }
}

bool saveFile(const char* name, const uint8_t* data, size_t size) {
  File file = SD.open(name, FILE_WRITE);
  if (!file) return false;
  const size_t count = file.write(data, size);
  file.close();
  File verify = SD.open(name);
  const bool ok = verify && verify.size() == size && count == size;
  verify.close();
  if (!ok) SD.remove(name);
  return ok;
}

void savePair(const Job& job) {
  static unsigned sequence = 1;
  char source[24], print[24];
  do {
    snprintf(source, sizeof(source), "/IMG%04u.JPG", sequence);
    snprintf(print, sizeof(print), "/ART%04u.JPG", sequence++);
  } while (SD.exists(source) || SD.exists(print));

  // The ESP32 camera JPEG encoder expects RGB565 in wire byte order.
  for (auto& pixel : styled) pixel = __builtin_bswap16(pixel);
  uint8_t* jpeg = nullptr;
  size_t size = 0;
  const bool encoded = fmt2jpg(reinterpret_cast<uint8_t*>(styled), frameBytes,
                              Anime::width, Anime::height, PIXFORMAT_RGB565, 94, &jpeg, &size);
  for (auto& pixel : styled) pixel = __builtin_bswap16(pixel);
  if (!encoded || !size) {
    Serial.println("[SD] JPEG encoding failed.");
  } else if (!saveFile(source, jpegCopy, jpegSize)) {
    Serial.println("[SD] Original write failed.");
  } else if (!saveFile(print, jpeg, size)) {
    SD.remove(source);
    Serial.println("[SD] Artwork write failed. Retry with s.");
  } else {
    Serial.printf("[SD] %s %s saved %s (%u B) and %s (%u B)\n",
                  job.live ? "CAMERA" : "DEMO", styles[job.style], source,
                  unsigned(jpegSize), print, unsigned(size));
  }
  free(jpeg);
}

void outputTask(void*) {
  uint32_t times[8]{};
  unsigned cursor = 0, count = 0;
  for (;;) {
    Job job{};
    xQueueReceive(toOutput, &job, portMAX_DELAY);
    if (job.error) {
      Serial.printf("[ERROR] %s\n", job.error);
    } else if (job.command == 's') {
      if (!sdReady) sdReady = SD.begin(sdSelect, SPI);
      if (!sdReady) Serial.println("[SD] Mount failed. Preview is still available.");
      else savePair(job);
    } else if (job.command != 'b') {
      const char* source = job.live ? "CAMERA" : "DEMO";
      const int64_t start = esp_timer_get_time();
      Screen::show(original, styled, source, styles[job.style], job.style);
      const unsigned displayUs = elapsed(start);
      times[cursor] = job.renderUs;
      cursor = (cursor + 1) % 8;
      if (count < 8) ++count;
      uint64_t total = 0;
      for (unsigned i = 0; i < count; ++i) total += times[i];
      Serial.printf("[%s] %s | 320x240 -> 160x120 | %d model calls, %u MACs\n",
                    source, styles[job.style], job.evaluations, job.evaluations * Anime::macs);
      Serial.printf("capture=%uus decode=%uus anime=%uus mean[%u]=%uus LCD=%uus\n",
                    unsigned(job.captureUs), unsigned(job.decodeUs), unsigned(job.renderUs),
                    count, unsigned(total / count), displayUs);
    }
    Serial.println("[READY] c photo | 1 anime | 2 lines | 3 cel | s JPEG | d turtle | p park | b bench | m stats");
    xSemaphoreGive(available);
  }
}

void request(char command) {
  if (xSemaphoreTake(available, 0) != pdTRUE) {
    Serial.println("[BUSY] Wait for READY and retry.");
    return;
  }
  Job job{};
  job.command = command;
  if (command == 'c') Serial.println("[CAMERA] Waiting for a frame...");
  xQueueSend(toCapture, &job, portMAX_DELAY);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(700);
  Serial.println("\nInkAnime | XIAO ESP32S3 Sense | INT8 9-16-1 | FreeRTOS");
  Serial.printf("[MODEL] TFLite weights linked | static activations=%uB | JPEG QVGA DRAM\n",
                unsigned(sizeof(Anime::arena)));
  pinMode(sdSelect, OUTPUT);
  digitalWrite(sdSelect, HIGH);
  SPI.begin(7, 8, 9, sdSelect);
  Screen::begin();
  available = xSemaphoreCreateBinary();
  toCapture = xQueueCreate(1, sizeof(Job));
  toRender = xQueueCreate(1, sizeof(Job));
  toOutput = xQueueCreate(1, sizeof(Job));
  if (!available || !toCapture || !toRender || !toOutput ||
      xTaskCreatePinnedToCore(captureTask, "capture", 8192, nullptr, 3, &captureHandle, 0) != pdPASS ||
      xTaskCreatePinnedToCore(renderTask, "render", 5120, nullptr, 2, &renderHandle, 1) != pdPASS ||
      xTaskCreatePinnedToCore(outputTask, "output", 12288, nullptr, 1, &outputHandle, 1) != pdPASS) {
    Serial.println("[FATAL] FreeRTOS startup failed");
    for (;;) delay(1000);
  }
  xSemaphoreGive(available);
  request('d');
}

void loop() {
  if (Serial.available()) {
    const int key = tolower(Serial.read());
    if (key == 'm') {
      Serial.printf("CPU=%uMHz Flash(app)=%uB TFLite=%dB arena=%uB maps=%uB buffers=%uB heap_free=%uB\n",
                    unsigned(getCpuFrequencyMhz()), unsigned(ESP.getSketchSize()), AnimeModel::kFileBytes,
                    unsigned(sizeof(Anime::arena)), unsigned(sizeof(Anime::maps)),
                    unsigned(sizeof(original) + sizeof(styled) + sizeof(jpegCopy)), unsigned(ESP.getFreeHeap()));
      Serial.printf("stack free minimum: capture=%uB render=%uB output=%uB\n",
                    unsigned(uxTaskGetStackHighWaterMark(captureHandle)),
                    unsigned(uxTaskGetStackHighWaterMark(renderHandle)),
                    unsigned(uxTaskGetStackHighWaterMark(outputHandle)));
    } else if (key > 0 && strchr("cdp123sb", key)) {
      request(key);
    } else if (key > ' ') {
      Serial.println("c capture | d turtle | p park | 1 anime | 2 lines | 3 cel | s JPEG | b bench | m metrics");
    }
  }
  delay(15);
}
