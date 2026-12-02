# 五子棋 AI（课程设计）

正式经典算法版：15×15 自由规则，支持人机对弈、换色、悔棋、异步思考和棋谱记录。默认每手 60 秒。游戏使用 C++17 和仓库自带的 raylib 5.5，不依赖 Python、CUDA、模型权重或在线下载资源。

## 构建环境

使用完整的 `课程设计/` 目录（包含 `src/`、`engines/`、`assets/` 和 `third_party/raylib/`）。需要 CMake 3.21 或更新版本、支持 C++17 和标准线程的 C/C++ 工具链。选择 Ninja 时还需要 Ninja。

| 系统 | 工具链及图形依赖 |
| --- | --- |
| Windows | MinGW-w64 GCC，或 Visual Studio 的 C++ 桌面工具链（MSVC、Windows SDK）。调试时使用对应的 GDB 或 Visual Studio 调试器。 |
| Linux | GCC/Clang、OpenGL 和 X11 开发库，默认使用 X11 后端，可通过 XWayland 运行。Debian/Ubuntu 对应的开发包包括 `libgl1-mesa-dev`、`libx11-dev`、`libxrandr-dev`、`libxinerama-dev`、`libxcursor-dev`、`libxi-dev`、`libxext-dev`、`libasound2-dev`。 |
| macOS | Xcode Command Line Tools 提供的 Apple Clang 和 SDK。使用系统的窗口及 OpenGL 框架，不需要单独安装 raylib。 |

GUI 需要可用的桌面显示环境和图形驱动。只测试棋力算法时可以关闭 GUI，跳过以上图形依赖。

## 用 VS Code 构建运行

直接打开 **`课程设计` 文件夹**，使用 C/C++ 扩展。不要使用「生成活动文件」来单独编译 `main.cpp`，因为游戏由多个 C++ 文件和 raylib 共同链接。

- Windows + MinGW：让 `gcc`、`g++`、`cmake`、`ninja`、`gdb` 可从当前开发环境的 PATH 找到。按 `Ctrl+Shift+B` 构建 `gobang`，按 `F5` 选择 `五子棋：运行或调试 gobang (GCC/Clang)`。
- Windows + MSVC：从 Visual Studio Developer PowerShell 启动 VS Code（`code .`），选择 `五子棋：MSVC 调试 (Windows)`。这一档用独立的 `build/vscode-msvc` 目录，不复用 MinGW 的缓存。
- Linux/macOS：安装上述工具链、Ninja 和对应调试器，使用同一个 `GCC/Clang` 配置。macOS 选择 LLDB。

也可以用 CLion 或 CMake Tools 打开本目录，选择对应工具链、生成器和 `gobang` 目标。

## 用命令行构建

在 `课程设计/` 下执行。CMake 预设不绑定本机的编译器位置：

```sh
cmake --preset desktop
cmake --build --preset desktop
```

Windows MinGW 如果未配置 CMake 默认生成器，第一次配置时显式选择 Ninja：

```powershell
cmake --preset desktop -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build --preset desktop
```

Visual Studio 或其他多配置生成器的程序通常位于 `build/desktop/Release/`；Ninja、Makefiles 等单配置生成器位于 `build/desktop/`。也可以直接使用 `cmake -S . -B build/新目录` 与 `cmake --build build/新目录 --config Release --target gobang`。切换编译器、生成器或目标架构时，请使用新的构建目录，避免复用不兼容的 CMake 缓存。

启动示例（单配置构建）：

```powershell
.\build\desktop\gobang.exe --think-seconds 60
```

```sh
./build/desktop/gobang --think-seconds 60
```

`--think-seconds` 可改成正整数秒数，不传则为 60。Windows 默认请求静态链接编译器运行库（`GOMOKU_STATIC_RUNTIME=ON`），减少脱离编译环境后的 DLL 依赖。如果所用工具链缺少静态运行库，可设置 `-DGOMOKU_STATIC_RUNTIME=OFF`，并在相应的运行库环境中启动。不能仅凭静态链接选项认定已通过干净系统验收。

构建时会把字体及其许可复制到可执行文件旁的 `assets/fonts/`。移动游戏时保留此目录；棋谱写入可执行文件旁的 `records/`，请使用可写目录。如果尚未安装构建所需环境，请先准备工具链和对应系统开发包；不要运行 `tools/package.ps1` 或其他历史发布脚本来构建源码。

## 回归测试

无界面经典算法测试：

```sh
cmake --preset core-tests
cmake --build --preset core-tests
ctest --preset core-tests
```

在有桌面显示环境的机器上，额外运行完整 GUI 测试：

```sh
cmake --preset desktop-tests
cmake --build --preset desktop-tests
ctest --preset desktop-tests
```

这两个预设同样允许在首次配置时选择所需生成器和编译器。GUI 回归在新建的中文、含空格的目录下，从另一个无资源的工作目录启动测试程序，检查字体、落子、异步取消和棋谱。Windows 静态运行库构建还会使用只包含系统目录的 PATH。测试产物留在相应构建目录，不需要发布包。

## 参考

- [raylib](https://github.com/raysan5/raylib)

- [五子棋AI算法](https://blog.csdn.net/lihongxun945/category_6089493.html)
- [蒙特卡洛树搜索 MCTS 入门](http://nooverfit.com/wp/%E8%92%99%E7%89%B9%E5%8D%A1%E6%B4%9B%E6%A0%91%E6%90%9C%E7%B4%A2-mcts-%E5%85%A5%E9%97%A8/)
- [面向初学者的蒙特卡洛树搜索MCTS详解及其实现](https://www.daimajiaoliu.com/daima/4795138e3900404)
