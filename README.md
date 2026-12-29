# InkAnime · 动漫描边相机

**在 Seeed XIAO ESP32S3 Sense 上运行的端侧动漫风格相机。**  
320×240 JPEG → 160×120 → 自训练 9→16→1 INT8 线稿模型 → 平涂 / 线稿 / 动漫合成，原图与结果在 ILI9341 彩屏上对照显示，并可保存到 SD 卡。

![PlatformIO](https://img.shields.io/badge/PlatformIO-espressif32%207.1.3-informational)
![Board](https://img.shields.io/badge/board-XIAO%20ESP32S3%20Sense-00979D)
![TinyML](https://img.shields.io/badge/TinyML-INT8%209%E2%86%9216%E2%86%921-FF6F00)
![Simulator](https://img.shields.io/badge/demo-Velxio-6F42C1)

![海龟与城市样片的原图、平涂、线稿和动漫合成](samples/preview.png)

> 海龟与城市样片的处理结果，由 `tools/check.py` 在电脑上调用固件使用的 C++ 代码生成，不是硬件截图。  
> 演示视频（1:18，22 MB）：[docs/demo.mp4](docs/demo.mp4)

## 目录

- [效果预览](#preview)
- [项目亮点](#features)
- [快速开始](#quickstart)
  - [在 Velxio 模拟器中运行](#velxio)
  - [串口命令](#commands)
  - [本机构建与复现](#build)
- [工作原理](#how-it-works)
  - [处理流水线](#pipeline)
  - [线稿模型](#model)
  - [风格合成](#styles)
- [系统架构](#architecture)
- [硬件与接线](#hardware)
- [性能与验证](#performance)
- [仓库结构](#layout)
- [边界与已知限制](#limits)
- [常见问题](#troubleshooting)
- [资料与致谢](#credits)
- [English](#english)

---

<a id="preview"></a>

## 效果预览

以下截图来自 Velxio 在线模拟器。画布上是 XIAO ESP32S3 Sense 与 ILI9341，屏幕上半部分显示原图，下半部分显示当前选择的风格。

| 拍照并切换为动漫合成 | 切换为模型线稿 | 串口耗时与资源统计 |
|:---:|:---:|:---:|
| ![拍照并切换为动漫合成](docs/images/velxio-anime.png) | ![切换为模型线稿](docs/images/velxio-lines.png) | ![串口耗时与资源统计](docs/images/velxio-metrics.png) |

补充说明：

- `samples/preview.png` 是主机上按固件 C++ 生成的预览图，不是模拟器或硬件截图。
- 截图和演示视频来自课程提交材料，因此包含模拟器界面；实际工程代码就是本仓库的这些文件。
- 仓库不包含带学号的课程项目说明文档和提交压缩包，只保留工程源码、素材、截图与演示视频。

<a id="features"></a>

## 项目亮点

- **端侧提取线稿**：自训练 INT8 多层感知机只有 **1,232 字节**（`.tflite` 文件大小），每个像素用 3×3 亮度邻域预测线稿强度；没有调用云端服务、HUSKYLENS 或预装识别模型。
- **同一张照片，三种可观察的视图**：`ANIME`（平涂 + 轮廓）、`LINES`（只保留模型线稿）、`CEL`（只保留色阶平涂），能直观看出模型对轮廓的贡献。
- **MCU 友好的整条处理链**：JPEG 解码与 2× 缩小、保边区域平滑、8 档明暗量化、线稿叠加全部在设备端完成。
- **FreeRTOS 流水线**：采集、渲染、输出三个任务按核分配，使用三个单槽队列交接作业，用二值信号量保证连续拍照不会覆盖正在显示或保存的图像。
- **可复现的模型工具链**：`tools/train.py` 合成训练数据、训练并导出 TFLite，同时生成 C++ 定点权重；`tools/check.py` 会把 TFLite 的量化计算与固件 C++ 的实际计算逐像素比对。
- **开箱即可演示**：仓库附带 `InkAnime.vlx` 和 `InkAnime.merged.bin`，在 Velxio 中打开工程、上传固件、点击 Run 即可复现。

<a id="quickstart"></a>

## 快速开始

<a id="velxio"></a>

### 在 Velxio 模拟器中运行

演示使用 [Velxio 在线模拟器](https://velxio.dev/editor/)，浏览器建议使用 Chrome 或 Edge。

1. 打开 Velxio 编辑器，选择 **Open project**，打开仓库中的 `InkAnime.vlx`（或先保存当前工作再打开）。
2. 确认画布上有 **XIAO ESP32S3 Sense** 和 **ILI9341** 两个元件，以及它们之间的连线。
3. 选择 **File → Upload firmware**，加载 `InkAnime.merged.bin`，等待 Output 中出现 `Loaded binary firmware`。
4. 点击绿色 **Run**。启动后会自动载入海龟样片，并显示原图与动漫合成图。
5. 打开 **Serial**，选择 XIAO 板卡。看到 `[READY]` 后，在输入框里每次输入一个命令字符并按回车或 Send。
6. 如需拍摄，先在板卡旁开启 **Camera** 并允许浏览器访问摄像头，再发送 `c`。

> 串口命令是单字符，不区分大小写。忙时会提示 `[BUSY] Wait for READY and retry.`，等操作完成后再发即可。

<a id="commands"></a>

### 串口命令

| 命令 | 作用 | 说明 |
|:---:|---|---|
| `c` | 拍摄一帧 | 需要开启 Camera；QVGA JPEG，解码后变为 160×120 |
| `d` | 载入海龟样片 | 内置示例，标记为 `DEMO` |
| `p` | 载入城市样片 | 内置示例，标记为 `DEMO` |
| `1` | 切换为 `ANIME` | 8 档平涂 + 模型轮廓 |
| `2` | 切换为 `LINES` | 浅色底 + 模型线稿 |
| `3` | 切换为 `CEL` | 只有 8 档平涂，轮廓权重为 0 |
| `s` | 保存原图与效果图 | 写入 SD 卡的 `IMGxxxx.JPG` / `ARTxxxx.JPG` |
| `b` | 运行线稿基准 | 预热后统计 4 轮“3×3 线稿模型 + 校验和”的均值 |
| `m` | 显示资源信息 | CPU 频率、Flash、模型大小、缓冲区、堆、各任务栈水位 |

运行后会看到类似日志：

```text
InkAnime | XIAO ESP32S3 Sense | INT8 9-16-1 | FreeRTOS
[MODEL] TFLite weights linked | static activations=26B | JPEG QVGA DRAM
[CAMERA] ANIME | 320x240 -> 160x120 | 19200 model calls, 3072000 MACs
capture=0us decode=0us anime=423752us mean[8]=465598us LCD=1206us
[READY] c photo | 1 anime | 2 lines | 3 cel | s JPEG | d turtle | p park | b bench | m stats
```

- `anime` 是**整幅图**从平滑、线稿模型到风格叠加的处理时间，不是摄像头帧率。
- `b` 的均值只包含“3×3 patch + INT8 模型 + 校验和”，不代表完整 `apply()`。
- `s` 保存的是当前风格的结果；切换风格不会重新拍照，只会重画上一张有效照片。
- `s` 需要 SD 卡可用；模拟器中可在板卡旁的 SD 卡图标查看 `Card contents`，停止仿真前先下载文件。

<a id="build"></a>

### 本机构建与复现

只需要运行现有固件时，直接用上面的 `InkAnime.merged.bin` 即可。要从源码重建，需要：

- **PlatformIO Core** 或 VS Code + PlatformIO IDE 扩展；
- **Python 3.12**（用于训练和打包工具）；
- **g++**（`tools/check.py` 编译 C++ 参考实现时需要）。

```bash
# 1. 安装 Python 依赖（numpy / Pillow / flatbuffers / tflite）
python -m pip install -r requirements.txt

# 2. 可选：重新训练模型，生成 InkAnime.tflite 与 InkAnime/model_data.h
python tools/train.py

# 3. 可选：重新打包样片头文件和 Velxio 工程
python tools/package.py

# 4. 构建固件，同时生成完整 flash 镜像 InkAnime.merged.bin
pio run

# 5. 一致性检查：TFLite 量化计算 vs 固件 C++，并刷新 samples/preview.png
python tools/check.py
```

构建产物：

- `.pio/build/seeed_xiao_esp32s3/firmware.bin`：应用镜像；
- `InkAnime.merged.bin`：`merge_firmware.py` 自动合并 bootloader、分区表、`boot_app0.bin` 和应用后的完整镜像，Velxio 的 Upload firmware 使用的就是它。

在真实硬件上可以尝试 `pio run -t upload`，或用 esptool 将完整镜像写入 `0x0`：

```bash
esptool.py --chip esp32s3 write_flash 0x0 InkAnime.merged.bin
```

> 本次课程提交主要在 Velxio 模拟环境中完成和验证；实机烧录时请先确认摄像头、SD 卡和屏幕的型号与引脚。`camera_setup.h` 固定了 XIAO ESP32S3 Sense 板载摄像头的引脚。

<a id="how-it-works"></a>

## 工作原理

<a id="pipeline"></a>

### 处理流水线

```mermaid
flowchart LR
    A[摄像头 QVGA JPEG<br/>320x240] --> B[校验 JPEG<br/>并对半缩小]
    B --> C[160x120 RGB565]
    C --> D[5x5 邻域选择最平滑<br/>的 3x3 区域]
    D --> E[平滑后的 RGB565]
    E --> F[灰度化]
    E --> G[3x3 亮度块<br/>逐像素]
    G --> H[INT8 MLP<br/>9 → 16 → 1]
    H --> I[线稿强度 alpha]
    E --> J[8 档明暗量化]
    F --> J
    I --> K[轮廓叠加]
    J --> K
    K --> L[ILI9341 对照显示]
    K --> M[SD 保存 JPEG]
```

处理分为 `capture`、`render`、`output` 三个阶段，由 FreeRTOS 任务和单槽队列串联：

1. **采集与解码（capture）**：第一次收到 `c` 时初始化摄像头；`jpg2rgb565(..., JPG_SCALE_2X)` 将 320×240 JPEG 解码为 160×120 RGB565。解码先落在临时缓冲区，坏帧不会破坏上一张好照片。
2. **滤波与风格化（render）**：`renderer.h` 先做一个保边的区域平滑，再在每个像素上合成 3×3 亮度块并调用模型，最后按模式生成 `ANIME` / `LINES` / `CEL`。
3. **显示、保存与报告（output）**：通过 `screen.h` 显示原图与风格图、按 `s` 写 SD 卡、在串口输出耗时和模型调用次数。

输入限制在 `loadImage()` 中做了显式检查：

- JPEG 必须是 **baseline、320×240、最大 48 KiB**；
- 检查失败时输出 `Expected baseline 320x240 JPEG up to 48 KiB`；
- `c` 没有帧时输出 `No frame. Enable Camera and allow access, then send c again`。

<a id="model"></a>

### 线稿模型

模型是一个很小的全连接网络，只处理每个像素的局部邻域：

```text
输入  1×9   （3×3 亮度块，减 128 后按 INT8 输入）
FC1   9→16  + ReLU
FC2   16→1
输出  1×1   （线稿强度 alpha，0..255）
```

| 张量 | 维度 | 量化 scale | zero point |
|---|---:|---:|---:|
| `luma_patch`（输入） | 1×9 | 1/256 | 0 |
| `w1` | 16×9 | 1/64 | 0 |
| `b1` | 16 | 1/(256×64) | 0 |
| `relu`（隐藏层） | 1×16 | 1/128 | -128 |
| `w2` | 1×16 | 1/64 | 0 |
| `b2` | 1 | 1/(128×64) | 0 |
| `line_alpha`（输出） | 1×1 | 1/256 | -128 |

固件直接执行两层定点乘加，而不是链接 TFLite Micro 解释器。`renderer.h` 的核心是：

```cpp
inline uint8_t infer(const uint8_t* patch) {
  using namespace AnimeModel;
  int score = kB2[0];
  for (int h = 0; h < kHidden; ++h) {
    int sum = kB1[h];
    for (int j = 0; j < 9; ++j)
      sum += (int(patch[j]) - 128) * kW1[9 * h + j];
    arena.hidden[h] = saturate((sum + 64) >> 7);
    score += arena.hidden[h] * kW2[h];
  }
  arena.alpha = saturate((score + 16) >> 5);
  return arena.alpha;
}
```

- 隐藏层和输出激活以 `q + 128` 的 uint8 形式存储，把 zero point 折进累加过程；移位分别对应 `1/128` 和 `1/256` 的输出 scale。
- 每像素 **160 MACs**，每帧 **19,200 次模型调用、3,072,000 次乘加**。
- 模型文件 `InkAnime.tflite` 为 **1,232 字节**，包含两个 `FULLY_CONNECTED` 算子和对应量化参数；它同时是训练导出和 `tools/check.py` 的校验对象。
- 训练数据由 `tools/train.py` 合成：随机方向、位置、对比度和噪声的边缘与细线，标签来自“线条在 3×3 窗口内的可见强度”。训练使用固定随机种子和手写 Adam，不依赖外部数据集。
- 这套模型学习的是局部轮廓，不是人物/物体语义；它也不会重绘五官或生成新的内容。

<a id="styles"></a>

### 风格合成

`renderer.h` 中的 `apply()` 依次做：

1. **保边平滑**：在 5×5 窗口的四个重叠 3×3 子区域中，选择“亮度方差小、且中心亮度接近”的区域做 RGB 平均。纹理被压平，而边缘两侧尽量不混合。
2. **线稿预测**：对平滑后的灰度图逐像素运行 9→16→1 模型，得到 `maps.ink`。
3. **8 档色阶**：把亮度量化为 8 个明暗档位，再做轻微的冷暖色调调整。
4. **轮廓叠加**：线稿权重为 `clamp((alpha - 34) * 2, 0, 255)`，以深蓝黑色 `(28, 26, 50)` 叠加在底色上。

| 模式 | 串口 | 画面内容 |
|:---:|:---:|---|
| `ANIME` | `1` | 8 档平涂 + 模型轮廓 |
| `LINES` | `2` | 浅色背景 + 模型轮廓 |
| `CEL` | `3` | 只有 8 档平涂，线稿权重为 0 |

### 显示与保存

- **显示**：`screen.h` 只使用 240×320 的 ILI9341 上半屏显示原图、下半屏显示风格图；每半屏有 16 行标题条和 192×144 的缩放图像，标题只支持大写英文字母（`ORIGINAL`、`CAMERA` / `DEMO`、`STUDIO`、风格名）。
- **保存**：`s` 触发 `fmt2jpg(..., quality=94)` 对当前风格图编码，然后把原图和效果图分别写成 `IMGxxxx.JPG` / `ARTxxxx.JPG`，并检查写入字节数。已有文件名会自动跳过，失败的半个文件会被删除。
- **原图**：`jpegCopy` 保存的 camera/样片原始 JPEG 会随 `s` 一起写入 SD 卡，便于对照。

<a id="architecture"></a>

## 系统架构

```mermaid
flowchart LR
    U[loop() 串口命令] -->|Job| Q1[toCapture<br/>1 槽队列]
    Q1 --> C[capture 任务<br/>Core 0 · 优先级 3]
    C -->|Job| Q2[toRender<br/>1 槽队列]
    Q2 --> R[render 任务<br/>Core 1 · 优先级 2]
    R -->|Job| Q3[toOutput<br/>1 槽队列]
    Q3 --> O[output 任务<br/>Core 1 · 优先级 1]
    O --> LCD[ILI9341]
    O --> SD[microSD]
    O --> LOG[串口日志]
    O -. 完成后释放 .-> S[available 二值信号量]
    S -. 允许下一个请求 .-> U
```

| 任务 | 核心 | 优先级 | 栈 | 职责 |
|:---|:---:|:---:|---:|---|
| `capture` | 0 | 3 | 8192 字节 | 摄像头初始化与取帧、JPEG 校验/解码、载入内置样片 |
| `render` | 1 | 2 | 5120 字节 | 区域平滑、模型推理、风格合成、`b` 基准 |
| `output` | 1 | 1 | 12288 字节 | LCD 显示、SD 保存、串口指标 |

- `toCapture` / `toRender` / `toOutput` 都是**单槽**队列，`Job` 在任务间转移缓冲区所有权。
- `original`、`styled` 各 160×120×2 字节，`jpegCopy` 最多 48 KiB；`maps.gray`、`maps.ink` 各 19,200 字节；模型临时区 `arena` 只有 26 字节。
- `available` 是二值信号量：任务链全部完成后由 output 释放，`loop()` 才能接受下一条命令。这样避免连续 `c` / `s` 覆盖正在显示或写入的缓冲区；忙时直接提示 `[BUSY]`。
- LCD 和 SD 共用 SPI，但都只由 output 任务依次访问，因此不需要额外的锁。
- `setup()` 最后会主动发一条 `d`，所以启动后会立刻看到海龟样片。

<a id="hardware"></a>

## 硬件与接线

- **主控板**：Seeed XIAO ESP32S3 Sense（板载摄像头、板载 microSD 卡槽）。
- **屏幕**：ILI9341 240×320 SPI TFT，SPI 模式 0；CS、DC、RST 分别接 XIAO 的 D0、D1、D2。
- **摄像头**：Sense 模块板载，引脚写死在 `InkAnime/camera_setup.h`；配置为 QVGA JPEG、`fb_count = 1`、DRAM 缓冲。
- **SD 卡**：使用与屏幕相同的 SPI 总线，固件中 CS 为 GPIO21（`sdSelect = 21`）。

| XIAO 引脚 | GPIO | 连接到 | 说明 |
|:---:|---:|---|---|
| D0 | 1 | ILI9341 `CS` | `screen.h` 中 `cs = 1` |
| D1 | 2 | ILI9341 `DC` | `dc = 2` |
| D2 | 3 | ILI9341 `RST` | `reset = 3` |
| D8 | 7 | ILI9341 `SCK` / microSD `SCK` | `SPI.begin(7, ...)` |
| D9 | 8 | microSD `MISO` | SPI 共享；TFT 不需要 MISO |
| D10 | 9 | ILI9341 `MOSI` / microSD `MOSI` | `SPI.begin(..., 9, ...)` |
| 板载 | 21 | microSD `CS` | `sdSelect = 21` |
| 3V3 | — | ILI9341 `VCC`、`LED` | 背光直接接 3V3 |
| GND | — | ILI9341 `GND` | — |

`tools/package.py` 和生成出来的 `InkAnime.vlx` 使用同一套连线；模拟器里只需把 ILI9341 接到 D8/D10/D0/D1/D2 等引脚即可。若使用其他 ESP32-S3 板或不同摄像头/屏幕，需要按实际硬件调整这几个常量。

<a id="performance"></a>

## 性能与验证

### 自动化检查

`tools/check.py` 做三件事：

1. 读取 `InkAnime.tflite`，确认图中有两个 `FULLY_CONNECTED` 算子，并取出每层的 INT8 权重和 INT32 偏置；
2. 检查 `.vlx` 里的内嵌源码与 `InkAnime/` 源码一致；如果 `.pio` 中已有固件，还检查 `firmware.bin` 与 `InkAnime.merged.bin[65536:]` 一致；
3. 用 `g++` 编译 `tools/test.cpp`，在两份样片上运行固件使用的 `renderer.h`，逐像素断言模型线稿输出与按 TFLite 量化规则计算的结果一致。

本仓库附带的版本已通过检查：两张样片各 **19,200 个像素**的模型线稿输出与参考计算逐项一致。`tools/check.py` 还会重新生成 `samples/preview.png`。

### 体积与资源

| 项目 | 数值 | 说明 |
|---|---:|---|
| TFLite 模型文件 | 1,232 B | `InkAnime.tflite` |
| 应用固件 | 437,584 B | `.pio/.../firmware.bin` |
| 完整 flash 镜像 | 503,120 B | `InkAnime.merged.bin`，包含 bootloader/分区表/应用 |
| 静态 RAM | 约 198,640 B | 课程项目编译报告 |
| 图像缓冲 | 125,952 B | 两块 160×120 RGB565 + 48 KiB JPEG 拷贝 |
| 亮度/线稿 maps | 38,400 B | 两张 19,200 字节的单通道图 |
| 模型 arena | 26 B | 3×3 patch + 16 维隐藏层 + 输出 |
| 每帧模型调用 | 19,200 次 | 160×120 像素 |
| 每帧乘加 | 3,072,000 MACs | 每像素 160 MACs |

### Velxio 参考耗时

以下数据来自项目截图中的 Velxio 运行日志，**仅用于同一模拟环境内的相对比较**，不是摄像头帧率，也不能直接当作真实硬件的性能：

- `anime`：约 **0.41–0.42 s**（整幅图处理）；
- 8 次平均：约 **0.42–0.47 s**；
- `[BENCH]` 4 轮线稿均值：约 **149 ms**（只含 patch + INT8 + 校验和）；
- `LCD`：约 **0.8–1.2 ms**；
- 报告 CPU 频率：240 MHz；
- 一次 `m` 输出示例：`Flash(app)=437584B TFLite=1232B arena=26B maps=38400B buffers=125952B heap_free=126980B`。

> `b` 和 `anime` 的计时边界不同，因此不要把基准结果当成完整帧处理时间；`m` 中的 `stack free minimum` 是任务栈的历史最低剩余量，不是 CPU 占用率。

<a id="layout"></a>

## 仓库结构

```text
.
├── InkAnime/                 # Arduino/PlatformIO 源码（platformio.ini 的 src_dir）
│   ├── InkAnime.ino          # 入口占位，实际逻辑在 firmware.cpp
│   ├── firmware.cpp          # 初始化、三个 FreeRTOS 任务、串口命令、SD 保存
│   ├── renderer.h            # 灰度、平滑、定点模型、色阶、线稿叠加
│   ├── screen.h              # ILI9341 初始化与双栏显示
│   ├── camera_setup.h        # XIAO ESP32S3 Sense 摄像头引脚与参数
│   ├── model_data.h          # 由 tools/train.py 生成的 INT8 权重
│   └── samples.h             # 由 tools/package.py 生成的内置 JPEG 数组
├── tools/
│   ├── train.py              # 合成数据、训练、导出 TFLite 与 model_data.h
│   ├── package.py            # 生成 samples.h 与 InkAnime.vlx
│   ├── check.py              # 量化模型与 C++ 固件的一致性检查、生成预览
│   └── test.cpp              # 主机端 C++ 参考运行程序
├── samples/                  # 海龟/城市样片与主机端预览
├── docs/
│   ├── demo.mp4              # 课程演示视频
│   └── images/               # Velxio 运行截图
├── InkAnime.tflite           # INT8 模型
├── InkAnime.vlx              # Velxio 工程
├── InkAnime.merged.bin       # 合并后的完整 flash 镜像
├── merge_firmware.py         # PlatformIO post-build 合并脚本
├── platformio.ini
├── requirements.txt
└── README.md
```

生成关系：

- `tools/train.py` → `InkAnime.tflite` + `InkAnime/model_data.h`（并断言 TFLite 里的权重复现一致）；
- `tools/package.py` → `InkAnime/samples.h` + `InkAnime.vlx`（把当前源码嵌入 Velxio 工程）；
- `pio run` → `.pio/build/.../firmware.bin` + `InkAnime.merged.bin`。

<a id="limits"></a>

## 边界与已知限制

- **不是生成式动漫模型**：InkAnime 只学习局部轮廓并做平涂/色阶/轮廓合成，不做人物识别、五官重绘或风格迁移。它不会“把真人变成二次元角色”，而是做一个 MCU 友好的动漫滤镜。
- **模型很小**：1,232 字节的 9→16→1 网络只依赖 3×3 亮度邻域，线稿在强纹理、模糊边界和复杂遮挡处会不完整或碎裂；训练数据是合成边缘/细线，不包含真实语义标注。
- **输入限制严格**：只接受 baseline 320×240、≤48 KiB 的 JPEG；越界或损坏的帧会被拒绝，并保留上一张有效照片。
- **时序不是帧率**：`anime` 是整幅图处理时间，`LCD` 是单独计时；`b` 只测线稿模型 + patch + 校验和。三者不能混用成“摄像头 FPS”。
- **显示字体**：屏幕只内置 A–Z 大写字母字形，中文只能走串口日志；屏幕标签固定为 `ORIGINAL`、`CAMERA`/`DEMO`、`STUDIO` 和风格名。
- **保存有条件**：`s` 依赖 SD 卡挂载成功，且需要等待实际写入/校验完成；模拟器停止后卡内文件不再保留，需先下载。
- **验证环境**：课程提交主要在 Velxio 的 XIAO ESP32S3 模拟环境中验证；实机上的摄像头、SD 卡和屏幕兼容性需要自行确认。
- **许可证**：仓库目前没有添加开源许可证，详见下方“许可”。

<a id="troubleshooting"></a>

## 常见问题

**看到 `[BUSY] Wait for READY and retry.`？**  
上一个作业还没走完 output 任务。等串口出现 `[READY]` 再发送下一条命令即可。

**`c` 后提示 `Camera initialization failed` 或 `No frame`？**  
在 Velxio 中确认已打开 **Camera** 开关并允许浏览器访问摄像头；也可能是摄像头被其他标签页占用。先用 `d` 或 `p` 验证显示与渲染链路。

**提示 `Expected baseline 320x240 JPEG up to 48 KiB`？**  
摄像头输出不是 baseline QVGA JPEG，或帧超过 48 KiB。这个限制写在 `loadImage()` 里，是为了保证 DRAM 内能安全放下整帧。

**`s` 提示 `Mount failed` / `Original write failed`？**  
确认 SD 卡已挂载、空间足够；模拟器可先打开板卡旁的 SD 卡图标确认虚拟卡可用。失败不会影响当前预览，可重新发送 `s`。

**`b` 的均值能当帧率吗？**  
不能。`b` 只对“3×3 patch + INT8 模型 + 校验和”做 4 轮统计，完整流水线还包括 JPEG 解码、平滑、色阶、线稿叠加、LCD 和 SD 操作。

**重建后模型或样片没有更新？**  
`model_data.h` 由 `tools/train.py` 生成，`samples.h` 和 `InkAnime.vlx` 由 `tools/package.py` 生成。改训练参数/样片后要重新运行对应脚本，再 `pio run`。`check.py` 会检查 `.vlx` 内嵌源码是否与当前源码一致。

**`check.py` 报找不到 `g++`？**  
在 Windows 上安装 MinGW-w64 / MSYS2 并加入 PATH，或在 WSL/Linux 中运行。只是演示固件时不需要这一步。

**构建时下载平台失败？**  
确认网络可以访问 PlatformIO 的包源。工程固定使用 `platform = espressif32@7.1.3`、`board = seeed_xiao_esp32s3`；首次构建会下载平台和框架。

<a id="credits"></a>

## 资料与致谢

- **作者**：张浩宇（[@goodfish6](https://github.com/goodfish6)）。
- **课程**：《嵌入式系统概论》课程项目。
- **课程依据**：`Labs/project/lecture-project.pdf` 第 3–4、12–19 页；课程项目面检要点第 4–12 页。摄像头与 ILI9341 连线参考 Velxio 官方示例。
- **样片来源**：海龟取自课程 `lecture-project.pdf` 第 13 页，城市取自 `lecture1-3.pdf` 第 8 页；归属原作者所有。
- **工具与平台**：[PlatformIO](https://platformio.org/)、[Velxio](https://velxio.dev/)、[TFLite](https://www.tensorflow.org/lite)、`numpy` / `Pillow` / `flatbuffers` / `tflite`。

### 许可

本仓库目前没有添加开源许可证（All rights reserved）。源码、模型和文档可用于学习和课程参考；如需再分发、商用或打包，请先联系作者。仓库中的课程样片、截图和演示视频版权归原作者/课程方所有。

<a id="english"></a>

## English

**InkAnime** is an end-side anime-style camera built for the Seeed XIAO ESP32S3 Sense. It captures a 320×240 JPEG, downsamples it to 160×120 RGB565, and runs a self-trained 9→16→1 INT8 MLP on a 3×3 luminance patch for every pixel (19,200 calls, 3,072,000 MACs per frame). The predicted contour mask is combined with an edge-preserving smoothing pass, an 8-level luminance posterization, and a dark ink overlay to produce `ANIME`, `LINES`, and `CEL` views. The original and styled images are shown on a 240×320 ILI9341 and can be written to the onboard microSD as JPEG pairs. Three FreeRTOS tasks (capture / render / output) hand off single-slot jobs through queues, with a binary semaphore protecting the shared buffers. The 1,232-byte TFLite file is validated against the C++ fixed-point implementation in `tools/check.py`; the firmware executes the quantized weights directly and does not link a TFLite runtime.

The project was built and verified in the [Velxio](https://velxio.dev/editor/) simulator. It is a compact local contour filter, not a generative anime model, and simulator timings are not hardware frame rates. See `InkAnime.vlx` and `InkAnime.merged.bin` for the ready-to-run demo, and `tools/train.py` for the training/export pipeline. No open-source license has been granted yet.

---

*最后更新：2026-12*
