# nanosig 运行时架构

先看回调在哪里执行。**slot 由连接指定的 loop 派发，watcher 的 handler 由 broker 直接调用。** 两者如果需要在同一个业务线程完成工作，让 handler 发送应用自己的信号。

```text
应用线程 ── emit ───────────────────┐
                                   ↓
定时器到期 ── emit timer.signal ──→ 目标 loop 的队列 ──→ slot
                                   ↑
句柄就绪 ── broker ──→ handler ── 可选的应用信号
```

裸机没有 broker。应用主循环驱动定时器到期检查和队列消费，仍然通过队列交付信号。[选择驱动方式](THREAD_LOOP_BINDING.md#选择驱动方式)

## 从一次发送追到回调

[同线程示例](../demos/demo_same_thread.c)在运行 loop 前就发送了两条消息。可以沿[核心实现](../src/nanosig.c)中的以下函数追踪它们。

1. **建立连接。** `ns_signal_connect` 把调用方提供的连接节点挂到信号的链表尾。节点保存目标 loop、槽函数和 `user_data`。线程后端用信号自身的互斥锁保护连接表。
2. **逐个入队。** `ns_signal_emit_raw` 核对载荷字节数，遍历连接。线程后端在遍历期间持锁。每次用 `ns_mpsc_record_ring_try_pushv` 将回调信息与载荷拼成一条记录。线程后端在每次入队成功后唤醒相应 loop。任何一次推送失败都会结束遍历，[之前的记录仍有效](API_DESIGN.md#发送结果)。
3. **消费记录。** `ns_loop_dispatch_pending` 从队首借出已提交的记录，直接在记录上调用 slot，返回后归还空间。记录中有函数指针和 `user_data` 指针，因此断开连接不会撤销已排队的调用。槽函数要保存载荷时，在返回前自行复制。

每个 loop 都有一个多生产者、单消费者（MPSC）记录环。不同信号可以同时向同一个 loop 写入。相同信号的发送方可能等待连接表的锁。发送路径无需动态分配，但不保证无锁进度。记录可读性取决于[记录头的发布协议](MPSC_MEMORY_ORDER.md)，唤醒只通知消费者再检查一次队列。

## 谁推动事件流

| 路径 | 一轮工作的顺序 | 修改时要保留的行为 |
|---|---|---|
| 线程后端的 `ns_loop_run_impl` | 派发待处理记录 → 检查退出标志 → 等待唤醒 | 运行前已入队的信号可以直接处理。`quit` 会唤醒等待线程，不能用来确认业务完成 |
| [broker 线程](BROKER_DESIGN.md#一次等待如何处理) | 计算最近到期时间 → 等待平台事件 → 处理注册与注销 → 调用就绪 handler → 检查到期定时器 | 同轮注销成功的 watcher 应跳过。handler 阻塞会拖延定时器和其他请求 |
| [裸机主循环](THREAD_LOOP_BINDING.md#裸机轮询) | 每次 `ns_loop_poll` 先检查到期定时器，再派发队列 | 本次轮询就能收到到期通知。仅在外层调用，睡眠策略交给应用 |

全局定时器管理器用一棵红黑树按到期时间排列所有运行中的定时器。线程后端通过通知回调唤醒 broker 重算等待时间，裸机直接在轮询中推进。[何时重排与唤醒](TIMER_DESIGN.md#何时唤醒-broker)

## 生命周期与并发边界

| 对象 | 库负责什么 | 应用要保证什么 |
|---|---|---|
| 全局运行时 | `ns_init` 初始化平台、日志和 broker，裸机直接初始化定时器管理器 | 在同一线程串行初始化和关闭。先清理业务资源，再调用 [`ns_shutdown`](../include/nanosig/nanosig.h) |
| loop | 线程后端分配 loop 和队列，裸机借出静态单例 | 同一个 loop 同时只有一个消费者。销毁前结束派发，断开连接，等待发送者、借用者和退出请求全部结束 |
| signal 与 connection | 维护连接表，按连接复制调用记录 | 对同一信号串行初始化和销毁。连接存活期间存储地址稳定，[上下文覆盖在途回调](API_DESIGN.md#断开连接) |
| timer | 管理红黑树和内嵌信号 | [同一定时器的操作由应用同步](TIMER_DESIGN.md)。取消不会撤销已入队的调用 |
| watcher | broker 线程串行修改等待集合、调用 handler | [注册和注销](BROKER_DESIGN.md#注册与注销)期间保持 watcher 和句柄有效。关闭运行时前完成全部注销 |
| 静态模块 | 按注册表启动，按成功启动顺序的逆序退出 | 应用串行驱动[模块生命周期](../README.md#应用模块自动注册)。默认 loop 只登记借用指针 |

## 从改动找到实现和验证

| 改动 | 实现 | 验证入口 |
|---|---|---|
| 信号、循环与默认指针 | [核心](../src/nanosig.c)、[默认 loop](../src/ns_default_loop.c) | [信号](../test/unit/test_signal.c)、[循环](../test/unit/test_loop.c)、[跨线程投递](../demos/demo_cross_thread.c) |
| 模块启动与回滚 | [状态机](../src/ns_module.c)、[不同文件格式的注册表](../platform/module/) | [模块测试](../test/unit/test_module.c)、[链接配置](BUILD_CONFIG.md#应用模块自动注册) |
| 队列与分配 | [数据结构](DATA_STRUCTURES.md)、[记录环实现](../src/ds/ns_mpsc_record_ring.c) | [并发与回绕验证](MPSC_MEMORY_ORDER.md#验证并发协议) |
| 平台事件和定时器 | [broker](../src/ns_broker.c)、[定时器](../src/ns_timer.c) | [就绪投递](../test/unit/test_broker_delivery.c)、[定时器测试](../test/unit/test_timer.c) |
| 后端适配 | [平台契约](../include/nanosig/nanosig_port.h)、[各后端实现](../platform/README.md) | [平台编译检查](../test/unit/test_platform_contract_compile.c)、[平台回归](CI.md) |

平台头和实现必须选用同一个后端。系统调用与 OS 身份判断留在平台层。裸机由平台头定义 `NANOSIG_BAREMETAL`，公共头只用它裁去 [`ns_signal_t` 的互斥锁成员](../include/nanosig/nanosig_signal.h)。涉及公开布局的宏在库与应用间必须一致，见[构建配置](BUILD_CONFIG.md#平台与运行时入口)。
