# 源码

`SearchWorker` 负责调 `AIEngine` 选点。分配经典搜索和估值网络

## 搜索（`Search/`）

- 落子与战术`AIEngine.*` 
- 搜索算法`Search.*`
- 搜索配置`ChallengerPolicy.*`
- 置换表`TranspositionTable.*`

## 攻防（`Tactics/`）

- 候选生成`MoveGen.*`
- VCF`VCFSearch.*`
- 五子生成`WinningPoints.h`
- 威胁搜索`ThreatSearch.*`

## 估值（`Evaluator/`）

- 线性打分器`Evaluator.*`
- 棋面打分器`Pattern.*`
- 估值网络连接器`NeuralBridge.*`

## 神经网络推理（`Neural/`）

- 权重布局、特征累加、量化推理、分值换算`NeuralNetwork.*`
- 评估接口、胜负/和局概率`NeuralEvaluator.h`
- 权重头校验、加载模板、缓存`NeuralWeights.h`
- 推理棋盘，增量更新与撤销`NeuralBoard.*`
- 棋型查表`NeuralPattern.*`
- 查表数据、分值缩放`NeuralConfig.h`
- 坐标编码与方向`NeuralPos.h`
- 规则、棋色、分值、棋型类型`NeuralTypes.h`
- 量化推理的向量运算`NeuralSimd.h`
- 内存对齐、分配、缓存预取`NeuralPlatform.*`
- 路径转换与错误输出`NeuralIO.*`
- 数学辅助函数`NeuralUtils.h`

## 工作进程（`src/ai/` 根目录）

- 子进程入口：二进制棋盘协议、神经估值、搜索进度回传`SearchWorker.cpp`
- 宿主接口：启动进程、管道、取消、硬超时`NativeEngine.*`