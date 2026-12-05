# AI 源码说明

`SearchWorker` 调用 `AIEngine` 选点。落子由经典搜索决定；神经网络只参与搜索末端的局面估值。经典估值仍用于候选排序、战术判断，并限制网络分数的范围。

## 搜索（`Search/`）

- `AIEngine.h`：落子搜索接口。`AIEngine.cpp`：安排开局落子、战术检查和主搜索。
- `Search.h`：搜索参数、分值、结果类型及协议和棋谱使用的固定名称。`Search.cpp`：迭代加深、PVS、剪枝和静止搜索。
- `ChallengerPolicy.h`：正式版的搜索配置接口。`ChallengerPolicy.cpp`：设置攻防、软时限和后续着法减深。
- `TranspositionTable.h`：置换表接口和表项类型。`TranspositionTable.cpp`：查找、分值归一化和表项替换。

## 攻防与候选生成（`ATK&DEF/`）

- `MoveGen.h`：候选点和威胁类型。`MoveGen.cpp`：生成并排序候选点，处理先手争夺并保留必防应手。
- `VCFSearch.h`：连续冲四求解接口。`VCFSearch.cpp`：在预算内验证连续冲四能否取胜。
- `WinningPoints.h`：增量维护棋线位掩码，供候选生成和两套算杀查询成五点。
- `ThreatSearch.h`：威胁搜索的输入与结果。`ThreatSearch.cpp`：在预算内验证强制进攻并筛选防守应手。

## 估值（`Evaluator/`）

- `Evaluator.h`：估值和落点分析接口。`Evaluator.cpp`：增量更新线型评分，缓存候选点分值。
- `Pattern.h`：棋型分类、分值和识别接口。`Pattern.cpp`：识别和评分各方向上的棋型。
- `NeuralBridge.h`：加载权重、评估局面的 C 接口。`NeuralBridge.cpp`：让推理棋盘与搜索中的落子历史同步。

## 神经网络推理（`Neural/`）

- `NeuralNetwork.h`：权重布局和特征累加器。`NeuralNetwork.cpp`：增量更新特征，执行量化推理并转换分值。
- `NeuralEvaluator.h`：评估接口、胜负和局的概率类型，以及策略缓冲区；当前主搜索不使用策略输出。
- `NeuralWeights.h`：权重文件头校验、加载模板和缓存。
- `NeuralBoard.h`：推理棋盘和落子状态。`NeuralBoard.cpp`：增量更新棋盘、撤回落子和初始化哈希。
- `NeuralHash.h`：推理棋盘的哈希类型与随机键。
- `NeuralPattern.h`：推理棋型查表接口。`NeuralPattern.cpp`：生成棋型查表数据。
- `NeuralConfig.h`：推理棋盘使用的查表数据和分值缩放参数。
- `NeuralPos.h`：坐标编码、方向和棋盘变换。
- `NeuralTypes.h`：推理使用的规则、棋色、分值和棋型类型。
- `NeuralSimd.h`：量化推理使用的向量运算。
- `NeuralPlatform.h`：内存对齐和分配接口。`NeuralPlatform.cpp`：实现内存分配和缓存预取。
- `NeuralIO.h`：路径转换和错误输出接口。`NeuralIO.cpp`：实现这些接口。
- `NeuralUtils.h`：数学辅助函数和哈希初始化用的确定性随机数生成器。

## 搜索工作进程（`src/ai/` 根目录）

- `SearchWorker.cpp`：子进程入口，处理棋盘协议、接入神经估值并输出搜索进度。
- `NativeEngine.h`：宿主调用工作进程的接口。`NativeEngine.cpp`：启动进程，管理管道、取消和硬超时。
