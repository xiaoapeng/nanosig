# 运行时实现

新增跨文件内部符号用 `_ns_*` 前缀，模块已有的内部入口见 [internal/](../../../include/nanosig/internal/)。系统依赖通过[平台接口](../../../include/nanosig/nanosig_port.h)调用。按改动补对应测试，覆盖成功、失败和清理，再跑相关 sanitizer 预置。

## 事件派发

- [信号与 loop](../../../src/nanosig.c)的 emit 和派发路径保持零分配。同线程也先入队。`ns_signal_emit_raw` 按连接依次投递，队列满时返回 `NS_E_QUEUE_FULL`，已经投递的记录仍然有效。核对[信号测试](../../../test/unit/test_signal.c)和 [loop 测试](../../../test/unit/test_loop.c)。
- 改 [MPSC 环](../../../src/ds/ns_mpsc_record_ring.c)前先核对[内存序](../../MPSC_MEMORY_ORDER.md)。占用写位置后重算容量，标记记录未提交后再发布新写位置。预留成功和队列满两条路径都要恢复抢占状态。离开保护区后复制载荷，最后发布有效标志。在宿主 CTest 命令中加 `-R ^nanosig_test_mpsc_record_ring`，确认覆盖基本操作、ABA、抢占和压力用例。

## 定时器与 broker

- [定时器管理器](../../../src/ns_timer.c)通过通知回调和[内部接口](../../../include/nanosig/internal/ns_timer_mgr.h)与 broker 解耦。用[定时器测试](../../../test/unit/test_timer.c)直接验证 `ns_timer_mgr_next_timeout` 和 `ns_timer_mgr_fire_expired`，再核对 broker 等待与裸机轮询两条路径。
- [broker](../../../src/ns_broker.c)在自身线程处理 watcher 的注册、注销和回调。handler 内调用 `ns_broker_add`、`ns_broker_remove` 或 `ns_shutdown` 会等待自身。修改同步逻辑时跑 `nanosig_test_broker_` 系列，覆盖[并发注销](../../../test/unit/test_broker_concurrent_remove.c)。

## 模块与默认 loop

[模块初始化](../../../src/ns_module.c)按驱动、中间层、业务顺序执行。失败模块自行释放部分资源，框架只逆序清理已成功启动的模块并返回原错误。[默认 loop](../../../src/ns_default_loop.c)登记由应用管理。用[模块测试](../../../test/unit/test_module.c)核对顺序、重入、回滚和清理期间的默认 loop，改导出方式时另查[模块链接](../cmake/AGENTS.md#模块链接)。
