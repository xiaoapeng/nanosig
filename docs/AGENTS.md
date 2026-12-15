# 维护 nanosig 文档

先判断读者要做什么。接入步骤放在[首页](../README.md)，能直接运行的例子放在[示例索引](../demos/README.md)。实现细节、设计理由与限制放在对应专题，从入口按任务链接过去。

## 选择更新位置

| 变更 | 同步核对 |
|---|---|
| 公开签名、payload、资源释放 | [API 用法](API_DESIGN.md)、[公开头](../include/nanosig/)和[可执行示例](../demos/)。涉及目标 loop、线程或退出时更新[事件循环](THREAD_LOOP_BINDING.md) |
| 分配、存储、同步 | [架构](ARCHITECTURE.md)、[数据结构](DATA_STRUCTURES.md)。涉及预留、发布、回收与抢占时更新 [MPSC 内存序](MPSC_MEMORY_ORDER.md) |
| 到期、重排、取消或 watcher 就绪 | [定时器](TIMER_DESIGN.md)和 [broker](BROKER_DESIGN.md)。标出回调所在的执行上下文 |
| 平台能力、配置、验证 | [平台](../platform/README.md)、[构建配置](BUILD_CONFIG.md)或 [CI](CI.md)。以平台头、CMake、测试登记和工作流核对命令与覆盖范围 |
| 编码或协作约定 | 借鉴 eventhub_os 的取舍记入[风格说明](EVENTHUB_OS_STYLE.md)。源目录规范改在[集中维护的 AGENTS.md](agents/AGENTS.md) |
| 审查问题与历史记录 | 先读[审查规范](review/AGENTS.md)，使用[专用工具](review/README.md)维护条目与归档 |

## 记录决策

- 对照[共识计划](plans/共识计划.md)、[需求访谈](specs/需求访谈.md)与相关[专题计划](plans/)和[规格](specs/)。落地的决议同步修订相应入口，写明取代了哪条旧结论。保留原始访谈、历史证据及其适用时间。
- 待定接口标为待评审，草案放在[提案目录](proposals/README.md)。公开决定要能从仓库文档找到。仅包装方式不同的接口注明共用的底层实现。
- 每条规则保留一个解释位置。需要在别处引用时，用说明触发场景的链接指向它。修改标题后同步核对引用它的锚点。

## 验证示例

1. 按[仓库约定](../AGENTS.md#实现约定)检查示例。signal 说明覆盖有、无 payload 两种连接，明确目标 loop 和调用方存储。timer 示例连接内嵌的无参数 `signal`，间隔用微秒，标志用 `NS_TIMER_ATTR_*`。已初始化但停止的 timer 也可以取消。
2. 修改示例后按[本地复现](CI.md#本地复现)构建 `api-compile-checks`，运行涉及的 demo。Markdown 中独立成篇的程序单独编译运行，核对输出或退出状态。说明片段依赖哪些上下文。
3. 核对改动页的相对链接、标题锚点和代码块。若[审查记录](review/)引用了改动页，核对定位行号并运行 `python3 cmake/scripts/review_docs.py validate`。提交前用 `git diff --check` 检查空白。

<!-- MANUAL: Any manually added notes below this line are preserved on regeneration -->
