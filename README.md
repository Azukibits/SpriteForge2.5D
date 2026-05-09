# SpriteMotion

SpriteMotion 是一个本地 2D 角色帧动画视频生成工具。它可以读取一组人物帧图，统一画布尺寸，生成动画清单、预览图，并通过 FFmpeg 合成为 MP4 视频。

当前版本以 Windows 本地工作流为主：运行程序后选择帧图文件夹，处理完成后自动打开生成的视频。

## 功能

- 选择本地帧图文件夹
- 按子文件夹识别动画，例如 `idle`、`walk`、`attack`
- 自动按文件名排序帧图
- 自动裁剪透明边缘
- 将所有帧底部居中对齐到统一画布
- 输出标准化 PNG 帧
- 输出 `manifest.json`
- 输出 `preview_sheet.png`
- 输出 `animation.mp4`
- 保留 sprite sheet 自动切帧模式

## 目录格式

推荐输入目录：

```text
input_frames/
  idle/
    000.png
    001.png
  walk/
    000.png
    001.png
    002.png
  attack/
    000.png
    001.png
```

如果输入目录下没有子文件夹，而是直接放 PNG 图片，则所有图片会作为一个动画处理，默认动画名为 `idle`。

## 快速使用

构建完成后直接运行：

```bash
build/spritemotion.exe
```

程序会弹出系统文件夹选择窗口。选择帧图文件夹后，会生成：

```text
out/
  frames/              标准化后的帧图
  manifest.json        动画清单
  preview_sheet.png    预览图
  animation.mp4        合成后的视频
```

也可以显式进入本地窗口模式：

```bash
build/spritemotion.exe --gui
```

## 命令行用法

处理帧图文件夹：

```bash
build/spritemotion.exe --frames-dir path/to/input_frames -o out --video
```

常用参数：

```text
--frames-dir <dir>              读取帧图目录
--anim <name>                   当目录中直接放 PNG 时使用的动画名，默认 idle
-o <dir>                        输出目录，默认 out
--fps idle=6,walk=10            覆盖动画帧率
--loop idle=1,attack=0          覆盖动画是否循环
--threshold N=16                透明裁剪阈值
--no-trim                       不裁剪透明边缘
--no-preview                    不输出 preview_sheet.png
--video                         输出 animation.mp4
```

默认动画参数：

| 动画名 | FPS | 循环 |
|---|---:|---|
| idle | 4 | 是 |
| walk | 8 | 是 |
| attack | 12 | 否 |
| 其他 | 8 | 是 |

## 视频编码

生成 MP4 需要 `ffmpeg.exe`。

程序会按以下顺序查找 FFmpeg：

1. 环境变量 `SPRITEMOTION_FFMPEG`
2. 系统 `PATH`
3. `D:\QT\ffmpeg\ffmpeg\bin\ffmpeg.exe`
4. `C:\ffmpeg\bin\ffmpeg.exe`

如果 FFmpeg 不在默认位置，可以设置：

```bash
set SPRITEMOTION_FFMPEG=D:\path\to\ffmpeg.exe
```

H.264 编码要求宽高为偶数。程序会在编码阶段自动补齐到偶数尺寸，例如 `752x749` 会编码为 `752x750`。

## Sprite Sheet 模式

仍然支持从一张 sprite sheet 自动切帧：

```bash
build/spritemotion.exe path/to/sheet.png -o out
```

相关参数：

```text
--threshold N=16
--min-pixels N=8
--merge-gap N=2
--row-map idle=0,walk=1,attack=2
--fps walk=8,attack=12
```

## Manifest

`manifest.json` 使用 `spritemotion.manifest.v1`。

主要字段：

- `canvas.width` / `canvas.height`：统一画布尺寸
- `frames[].file`：输出帧图路径
- `frames[].source`：原始帧图路径
- `frames[].animation`：动画名
- `frames[].row` / `frames[].col`：动画索引和帧索引
- `animations[]`：动画名、帧率、循环设置

## 构建

需要 CMake 3.20+ 和支持 C++20 的编译器。

```bash
cmake -B build -S .
cmake --build build
```

项目使用的第三方单头文件库：

- `stb_image.h`
- `stb_image_write.h`
- `nlohmann/json.hpp`

## 测试

```bash
build/spritemotion.exe --selftest
build/spritemotion.exe --write-test-sheet test/sheet.png
build/spritemotion.exe test/sheet.png -o test/sheet_out
build/spritemotion.exe --frames-dir test/frames_in -o test/seq_out --video
```
