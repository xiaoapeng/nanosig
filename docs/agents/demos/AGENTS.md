# 可运行示例

在 [demos/CMakeLists.txt](../../../demos/CMakeLists.txt) 用 `nanosig_add_test_program` 注册示例，可能阻塞的用例设置 `TIMEOUT`。示例要能链接并退出，以退出码判定结果。修改公开用法时同步[示例说明](../../../demos/README.md)和 [API 设计](../../API_DESIGN.md)。

- **信号**参考[同线程](../../../demos/demo_same_thread.c)和[跨线程](../../../demos/demo_cross_thread.c)示例。有载荷和无载荷信号都要演示如何指定目标 loop。`ns_signal_init` 和 `ns_signal_deinit` 传地址，`ns_signal_connect_typed` 和 `ns_signal_emit` 传对象名。
- **定时器**参考[跨线程定时器](../../../demos/demo_timer_cross_thread.c)。`ns_timer_init` 失败时跳过定时器清理，成功后可直接取消，无需另设创建或启动标志。断开 `timer.signal` 的连接后再销毁定时器。
- **watcher**用 `ns_platform_event_t` 触发就绪。handler 读净事件源，随后[就地处理](../../../demos/demo_watcher_ready.c)或[发信号回 loop](../../../demos/demo_watcher_loop.c)。把会等待 broker 的注册、注销和关闭操作留给应用线程。

启用 `NANOSIG_BUILD_DEMOS=ON` 后构建。以 macOS 为例，运行 `ctest --preset macos-release -R '^nanosig_demo_' --no-tests=error`。确认预期示例均被执行且通过。`api-compile-checks` 单独验证编译契约。
