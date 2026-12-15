# 运行 nanosig 示例

在仓库根目录用桌面后端构建。以下命令沿用[首页](../README.md#跑通第一个示例)的 Debug 目录，保留 C 断言。Windows 的工具链参数见首页。

```sh
cmake -S . -B build/demo -DCMAKE_BUILD_TYPE=Debug
cmake --build build/demo --parallel
ctest --test-dir build/demo -R "^nanosig_demo_" --output-on-failure --no-tests=error
```

确认五个示例都显示 `Passed`。要单独调试一个示例，把 `-R` 的表达式换成完整测试名，例如 `"^nanosig_demo_watcher_loop$"`。这些示例通过退出状态和断言验证行为，成功时可以没有输出。

| 想看什么 | 入口 | 观察点 |
|---|---|---|
| 同线程发送和退出 | [demo_same_thread.c](demo_same_thread.c) | 先把 42 和退出通知入队，运行 loop 后按顺序处理 |
| 跨线程完成通知 | [demo_cross_thread.c](demo_cross_thread.c) | 工作 loop 收到任务后向主 loop 发回无载荷信号。主线程负责停止后台线程 |
| 周期定时器 | [demo_timer_cross_thread.c](demo_timer_cross_thread.c) | 每 100 ms 向工作 loop 投递一次。收到至少 10 次后通知主 loop 退出 |
| 在就绪回调里处理 | [demo_watcher_ready.c](demo_watcher_ready.c) | broker 线程读净事件并计数，无需业务 loop |
| 把就绪事件交给业务线程 | [demo_watcher_loop.c](demo_watcher_loop.c) | broker 读净事件后发送应用信号，由目标 loop 计数并决定退出 |

两个 watcher 示例都使用 `ns_platform_event_t`。换成自己的句柄时，先核对[后端支持的事件源](../docs/BROKER_DESIGN.md)和清理顺序。

## 用定时器采样，再发送按键事件

这个独立示例把采样与按键处理分开。单次定时器到期后，`scan_key` 模拟读到按键 7，向同一个 loop 发送按键编号。`on_key` 读到编号后请求退出。实际接入时可替换采样逻辑，无需改订阅方。

把代码保存为[应用工程](../README.md#接入应用)的 `main.c`。构建后运行 `my_app`，应输出一行 `key=7` 并以状态 0 退出。

```c
#include <stdio.h>

#include <nanosig/nanosig.h>

typedef struct keypad {
    ns_loop_t *loop;
    ns_signal_t pressed;
    int received;
} keypad_t;

static void scan_key(void *user_data, const ns_no_payload_t *tick)
{
    keypad_t *keypad = user_data;
    const int key = 7;
    (void)tick;

    if (ns_signal_emit(keypad->pressed, &key) != NS_OK)
        (void)ns_loop_quit(keypad->loop);
}

static void on_key(void *user_data, const int *key)
{
    keypad_t *keypad = user_data;
    keypad->received = *key;
    printf("key=%d\n", *key);
    (void)ns_loop_quit(keypad->loop);
}

int main(void)
{
    keypad_t keypad = { .loop = NULL, .received = 0 };
    ns_connection_t key_conn, tick_conn;
    ns_timer_t timer;
    int passed = 0;

    if (ns_init() != NS_OK) return 1;
    if (ns_loop_create(&keypad.loop, NULL) != NS_OK) goto out_shutdown;
    if (ns_signal_init(&keypad.pressed, int) != NS_OK) goto out_loop;
    if (ns_signal_connect_typed(keypad.pressed, on_key, int,
                                keypad.loop, &keypad, &key_conn) != NS_OK)
        goto out_signal;
    if (ns_timer_init(&timer, 20000u, NS_TIMER_ATTR_ONESHOT) != NS_OK)
        goto out_key;
    if (ns_signal_connect_typed(timer.signal, scan_key, ns_no_payload_t,
                                keypad.loop, &keypad, &tick_conn) != NS_OK)
        goto out_timer;
    if (ns_timer_start(&timer) != NS_OK) goto out_tick;

    passed = ns_loop_run(keypad.loop) == NS_OK && keypad.received == 7;
    if (ns_timer_cancel(&timer) != NS_OK) passed = 0;
out_tick:
    if (ns_signal_disconnect(&tick_conn) != NS_OK) passed = 0;
out_timer:
    if (ns_timer_deinit(&timer) != NS_OK) passed = 0;
out_key:
    if (ns_signal_disconnect(&key_conn) != NS_OK) passed = 0;
out_signal:
    if (ns_signal_deinit(&keypad.pressed) != NS_OK) passed = 0;
out_loop:
    if (ns_loop_destroy(keypad.loop) != NS_OK) passed = 0;
out_shutdown:
    if (ns_shutdown() != NS_OK) passed = 0;
    return passed ? 0 : 1;
}
```

`scan_key` 返回后，局部变量 `key` 已经失效。`on_key` 仍能读到 7，因为队列保存了整数的副本。若发送的是含指针的结构体，[所指对象的生命周期](../docs/API_DESIGN.md#断开连接)仍由应用保证。
