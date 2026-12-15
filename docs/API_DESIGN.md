# nanosig 信号与槽

**连接决定回调在哪个事件循环执行。** `ns_signal_emit` 把调用记录写到每个连接指定的 loop，随后由 loop 调用槽函数（slot）。即使发送和接收在同一线程，发送函数也只负责入队。

- 跨线程投递、借用默认 loop 或接入裸机主循环，见[事件循环与线程](THREAD_LOOP_BINDING.md)。
- 接收定时器或平台事件，见[选择事件源](#选择事件源)。
- 排查消息丢失或重复，先看[发送结果](#发送结果)和[断开连接](#断开连接)。

## 发送并验证一次信号

按[应用接入说明](../README.md#接入应用)将以下 C11 程序链接到 `nanosig::nanosig`。它发送数值 42，随即修改原变量，再启动 loop。程序退出码为 0 表示回调读到了入队时的副本，且清理成功。

```c
#include <nanosig/nanosig.h>

typedef struct sample {
    int value;
} sample_t;

typedef struct receiver {
    ns_loop_t *loop;
    int value;
} receiver_t;

static void on_sample(void *user_data, const sample_t *sample)
{
    receiver_t *receiver = user_data;
    receiver->value = sample->value;
    (void)ns_loop_quit(receiver->loop);
}

int main(void)
{
    receiver_t receiver = { .loop = NULL, .value = 0 };
    sample_t sample = { .value = 42 };
    ns_signal_t ready;
    ns_connection_t connection;
    int passed = 0;

    if (ns_init() != NS_OK) return 1;
    if (ns_loop_create(&receiver.loop, NULL) != NS_OK) goto out_shutdown;
    if (ns_signal_init(&ready, sample_t) != NS_OK) goto out_loop;

    int rc = ns_signal_connect_typed(ready, on_sample, sample_t,
                                     receiver.loop, &receiver, &connection);
    if (rc != NS_OK) goto out_signal;
    if (ns_signal_emit(ready, &sample) != NS_OK) goto out_connection;
    sample.value = 0;
    passed = ns_loop_run(receiver.loop) == NS_OK && receiver.value == 42;

out_connection:
    if (ns_signal_disconnect(&connection) != NS_OK) passed = 0;
out_signal:
    if (ns_signal_deinit(&ready) != NS_OK) passed = 0;
out_loop:
    if (ns_loop_destroy(receiver.loop) != NS_OK) passed = 0;
out_shutdown:
    if (ns_shutdown() != NS_OK) passed = 0;
    return passed ? 0 : 1;
}
```

[同线程示例](../demos/demo_same_thread.c)用另一个无载荷信号请求退出。[跨线程示例](../demos/demo_cross_thread.c)把任务发给工作线程，再把完成通知发回主线程。

## 选择连接接口

普通 C11 代码优先用 `ns_signal_connect_typed`。宏检查槽函数签名和载荷类型的对齐，再调用唯一的底层连接函数 `ns_signal_connect`。绑定层已有 `ns_slot_fn` 时可直接调用底层函数。两者都要求显式传入非空的 `loop`。

下表中 `sig` 是信号对象，`ctx` 是回调上下文指针。每个连接单独使用一个 `ns_connection_t conn`，断开后才可复用。

| 载荷 | 检查槽函数签名 | 通用槽函数 |
|---|---|---|
| `sample_t` | `ns_signal_connect_typed(sig, on_sample, sample_t, loop, ctx, &conn)` | `ns_signal_connect(&sig, on_raw, loop, ctx, &conn)` |
| 无 | `ns_signal_connect_typed(sig, on_done, ns_no_payload_t, loop, ctx, &conn)` | `ns_signal_connect(&sig, on_raw, loop, ctx, &conn)` |

- **有载荷**时，`ns_signal_init(&sig, sample_t)` 固定每次复制的字节数。用 `ns_signal_emit(sig, &sample)` 发送，槽函数接收 `const sample_t *`。初始化、连接和发送要使用相同的类型，运行时只能核对字节数，无法区分等长类型。
- **无载荷**时，`ns_signal_init(&sig, ns_no_payload_t)` 把复制长度设为 0。该类型只作标记。用 `ns_signal_emit(sig, NS_NO_PAYLOAD)` 发送，槽函数的第二个参数是值为 `NULL` 的 `const ns_no_payload_t *`。
- **通用槽函数**的签名是 `void on_raw(void *ctx, const void *payload)`。直接使用 `ns_signal_init_raw` 时，自行保证载荷对齐不超过 `NS_SIGNAL_PAYLOAD_ALIGN_MAX`。无载荷的底层调用为 `ns_signal_emit_raw(&sig, NULL, 0u)`。

槽函数只在本次调用期间借用载荷副本。需要保留数据时，在返回前复制内容。若载荷超过[信号头文件](../include/nanosig/nanosig_signal.h)规定的对齐上限，可以在结构体中传递指向该对象的指针。入队只复制指针值，所指对象须在回调完成前保持有效。

## 发送结果

[发送实现](../src/nanosig.c)逐个遍历连接，每个连接占一条独立的[变长记录](DATA_STRUCTURES.md#传递变长记录)。发送路径使用预分配的环形存储，不动态分配内存。在线程后端，同一信号的连接表由互斥锁保护。请在任务或线程上下文发送，裸机由主循环发送。

| 返回值 | 含义和处理 |
|---|---|
| `NS_OK` | 本次遍历成功。没有连接也会返回成功。需要确认业务处理完成时，让接收方发回确认信号。 |
| `NS_E_QUEUE_FULL` | 当前目标队列放不下这条记录。让消费者处理积压，或降低发送速率。 |
| `NS_E_INVAL` | 检查信号是否已初始化、指针与字节数是否匹配，以及记录是否[超过单条上限](THREAD_LOOP_BINDING.md#配置队列和线程栈)。原样重试无法解决超限。 |

**多个连接可能只有一部分收到消息。** 例如给 A、B、C 依次入队时，B 的队列已满，A 的记录保留，C 还没收到。重新发送会再次投递给 A。需要重试时，可用消息序号在接收端去重。其他状态码见[状态码定义](../include/nanosig/nanosig_status.h)。

## 断开连接

`ns_signal_t` 可静态存放、放在栈上或嵌入业务对象。对每个成功初始化的信号配对调用一次 `ns_signal_deinit(&sig)`。应用负责串行化初始化与销毁，避免它们与连接、断开或发送并发执行。

临时取消订阅时，调用 `ns_signal_disconnect(&conn)`，成功后可回收连接对象。**断开连接不会撤销已入队的调用**，队列中仍保存着槽函数和 `user_data` 指针。等最后一次回调结束或确定记录已丢弃，再释放上下文。

要销毁信号，先停止生产新消息并等待在途发送结束。逐个断开连接，或用 `ns_signal_disconnect_all(&sig)` 一次断开全部连接，再释放信号内部资源。退出应用时，按[退出顺序](THREAD_LOOP_BINDING.md#退出顺序)销毁 loop 并关闭运行时。

[信号单元测试](../test/unit/test_signal.c)覆盖了先发送、再断开、最后运行 loop 仍会收到回调的情形。

## 选择事件源

**定时触发**用调用方提供的 `ns_timer_t`。通过 `ns_timer_init` 指定 `uint64_t` 微秒间隔和 `NS_TIMER_ATTR_*` 位图，将首成员 `timer.signal` 作为无载荷信号连接，再调用 `ns_timer_start`。清理时依次调用 `ns_timer_cancel`、`ns_signal_disconnect` 和 `ns_timer_deinit`。已初始化但未运行的定时器也可安全取消。详见[周期与重装载](TIMER_DESIGN.md)和[跨线程定时器示例](../demos/demo_timer_cross_thread.c)。

**平台句柄就绪**时，[watcher 的处理函数](BROKER_DESIGN.md)直接在 broker 线程执行，必须保持非阻塞。要在 loop 处理业务，可在处理函数里[发送应用自己的信号](../demos/demo_watcher_loop.c)。注销 watcher 的操作会等待 broker 响应，交给其他线程执行。
