#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "renderer.h"

namespace Screen {
constexpr int cs = 1, dc = 2, reset = 3;
constexpr int panelWidth = 240;
constexpr int panelHeight = 320;
constexpr uint16_t background = 0x10E4;
constexpr uint16_t colors[] = {0xFC50, 0xFFFF, 0x47BE};

// Five columns per character, least significant bit first.
constexpr uint8_t glyphs[][5] = {
    {126, 9, 9, 9, 126}, {127, 73, 73, 73, 54}, {62, 65, 65, 65, 34},
    {127, 65, 65, 34, 28}, {127, 73, 73, 73, 65}, {127, 9, 9, 9, 1},
    {62, 65, 73, 73, 122}, {127, 8, 8, 8, 127}, {0, 65, 127, 65, 0},
    {32, 64, 65, 63, 1}, {127, 8, 20, 34, 65}, {127, 64, 64, 64, 64},
    {127, 2, 12, 2, 127}, {127, 4, 8, 16, 127}, {62, 65, 65, 65, 62},
    {127, 9, 9, 9, 6}, {62, 65, 81, 33, 94}, {127, 9, 25, 41, 70},
    {70, 73, 73, 73, 49}, {1, 1, 127, 1, 1}, {63, 64, 64, 64, 63},
    {31, 32, 64, 32, 31}, {127, 32, 24, 32, 127}, {99, 20, 8, 20, 99},
    {7, 8, 112, 8, 7}, {97, 81, 73, 69, 67}
};

inline void command(uint8_t code) {
  digitalWrite(dc, LOW);
  SPI.transfer(code);
  digitalWrite(dc, HIGH);
}

inline void start() {
  SPI.beginTransaction(SPISettings(24000000, MSBFIRST, SPI_MODE0));
  digitalWrite(cs, LOW);
}

inline void finish() {
  digitalWrite(cs, HIGH);
  SPI.endTransaction();
}

inline void begin() {
  pinMode(cs, OUTPUT);
  pinMode(dc, OUTPUT);
  pinMode(reset, OUTPUT);
  digitalWrite(cs, HIGH);
  digitalWrite(reset, LOW);
  delay(15);
  digitalWrite(reset, HIGH);
  delay(120);
  start();
  command(0x11);
  finish();
  delay(120);
  start();
  command(0x3A);
  SPI.transfer(0x55);
  command(0x36);
  SPI.transfer(0x48);
  command(0x29);
  finish();
}

inline void label(uint16_t* row, int x, int y, const char* text, uint16_t color) {
  if (y < 1 || y > 14) return;
  for (; *text && x + 10 <= panelWidth; ++text, x += 12) {
    if (*text < 'A' || *text > 'Z') continue;
    const auto& glyph = glyphs[*text - 'A'];
    for (int col = 0; col < 5; ++col) {
      if (glyph[col] & (1 << ((y - 1) / 2))) {
        row[x + 2 * col] = row[x + 2 * col + 1] = color;
      }
    }
  }
}

inline void show(const uint16_t* original, const uint16_t* styled, const char* source,
                 const char* style, int mode) {
  start();
  command(0x2A);
  SPI.write32(panelWidth - 1);
  command(0x2B);
  SPI.write32(panelHeight - 1);
  command(0x2C);
  uint16_t line[panelWidth];
  for (int y = 0; y < panelHeight; ++y) {
    const int row = y % 160;
    const bool before = y < 160;
    for (auto& pixel : line) pixel = background;
    if (row < 16) {
      label(line, 8, row, before ? "ORIGINAL" : style, before ? 0xFFFF : colors[mode]);
      label(line, 154, row, before ? source : "STUDIO", 0xA578);
    } else {
      const uint16_t* photo = before ? original : styled;
      const int sy = (row - 16) * Anime::height / 144;
      for (int x = 0; x < 192; ++x) {
        line[x + 24] = photo[sy * Anime::width + x * Anime::width / 192];
      }
    }
    for (auto& pixel : line) pixel = __builtin_bswap16(pixel);
    SPI.writeBytes(reinterpret_cast<uint8_t*>(line), sizeof(line));
  }
  finish();
}
}  // namespace Screen
