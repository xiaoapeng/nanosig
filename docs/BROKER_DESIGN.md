# broker 与平台事件

桌面和 RTOS 后端用一个全局 broker 线程等待平台事件，并检查定时器到期。应用用 `ns_watcher_t` 把平台句柄和就绪处理函数（handler）注册到 broker。**handler 直接在 broker 线程执行。** 裸机用[主循环轮询](THREAD_LOOP_BINDING.md#裸机轮询)，没有 watcher。

## 选择回调路径

| 业务需求 | handler 要做的事 | 可运行示例 |
|---|---|---|
| 只需清除就绪状态、更新计数 | 读净事件源，完成短操作后返回 | [就绪即处理](../demos/demo_watcher_ready.c) |
| 要在指定线程处理或执行耗时操作 | 读净事件源，发送应用自己的信号，检查入队结果后返回 | [转交目标 loop](../demos/demo_watcher_loop.c) |

watcher 只保存等待对象和 handler。库不会自动替它发送信号。**handler 中不得调用 `ns_broker_add`、`ns_broker_remove` 或 `ns_shutdown`**，这些操作会等待 broker 自己，且没有超时。若需注销，让 handler 通知控制线程，由控制线程处理。

## 注册与注销

1. 在 `ns_init()` 成功后，准备平台句柄和清零的 `ns_watcher_t watcher = {0};`。保持两者有效，直到完成注销。使用 `ns_platform_event_t ev` 时，初始化事件后从 `ev.waitable.primitive` 取句柄。
2. 调用 `ns_watcher_init(&watcher, handle, events, edge_triggered, handler)`。至少选一个受支持的事件位，并提供非空 handler。成功后调用 `ns_broker_add(&watcher)`，检查结果再让生产方发送事件。
3. handler 接收 `watcher` 和本轮触发位，可用 `ns_watcher_handle(watcher)` 取回句柄。电平触发时在回调中读净或复位事件源，否则下一轮会再次报告就绪。需要交给 loop 的数据按[信号的发送结果](API_DESIGN.md#发送结果)处理满队列和部分投递。
4. 停止生产，处理需保留的数据。注册成功的 watcher 必须先成功调用 `ns_broker_remove(&watcher)`，再 `ns_watcher_deinit(&watcher)`，最后释放平台事件或关闭句柄。如果首次注册失败，只清理已成功初始化的资源。

`remove` 不会撤回 handler 已发送到业务 loop 的记录。保留回调上下文直到[在途调用结束](API_DESIGN.md#断开连接)。在 `ns_shutdown()` 之前完成全部注册、注销及清理。关闭期间残留的请求无人应答，非空等待集合也可能导致平台句柄泄漏。[公开契约](../include/nanosig/nanosig_broker.h)

### 按后端选择句柄

| 后端 | 原语 | 事件与限制 |
|---|---|---|
| Linux、macOS | 文件描述符，如 pipe 或 socket | `IN`、`OUT`、`ERR`。非零 `edge_triggered` 分别映射到 `EPOLLET`、`EV_CLEAR`。判断连接关闭还要看读取结果 |
| Windows | 可等待的 `HANDLE` | 仅 `IN`。socket 可配合 `WSAEventSelect` 使用事件句柄 |
| [FreeRTOS](../platform/README.md#freertos-后端) | 可加入 queue set 的队列或信号量 | 仅 `IN`。加入前成员须为空。注销会清除数据队列中的未读消息，容量计算还要计入内部唤醒信号量 |
| [Zephyr](../platform/README.md#zephyr-后端) | `k_poll_signal` 指针 | 仅 `IN`。在同一个轮询线程等待和复位，避免其他消费者争用 |

表中的位使用 `NS_WAITABLE_EVENT_*` 前缀。Windows 和两个 RTOS 后端忽略边沿触发参数。[等待原语与移植约束](../platform/README.md#waitset-原语)

## 一次等待如何处理

[broker 实现](../src/ns_broker.c)在 `ns_broker_global_init` 中建立等待集合（waitset），加入内部唤醒事件，初始化请求锁和定时器管理器，启动线程后才发布全局指针。部分初始化失败时沿清理标签逆序释放资源。应用直接传 watcher 给注册和注销接口。

`ns_broker_run` 的每轮处理顺序决定了注销与就绪同时发生时的行为。

1. 根据[最早的定时器](TIMER_DESIGN.md#到期时间如何排序)计算等待时间。注册请求、定时器变更和退出请求都能通过内部事件唤醒等待。
2. `ns_platform_waitset_wait` 返回本轮就绪列表。先排空内部事件。若等待出错，记录错误并把本轮就绪数量设为零，仍处理请求和定时器。
3. `ns_broker_drain_op_queue` 依次处理注册和注销。成功注销会把本轮列表中该 watcher 的条目标为空，新注册的 watcher 从后续等待开始接收事件。
4. `ns_broker_dispatch_pending_events` 跳过空条目和内部事件，按列表顺序调用其他 handler。一个 handler 阻塞会拖延同批其他 handler、定时器和后续注册请求。
5. 处理已到期定时器，复查是否还有立即到期的项，再进入下一轮。业务 loop 独立消费信号队列。

## 为什么注册和注销会等待

调用线程在栈上构造请求和专用唤醒对象，在 `op_lock` 保护下把请求加入链表并通知 broker。通知失败时，调用线程在释放锁前将请求摘掉并返回错误。通知成功后，只有 broker 线程会修改 waitset。它取出请求、执行操作、写入结果，再唤醒调用线程。

**请求仍在队列里时，调用线程的栈帧必须有效。** 因此等待没有超时，临时等待错误也会重试。不同线程可并发提交请求，同一 watcher 的状态转换由应用协调。关闭时 broker 会先唤醒并等待线程结束，再释放管理器、等待集合和内部事件。[设计依据](specs/深度访谈-broker-无限等待.md)

## 排查注册与回调

| 现象 | 检查与恢复 |
|---|---|
| `ns_watcher_init` 返回 `NS_E_INVAL` | 检查句柄、事件位组合和 handler。平台不支持的事件还可能在注册时被拒绝 |
| 同一 watcher 重复注册返回 `NS_E_EXISTS` | 当前实现会清空原派发上下文，原注册仍占用位置。先成功注销再注册。已注册对象也不能重复初始化 |
| `ns_watcher_deinit` 返回 `NS_E_EXISTS` | watcher 仍在 broker 的等待集合中。由控制线程完成注销再清理 |
| 注销后业务仍收到一次通知 | 核对 handler 注销前已入队的信号。需要屏蔽旧通知时，可在业务消息中附上订阅时生成的标识 |
| 所有 watcher 和定时器同时停顿 | 检查当前 handler 是否阻塞、等待其他线程，或发起了需要 broker 执行的同步请求 |

按[本地复现](CI.md#本地复现)构建宿主测试后，用 `ctest --test-dir build -R "^nanosig_test_broker_" --output-on-failure --no-tests=error` 验证。关注[生命周期与重复注册](../test/unit/test_broker_lifecycle.c)、[事件读净](../test/unit/test_broker_handler.c)、[并发注销](../test/unit/test_broker_concurrent_remove.c)和[回调投递](../test/unit/test_broker_delivery.c)。
