# 五子棋 AI 实验报告

## 摘要

本实验实现了一个 15×15 自由规则的五子棋程序，支持人机对弈、多局切换、评分走势。程序采用 **C++ 宿主 + 内嵌 Web UI + 独立搜索进程 + 估值网络** 的分层结构：
- 宿主负责窗口、HTTP 服务、对局状态和进程管理
- 前端负责棋盘渲染与交互
- 搜索进程负责经典搜索，神经网络参与搜索末端的局面估值

工程实现上，我把网页资源、搜索子进程、推理 DLL 和权重全部嵌入 `gobang.exe`，运行时由宿主解出到缓存目录，再通过本机回环 HTTP 提供页面。宿主与搜索进程之间使用固定长度的二进制 `Request` / `Reply` 协议，降低了跨进程通信的解析成本。

算法上，默认模型 Alert Einstein 以 **迭代加深 + PVS / Alpha-Beta 剪枝** 为主搜索，结合 **候选点生成**、**置换表**、**VCF 连续冲四** 和 **威胁搜索**；经典棋型估值用于候选排序和战术判断，估值网络用于叶子节点估值。

打开思考强度面板，点击档位下方的模型名，可在 Alert Einstein 与 Rapfi 间切换。选择只影响当前对局，从下一次搜索生效。Rapfi 使用单独的原版进程和 Gomocup 文本协议，不显示未接入的候选高亮、深度或估分。原版程序与来源说明在 [`third_party/rapfi/native/`](third_party/rapfi/native/README.rapfi.md)，仍可只运行一个 `gobang.exe`。

---

## 1. 实验环境

### 硬件环境

- **CPU**：AMD Ryzen 9 8945HX
- **RAM**：32 GB
- **系统**：Win 11

### 软件环境

- **编译器**：MinGW-w64 GCC 16.1.0（x86_64，C++17）
- **构建工具**：CMake 4.4.1 + Ninja 1.13.2
- **运行平台**：Windows x64

```powershell
# 构建以本机为例
cd C:\\Users\\Dr_DYF\\Desktop\\C-Cpp-2026\\课程设计
cmake --preset desktop -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build --preset desktop
.\build\desktop\gobang.exe
```

也可以在 VS Code 中按 `Ctrl+Shift+B` 构建，再运行「五子棋：运行游戏」。

---

## 2. 核心实现与架构

### 2.1 总体架构

```text
gobang.exe（WIN32 宿主）
├─ main.cpp                 启动参数、内嵌资源、引擎缓存、HTTP 服务入口
├─ web/GameSessions.cpp     对局表、worker 池、搜索任务
├─ web/LocalServer.cpp      webServer
├─ ai/NativeEngine.cpp      启动 worker、管道通信、取消与硬超时
└─ ai/WorkerProtocol.h      二进制请求

gobang_search_worker.exe（独立搜索进程）
├─ ai/SearchWorker.cpp      协议
├─ ai/Search/AIEngine.cpp   大脑
├─ ai/Search/Search.cpp     迭代加深、PVS、剪枝、静止搜索
├─ ai/Tactics/              候选生成、VCF、威胁搜索
├─ ai/Evaluator/            经典棋型估值
└─ ai/Neural/               估值网络
```

宿主只监听 `127.0.0.1`，地址带随机路径 token；页面资源从 exe 的内嵌资源读取，不需要额外静态目录。

### 2.2 搜索

主搜索流程在 `AIEngine::think()`：

1. 先检查开局、立即获胜点和必防点
2. 在预算内运行主搜索
3. 主搜索使用迭代加深 + PVS / Alpha-Beta，配合置换表
4. 战术层运行 VCF 连续冲四和威胁搜索，能把“必杀”结果直接转换成 `Mate-N` 分值
5. 返回 `SearchResult`，其中包含落点、深度、节点数、耗时、评分和搜索原因

搜索配置集中在 `SearchOptions`，正式版默认走 `ChallengerPolicy` 的攻防参数；搜索过程中通过取消标志响应新对局、悔棋和退出。

### 2.3 估值网络
- 权重来自 `third_party/rapfi/value-network.bin`
- `NeuralBoard` 按落子历史重建推理棋盘，`NeuralNetwork` 做量化推理
- 搜索只在叶子节点调用 `NeuralLeafValue`，经典估值仍用于候选排序和战术判断

---

## 3. 功能与界面

- 15×15 无禁手棋盘
- 多局列表，支持新建、切换、重命名、归档、恢复
- 多 AI 思考档位
- 显示估算胜率、搜索深度和手数；

### 难度档位

| 档位 | 思考预算 |
|---|---:|
| 入门 | 0.5 s |
| 初级 | 3 s |
| 中级 | 7 s |
| 高级 | 15 s |
| 宗师 | 20 s |
| GomoCup | 60 s |

档位名称和时限由程序统一提供，界面滑条只读取 `levels`，不维护第二份默认值。

---

## 4. UI 展示

主界面：

![主界面](docs/images/main.png)

对局与胜率/搜索信息：

![对局界面](docs/images/game.png)

难度档位面板：

![难度档位](docs/images/levels.png)

---

## 5. 改进方向

1. **搜索并行化**：目前 worker 内是单线程搜索，可以尝试根节点并行或多 worker 分工，提高高段位的搜索深度。
2. **开局库**：当前只有中心开局和搜索内的开局处理，可以引入常见开局定式库，减少前几手的搜索开销（我没采用是因为实测开局库变弱了）。
3. **更强的神经网络**：当前只使用估值网络，后续可以用更强的权重或更强的功能。
4. **跨平台**：当前依赖 Win32 API，移植到 Linux/macOS 需要替换管道、Job Object 和窗口相关代码。

---

## 参考

- [Rapfi](https://github.com/dhbloo/rapfi)：估值网络权重
