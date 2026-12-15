# 公开 API 契约

每个公开声明和宏都要有中文文档注释。涉及资源时写清所有者、并发前提、失败后状态和释放时机。返回状态的函数用 `int` 和 [ns_status_t](../../../../include/nanosig/nanosig_status.h) 中的值。

## 信号与目标 loop

- [loop](../../../../include/nanosig/nanosig_loop.h) 是不透明句柄。`ns_loop_create` 创建的 loop 不绑定线程。默认 loop 仅供组件借用，销毁前撤销登记并等借用者退出。
- [连接](../../../../include/nanosig/nanosig_signal.h)统一由 `ns_signal_connect` 接收非空 `target_loop`。`ns_signal_connect_typed` 调用同一底层函数，保留 payload 对齐检查和 C11 的 `_Generic` 槽函数签名检查。用[宏展开测试](../../../../test/unit/test_macro_expansion.c)覆盖普通与无载荷信号的 typed 和 raw 调用。
- `ns_no_payload_t` 只标识类型。发送用 `NS_NO_PAYLOAD`，长度计算和入队复制均为 0 字节。两种信号共用一组接口。
- 调用方持有 `ns_signal_t` 和 `ns_connection_t`。静态或结构体内的信号也用 `ns_signal_init(&sig, type)` 初始化。逐个 `ns_signal_disconnect` 后再 `ns_signal_deinit(&sig)`。`ns_signal_disconnect_all` 仅作清理兜底。断开不撤回已入队的回调，`user_data` 必须存活到回调结束。

## 定时器与 watcher

- [定时器](../../../../include/nanosig/nanosig_timer.h)由调用方提供存储，首成员 `ns_signal_t signal` 只发无载荷事件。间隔用 `ns_time_us_t`（64 位无符号微秒），属性用 `NS_TIMER_ATTR_*` 位图。同一对象的操作由调用方串行化。初始化成功后，取消已停止的定时器也应返回 `NS_OK`。
- [watcher](../../../../include/nanosig/nanosig_broker.h)由调用方清零并初始化。成功注册后先注销再销毁。handler 在 broker 线程上执行，需转交 loop 时发送应用自己的信号。

修改上述契约时同步[设计说明](../../../API_DESIGN.md)和[示例](../../demos/AGENTS.md)。变更 loop 或连接语义时同步[显式传参约定](../../../THREAD_LOOP_BINDING.md)。按[头文件验证要求](../AGENTS.md)检查 C 和 C++ 调用方。
