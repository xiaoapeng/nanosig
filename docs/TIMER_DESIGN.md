# 定时器的调度与取消

定时器到期时向连接的 loop 发送无载荷信号。**到期、入队和回调执行是三个时刻。** 当 loop 忙于其他回调时，即使定时器准时到期，业务代码也可能稍后才运行。

- 只触发一次，参考[按键采样示例](../demos/README.md#用定时器采样再发送按键事件)。
- 周期触发并在另一个线程处理，参考[跨线程定时器](../demos/demo_timer_cross_thread.c)。
- 调整调度算法，先看[定时器实现](../src/ns_timer.c)和[管理器内部契约](../include/nanosig/internal/ns_timer_mgr.h)。

## 创建、启动与清理

1. 在 `ns_init()` 成功后，由调用方提供地址稳定的 `ns_timer_t timer`。调用 `ns_timer_init(&timer, interval_us, attr)`，检查结果为 `NS_OK`。间隔是 1 至 `INT64_MAX` 的整数微秒。初始化成功后定时器仍处于停止状态。
2. 首成员 `timer.signal` 已初始化。用 `ns_signal_connect_typed(timer.signal, on_tick, ns_no_payload_t, loop, ctx, &conn)` 指定回调和目标 loop。连接成功后再调用 `ns_timer_start(&timer)`。
3. 结束时先 `ns_timer_cancel(&timer)`，再断开连接，最后 `ns_timer_deinit(&timer)`。只清理成功取得的资源。全部定时器都要在 `ns_shutdown()` 前清理。

同一对象上的操作由应用串行化，包括其他线程和 slot 发起的操作。管理器的锁只保护内部状态。[公开接口及并发前提](../include/nanosig/nanosig_timer.h)

| 操作 | 调用后的状态 |
|---|---|
| 启动已运行的定时器 | 返回 `NS_E_EXISTS`，保留原到期时间 |
| `ns_timer_restart` | 从当前时间重新计时。参数校验失败时保留原状态。移除旧节点后若读取时钟失败，定时器保持停止 |
| 取消已初始化但停止的定时器 | 返回 `NS_OK`。可以在单次定时器触发后走同一条清理路径 |
| 销毁尚在运行的定时器 | 先尝试取消。取消失败会提前返回，信号资源仍待清理。调用方负责断开连接 |

取消只移除未来的调度。**已入队的调用仍会执行，除非队列被丢弃。** 释放 `ctx` 前按[断开连接](API_DESIGN.md#断开连接)处理在途回调。

## 选择周期策略

假设间隔为 100 ms，上次计划在 1000 ms 到期。管理器在 1030 ms 才检查到它。

| 属性 | 下次到期 | 适用情形 |
|---|---|---|
| `NS_TIMER_ATTR_ONESHOT` | 无 | 延时一次 |
| `NS_TIMER_ATTR_REPEAT` | 1100 ms | 尽量保持原节拍 |
| `NS_TIMER_ATTR_REPEAT` 与 `NS_TIMER_ATTR_RELOAD_FROM_NOW` 按位或 | 1130 ms | 从本次检查到期的时刻再等一个周期 |

如果到 1250 ms 才检查，原节拍的下一次到期时间 1100 ms 已经过去。两种周期策略都会只触发一次，并把下次到期设在 1350 ms。计算基准是管理器读取的时钟，slot 结束时间不参与计算。

## 到期时间如何排序

全局管理器把运行中的定时器按剩余时间放入红黑树。`ns_timer_cmp` 用同一次取时得到的 `now` 比较两个节点，先用无符号数计算 `expire_us - now`，再转成有符号差值判断先后。间隔上限保证未来时间落在可表示的半区内。

`ns_timer_mgr_next_timeout` 读取树中最早的节点。已到期时输出 0，未到期时输出剩余微秒。空树返回 `NS_E_NO_TIMER`，不写出参。broker 默认无限等待，裸机 `ns_loop_next_timeout` 将空树转换为 `NS_OK` 和 `NS_PLATFORM_WAIT_INFINITE_US`。

## 何时唤醒 broker

线程后端在 [broker 初始化](BROKER_DESIGN.md#一次等待如何处理)时向管理器注册通知回调。管理器改完树并解锁后，按需通知 broker 重新计算超时。

- **启动或重启**时，新节点成为最早项才需要唤醒。若重启把原最早项推迟，旧超时至多造成一次提前唤醒。
- **取消**时，移除最早项且还有后继才通知。移除最后一项后，broker 可以在旧超时点醒来并重新计算。
- **裸机**没有等待线程。`ns_init` 直接初始化管理器，通知回调为空，由[主循环轮询](THREAD_LOOP_BINDING.md#裸机轮询)检查到期项。

## 队列满时发生什么

`ns_timer_mgr_fire_expired` 在一次取时后，逐个摘下到期节点，尝试发送 `timer.signal`，然后按周期策略决定是否重新入树。槽函数由目标 loop 调用，管理器本身不执行用户回调。

发送失败时继续处理同批其他定时器，只返回第一个错误。单次定时器不会自动重试，周期定时器仍安排下一次。线程后端的 broker 继续运行，裸机的 `ns_loop_poll` 会把错误返回给应用。若业务必须知道漏了多少次采样，可对照单调时钟记录实际间隔。

修改后运行[定时器单元测试](../test/unit/test_timer.c)、[销毁后的操作检查](../test/unit/test_timer_deinit_use.c)和[裸机假时钟测试](../test/baremetal/main.c)，分别核对重启、取消、周期重排与轮询派发。
