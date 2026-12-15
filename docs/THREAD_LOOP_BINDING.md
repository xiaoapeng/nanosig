# 事件循环与线程

创建 loop、连接信号和执行回调可以分属不同线程。应用通过 `ns_loop_create(&loop, &config)` 创建循环，在[连接信号](API_DESIGN.md#选择连接接口)时为每个槽函数指定目标 `loop`。**哪个线程驱动这个 loop，哪个线程就执行它的回调。**

这种设计让主线程可以依次创建主循环和工作循环，再把其中一个交给后台线程。连接时无需查找线程局部存储（TLS）。[跨线程示例](../demos/demo_cross_thread.c)演示了两个方向的投递。

## 选择驱动方式

| 场景 | 谁执行回调 | 如何退出 |
|---|---|---|
| 已有线程或 RTOS 任务 | `ns_loop_run(loop)` 阻塞调用线程，在该线程中派发 | 槽函数或控制线程调用 `ns_loop_quit(loop)`，等待 `run` 返回 |
| 新建后台线程 | `ns_loop_start(loop)` 创建线程并返回，后台线程负责派发 | 控制线程调用 `ns_loop_stop(loop)` 请求退出并等待线程结束 |
| 裸机主循环 | 应用在最外层循环反复调用 `ns_loop_poll(loop, 0u)` | 当前轮询返回后停止调用 |

**一个 loop 只允许一个消费者。** 两个线程同时 `run` 同一 loop，后进入者得到 `NS_E_EXISTS`。已成功 `start` 的 loop 再次 `start` 或调用 `run` 会返回 `NS_E_BUSY`。应用要串行调用 `start` 与 `stop`，成功停止后可以重新启动。

后台线程的槽函数需要退出时，只调用 `ns_loop_quit(loop)`，随后由其他线程调用 `ns_loop_stop(loop)` 回收线程。槽函数自己调用 `stop` 会等待自身退出，可能永久阻塞。

## 配置队列和线程栈

创建 loop 前调用 `ns_init()`，裸机还需[提前设置时钟](#裸机轮询)。`ns_loop_create(&loop, NULL)` 使用默认配置，需要调整时从 `ns_loop_config_t config = NS_LOOP_CONFIG_DEFAULT();` 开始。完整字段见[循环头文件](../include/nanosig/nanosig_loop.h)。

- `queue_byte_capacity` 是每个 loop 的队列**字节数**，须满足[记录环的容量约束](DATA_STRUCTURES.md#传递变长记录)。一条记录需要连续空间，载荷上限为容量的一半减去对齐后的记录头和槽调用信息。即使没有载荷，每次回调也占用这些空间。
- `stack_size` 以字节指定 `ns_loop_start` 创建的后台线程栈。0 使用平台默认值。选择时计入槽函数的调用深度。使用 `ns_loop_run` 时，回调使用调用线程已有的栈。broker 线程栈由[构建配置](BUILD_CONFIG.md)单独设置。
- `debug_name` 只保存字符串指针，名称要在 loop 生命周期内有效。预留字段 `flags` 保持为 0。

## 裸机轮询

1. 在 `ns_init()` 前调用 `ns_baremetal_set_now_us(now_us)`。应用提供 `uint64_t now_us(void)`，返回单调不减的微秒数，并自行处理硬件计数器回绕。缺少时钟时初始化返回 `NS_E_INVAL`。
2. 创建静态单例。销毁前再次创建返回 `NS_E_EXISTS`。`stack_size` 必须为 0，实际队列大小固定为 `NANOSIG_BAREMETAL_LOOP_QUEUE_BYTES`。请求更大容量会失败。若编译期容量小于默认请求值，创建时显式传入较小的合法配置。
3. 引入 [nanosig_baremetal_api.h](../platform/baremetal/nanosig_baremetal_api.h)，在主循环调用 `ns_loop_poll(loop, 0u)` 并检查返回值。每轮先把到期定时器的调用入队，再派发回调。只有外层循环可以轮询，槽函数重入会干扰当前记录的消费。
4. 需要休眠时，用 `ns_loop_next_timeout(loop, &us)` 查询距下一次定时器到期的时间，再结合其他唤醒源安排休眠。`poll` 本身不睡眠，非零等待预算只影响补充派发的轮数。

裸机构建仅提供轮询驱动。引用 `ns_loop_run`、`ns_loop_quit`、`ns_loop_start` 或 `ns_loop_stop` 会导致链接失败。

## 模块借用默认循环

当模块初始化回调无法接收参数时，应用可用 `ns_loop_set_default(loop)` 全局登记一个已创建的循环。模块调用 `ns_loop_get_default()` 获取借用指针，检查非空后照常传给连接接口。传 `NULL` 作为 `target_loop` 会返回 `NS_E_INVAL`，即使已登记默认循环也是如此。

[默认循环实现](../src/ns_default_loop.c)只原子地读写指针。撤销登记可以阻止后续借用，已持有指针的线程仍需由应用协调退出。使用[自动注册模块](../README.md#应用模块自动注册)时，让默认循环从 `ns_module_init()` 前一直可用到 `ns_module_deinit()` 或初始化失败回滚结束。

## 退出顺序

1. 停止生产新事件，等待在途发送结束。需要处理所有已发送消息时，先等接收方确认完成。`quit` 只发出退出请求，销毁 loop 会丢弃未派发记录。
2. 按所选驱动方式结束派发。确认 `run` 或 `poll` 已返回，或后台线程已通过 `stop` 回收。等待所有并发的 `ns_loop_quit` 调用返回，避免它们再访问即将释放的唤醒句柄。
3. 退出已启动的模块，断开所有指向此 loop 的连接。若登记过默认循环，调用 `ns_loop_set_default(NULL)` 并等待所有借用者结束。
4. 调用 `ns_loop_destroy(loop)`。所有创建和销毁操作由应用串行执行。待所有循环、信号、定时器和 watcher 都已清理，在调用 `ns_init()` 的线程执行 `ns_shutdown()`。

[循环单元测试](../test/unit/test_loop.c)覆盖启动、退出和后台线程的边界行为。[模块测试](../test/unit/test_module.c)覆盖默认循环借用和初始化失败回滚。
