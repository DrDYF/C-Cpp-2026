## 实验题目：五子棋AI

## 比赛运行

双击 `gobang.exe` 时，AI 每手默认使用 60 秒搜索预算。赛制要求其他时限时，可在 PowerShell 中运行 `./gobang.exe --think-seconds 30`，参数为正整数秒。棋谱的 `budget_ms` 记录实际配置。达到深度上限或提前确定着法时，AI 可以早于预算出手。

## GUI
正式目标 `gobang` 默认使用纯 C++ 经典 `challenge` 配置，无神经网络、模型文件或 Python 运行依赖。
搜索使用 PVS、置换表、受保护的晚着减深与复搜，并在预算内证明进攻和筛选防守。24 层是上限，不是每手保证完成的深度。
棋谱记录 `engine=challenge`、时限和深度上限。对应开发验收为 60 秒换色 20 局对固定 GomokuAI 16 胜（黑 10/10，白 6/10），不是对 Rapfi 的成绩或正式盲测。
策略来源和许可见 [NOTICE](engines/challenger/NOTICE.md)。在本目录运行 `cmake -S . -B build` 和 `cmake --build build --config Release`；运行 `ctest --test-dir build -C Release --output-on-failure` 可验证。

- [raylib](https://github.com/raysan5/raylib)
- [EasyX](https://easyx.cn/)
- [SFML](https://www.sfml-dev.org/)


## AI算法参考

- [五子棋AI算法](https://blog.csdn.net/lihongxun945/category_6089493.html)
- [蒙特卡洛树搜索 MCTS 入门](http://nooverfit.com/wp/%E8%92%99%E7%89%B9%E5%8D%A1%E6%B4%9B%E6%A0%91%E6%90%9C%E7%B4%A2-mcts-%E5%85%A5%E9%97%A8/)
- [面向初学者的蒙特卡洛树搜索MCTS详解及其实现](https://www.daimajiaoliu.com/daima/4795138e3900404)
