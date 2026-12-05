# 五子棋 AI（课程设计）

15×15 自由规则，支持人机对弈、多局切换、悔棋、评分走势和棋谱记录。网页使用 HTML 和 CSS，星空用 Canvas 绘制，不加载背景图片。落子由本机 C++ 引擎计算，使用我方搜索和防守、神经网络估值。

## 构建环境

当前网页版本支持 Windows x64。用完整的 `课程设计/` 源码目录构建，需要 MinGW-w64（GCC，支持 C++17）、CMake 3.21 或更新版本及 Ninja。确认 `g++`、`cmake`、`ninja` 都在 `PATH` 中。构建和运行不需要 Node.js、Python、CUDA 或联网下载。

## 用 VS Code 构建运行

打开 **`课程设计` 文件夹**，按 `Ctrl+Shift+B` 构建 `gobang`。在「运行任务」中选「五子棋：运行游戏」，或双击 `build/vscode-web/gobang.exe`。

不要使用「生成活动文件」单独编译 `main.cpp`，它需要和引擎、网页资源一起构建。

## 用命令行构建

在 `课程设计/` 下打开 PowerShell：

```powershell
cmake --preset desktop -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build --preset desktop
.\build\desktop\gobang.exe
```

已有旧版 CMake 缓存时，可用 `cmake --preset desktop -B build/desktop-web -G Ninja -DCMAKE_CXX_COMPILER=g++` 在新目录配置，再用 `cmake --build build/desktop-web --target gobang` 构建。

## 本地对弈

双击一个 `gobang.exe` 即可打开默认浏览器，应用只监听本机 `127.0.0.1`。网页资源已内嵌；运行时把引擎进程、神经网络推理 DLL 和预解压的权重写到随机临时目录，正常退出时回收。不需要另放权重，也不需要解压工具。

左侧管理对局，切换时已开始的搜索继续进行。棋盘下方的 Alert Einstein 档位胶囊可打开滑条：入门 0.5 秒、初级 3 秒、中级 7 秒、高级 15 秒、宗师 20 秒和 GomoCup 60 秒（比赛档）。默认 GomoCup，调整从下一手 AI 搜索生效。两条曲线显示搜索评分，不是胜率。

棋盘与会话在本地程序运行期间保留，刷新网页不会清空。退出后，会话列表不恢复，棋谱保存在 `%LOCALAPPDATA%\Gomoku\records\<launch-id>\`。要结束本地服务，请使用网页侧栏的「退出五子棋」。

手动指定本机端口并禁止自动打开浏览器：

```powershell
$urlFile = Join-Path $env:TEMP 'gobang-url.txt'
Start-Process -FilePath '.\build\desktop\gobang.exe' -ArgumentList '--no-browser','--port','8080' `
    -WindowStyle Hidden -RedirectStandardOutput $urlFile
```

启动后用 `Get-Content -LiteralPath $urlFile` 查看完整地址，再在浏览器中打开。地址包含随机路径，不能只访问端口根地址。`--port` 支持 `0` 至 `65535`，省略或传 `0` 时自动选择空闲端口。`--no-browser` 模式不会因空闲自动退出。

## 参考

- [raylib](https://github.com/raysan5/raylib)

- [五子棋AI算法](https://blog.csdn.net/lihongxun945/category_6089493.html)
- [蒙特卡洛树搜索 MCTS 入门](http://nooverfit.com/wp/%E8%92%99%E7%89%B9%E5%8D%A1%E6%B4%9B%E6%A0%91%E6%90%9C%E7%B4%A2-mcts-%E5%85%A5%E9%97%A8/)
- [面向初学者的蒙特卡洛树搜索MCTS详解及其实现](https://www.daimajiaoliu.com/daima/4795138e3900404)
