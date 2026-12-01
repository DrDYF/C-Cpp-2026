# 上游与改动

`upstream/constants.h` 原样取自 `iamlinxuhan/GomokuAI` 的 `cpp/src/constants.h`，提交 `0ed160bd0ad3dea06e84ccbeb0dabff34c8b0cae`，`v4.5.1`。文件 SHA-256 为 `c56fd66430cb3f368675fd1ef854a96c1f46d829214d2912a5d9950c6750ecfd`。上游发布声明为 GPL-3.0-or-later；原文见 [COPYING](upstream/COPYING)，完整源码来源见 [固定参考](../../references/gomokuai/lock.json)。

2026-11-30：`Policy.cpp` 移植自该版本 `cpp/src/search.cpp` 的下一层成本预测、软停止和晚着减深公式，继续使用其许可。适配到我方微秒时钟、已有 PVS 和棋型接口；仅候选目标链接该策略。我方改为：根不减深、只在非主变零窗口削减；首四着、攻守三四、杀手、置换表着和已知紧急防守受保护；减深最多两层，浅层越界或杀分按正常深度复搜。并未引入对方整盘引擎、训练模型或开局库到本方引擎。

课程仓的 `gobang` 现链接此模块，默认配置为 `challenge`；请随对应源码保留上游署名和许可。此说明仅针对本课程设计，不改变仓内其他作业的来源或许可。
