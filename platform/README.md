# nanosig 平台抽象层

[平台接口](../include/nanosig/nanosig_port.h)约定时间、线程、同步和等待行为。应用通过[构建配置](../docs/BUILD_CONFIG.md#选择构建入口)选择一个后端。裸机由主循环轮询，桌面和 RTOS 可使用后台线程和 broker。

| 要做什么 | 从这里开始 |
|---|---|
| 选择事件源、核对后端限制 | [桌面](#后端映射) · [FreeRTOS](#freertos-后端) · [Zephyr](#zephyr-后端) · [裸机](#裸机后端能力子集后端) |
| 排查头文件缺失、对象布局不一致、模块未启动 | [平台类型注入](#平台类型注入) · [模块注册后端](#模块注册后端) |
| 管理资源、设置任务栈 | [生命周期和所有权](#生命周期和所有权) · [线程栈大小](#线程栈大小) · [broker 线程的栈](#broker-线程的栈) |
| 排查重复就绪、超时、注销时丢数据 | [等待语义](#等待语义) · [移除成员](#ns_platform_waitset_remove-契约) |
| 调整队列预留或移植到新平台 | [MPSC 预留与抢占](#mpsc-预留与抢占) · [新增后端清单](#新增后端清单) |

## 平台类型注入

[Platform.cmake](../cmake/Platform.cmake) 从同一目录选择 `port.c` 和 `nanosig_platform_port.h`。构建目标通过 `PUBLIC` 包含路径把这个目录传给应用。Zephyr 由[模块入口](../zephyr/CMakeLists.txt)传入路径。通用头始终包含 `<nanosig_platform_port.h>`，后端头按需引入平台 SDK 头。

- **找不到平台头**时，检查目标是否链接 `nanosig::nanosig` 或 `nanosig::modules`。直接集成源码时，按[包含路径清单](../docs/BUILD_CONFIG.md#直接集成源码与-zephyr)核对生成头、唯一的后端目录和 SDK 头。后端头随构建提供。
- **库与应用的对象布局不同**时，比较两边实际包含的头和编译定义，尤其是 waitset 容量与 [MPSC 缓存行间距](../docs/BUILD_CONFIG.md#mpsc-缓存行间距)。`NS_PLATFORM_ABI_PROBE` 可在链接时检查引用的后端探针符号。三个桌面后端共用 `ns_platform_abi_host`，探针也无法识别同一后端不同的配置值。

### 模块注册后端

静态模块按**目标文件格式**单独选择。[ModuleRegistry.cmake](../cmake/ModuleRegistry.cmake) 将对应的 `nanosig_platform_module.h` 和 `registry.c` 接入 `nanosig::modules`。[模块生命周期实现](../src/ns_module.c)从注册表读取按优先级排列的记录。

| 格式 | 如何取得记录 |
|---|---|
| [ELF](module/elf/registry.c) | [链接脚本](module/elf/nanosig_module.ld)保留并排序 `.ns_init_fini_array.*`。后端校验边界、对齐和记录长度后直接读取表。 |
| [Mach-O](module/macho/registry.c) | 读取 64 位主程序中的模块段，按节名排序并复制记录，关闭注册表时释放副本。 |
| [PE](module/pe/registry.c) | 从主程序筛选匹配的节，按节名排序并复制记录，关闭注册表时释放副本。 |

`ns_module_init()` 成功也可能是空表。未执行预期回调时，按[应用模块自动注册](../docs/BUILD_CONFIG.md#应用模块自动注册)核对归档成员是否参与链接、自定义 ELF 脚本是否保留记录并导出两端符号。

## 生命周期和所有权

1. 在同一控制线程串行调用 `ns_init()` 和 `ns_shutdown()`。初始化成功后再创建 loop、信号、定时器和 watcher。裸机要更早[注入时钟](#时钟契约)。
2. 调用方为 wakeup、mutex、thread 和 waitset 提供存储，可放在栈、静态区或结构体内。`init` 可能申请 fd、信号量等内部资源。仅对成功初始化的对象执行一次 `deinit`。线程用 `ns_platform_thread_join` 等待退出并回收资源。[Zephyr 线程](#zephyr-后端)由调用方保存句柄，后端分配对象和栈。
3. 先停止产生事件，等在途调用结束，再注销和销毁对象。调用 `ns_shutdown()` 前按[退出顺序](../docs/THREAD_LOOP_BINDING.md#退出顺序)清理循环、连接、定时器和 watcher。

有些平台类型共用相同的底层类型，例如 Linux 的 wakeup 和待监听 fd 都是 `int`。按用途使用相应接口，用独立的状态标记跟踪初始化是否成功，例如 `ns_signal_t.mutex_initialized`。emit 和派发只使用已初始化的资源，保持零分配。

## 线程栈大小

`ns_platform_thread_init` 的第 5 个参数和 `ns_loop_config_t.stack_size` 都以**字节**计，0 选后端默认值。`ns_loop_start` 用后者创建后台线程，`ns_loop_run` 在调用线程上执行。预算包括该线程执行的所有 slot 中最深的一条调用链。

用 `ns_platform_thread_stack_range(&min, &max)` 查询可接受的非零请求范围。低于 `min` 返回 `NS_E_INVAL`。范围检查通过后，线程创建仍可能因内存不足等原因失败。

| 后端 | 请求 0 | 非零请求 |
|---|---|---|
| Linux、macOS | `pthread_create` 使用系统默认属性 | 至少 `PTHREAD_STACK_MIN`，向上取整到 4096 字节的倍数后传给 `pthread_attr_setstacksize`。取整溢出时拒绝。 |
| Windows | `_beginthreadex` 使用系统默认值 | 直接传给 `_beginthreadex`，范围为 16 KiB 至 `UINT_MAX`。 |
| FreeRTOS | 2048 字节 | 向上取整到 `StackType_t` 字数。取整后至少 1024 字节，且字数能用 `configSTACK_DEPTH_TYPE` 表示。 |
| Zephyr | 2048 字节 | 至少 512 字节，用 `k_thread_stack_alloc` 分配内核栈。 |
| 裸机 | 无后台线程 | `ns_loop_create` 拒绝非零 `stack_size`，返回 `NS_E_INVAL`。 |

Windows、FreeRTOS 和 Zephyr 的下限由 nanosig 规定，实际栈余量仍需测量。FreeRTOS 的 `configMINIMAL_STACK_SIZE` 以字为单位，用于空闲任务。nanosig 按取整后的字数判断下限。例如每字 8 字节时，1017 字节可向上取整到 128 字，1016 字节只有 127 字，所以 `min` 是 1017。

### broker 线程的栈

**watcher 的 handler 直接在 broker 线程上执行。** 估算时计入 [broker](../src/ns_broker.c) 处理定时器、等待事件和派发回调的栈开销，以及最深的 handler 调用链。调小栈后可在启用相应内核功能的目标上用 `uxTaskGetStackHighWaterMark()` 或 `k_thread_stack_space_get()` 检查余量。

- 顶层 CMake 用 `NANOSIG_BROKER_STACK_SIZE`，Zephyr 应用用 `CONFIG_NANOSIG_BROKER_STACK_SIZE`。单位都是字节，0 使用上表的默认值。
- 直接编译 `src/ns_broker.c` 时必须传入 `NANOSIG_BROKER_STACK_SIZE`，缺少定义会在编译时报错。值过小会导致 `ns_init()` 启动 broker 失败。裸机构建省去该源文件和定义。

## 等待语义

超时输入单位为微秒。0 表示非阻塞，`NS_PLATFORM_WAIT_INFINITE_US` 表示无限等待。时钟返回单调时间，应用可用它计算时间间隔。实际分辨率取决于系统时钟和调度。

| 场景 | 接口与完成条件 |
|---|---|
| 唤醒一个 loop | `ns_platform_wakeup_signal` 触发，`ns_platform_wakeup_wait` 返回 `NS_OK` 后检查 `NS_PLATFORM_WAIT_SIGNALED` 或 `NS_PLATFORM_WAIT_TIMEOUT`。 |
| 向 waitset 发通知 | 用 `ns_platform_event_init` 创建事件，把 `event.waitable` 注册进 waitset。生产线程调用 `ns_platform_event_signal`，消费线程用 `ns_platform_event_drain` 读净。多次通知可能合并。 |
| 同时等多个事件源 | `ns_platform_waitset_wait` 将结果写入调用方的 completion 数组。按 `out_count` 遍历，每项包含原 waitable 指针和 `triggered_events`，用户数据在 `waitable->user_data`。超时返回 `NS_OK` 和 0 项，数组容量为 0 时直接返回。 |

**空 waitset 请求无限等待**时，后端将超时限制为 `NS_PLATFORM_WAIT_EMPTY_MAX_US`（默认 1 秒），让调用方有机会重新检查状态。有限超时保持原值。不同后端对等待期间新加入的成员可见性不同，应用应在等待前完成注册。

## waitset 原语

用 `ns_waitable_init` 初始化原生事件源的描述符，再填写 `primitive`、`events`、`edge_triggered` 和 `user_data`。平台头提供 `ns_waitable_handle_is_valid` 判断句柄。[Windows](windows/nanosig_platform_port.h) 要求句柄同时区别于 `NULL` 和 `INVALID_HANDLE_VALUE`。使用 `ns_platform_event_t` 时由 event 初始化函数设置句柄。等待端和触发端可能使用不同的句柄，例如 macOS 的管道两端。

`ns_platform_waitset_add` 保存调用方的 waitable 指针。对象在注销前必须保持有效且地址稳定。同一对象同时只能属于一个 waitset，重复注册返回 `NS_E_EXISTS`。[注册 watcher](../docs/BROKER_DESIGN.md#注册与注销)时要指定有效事件位。Windows、FreeRTOS 和 Zephyr 只支持 `NS_WAITABLE_EVENT_IN`，缺少 IN 或包含 OUT、ERR 会返回 `NS_E_INVAL`，并忽略 `edge_triggered`。

### `ns_platform_waitset_remove` 契约

移除成功返回 `NS_OK`，参数无效或对象未注册到该 waitset 时返回 `NS_E_INVAL`。后端处理残留就绪通知，保留其他成员的待决通知。应用无需处理 `NS_E_BUSY` 重试。

**FreeRTOS 注销数据队列会丢弃未读消息。** 需保留数据时先[停止生产并排空队列](#freertos-后端)。其他后端只撤销注册，成员中的未读数据或信号保留。移除完成后再回收对象。仍注册到 waitset 的 event 调用 `ns_platform_event_deinit` 会返回 `NS_E_BUSY`，仍有成员的 waitset 调用 `ns_platform_waitset_deinit` 会返回 `NS_E_EXISTS`。

## 后端映射

桌面后端都支持独立的 wakeup 和可注册到 waitset 的 event。更改通用线程、锁或等待契约时同步核对三个实现。用对应宿主的 Release 预置运行[平台测试](../test/unit/test_platform_backend.c)，确认生命周期、增删、超时和多事件源就绪用例通过。

| 桌面后端 | 单调时钟、线程与锁 | wakeup 与 event | waitset |
|---|---|---|---|
| [Linux](linux/port.c) | `CLOCK_MONOTONIC`、pthread 和 pthread mutex | 各用独立的 eventfd，wakeup 经 `poll` 等待 | epoll 监听 fd，timerfd 处理超时。边沿触发用 `EPOLLET`，最多 64 个注册项。 |
| [macOS](macos/port.c) | `CLOCK_MONOTONIC`、pthread 和 pthread mutex | wakeup 通过 kqueue 的 `EVFILT_USER` 单独等待，加入 waitset 时用非阻塞管道实现的 event | kqueue 用 `EVFILT_READ` 和 `EVFILT_WRITE` 监听 fd，`kevent` 直接接收超时。边沿触发用 `EV_CLEAR`，最多 64 个注册项。 |
| [Windows](windows/port.c) | `QueryPerformanceCounter`、`_beginthreadex` 和 SRWLOCK | 两者均为自动复位事件，wakeup 经 `WaitForSingleObject` 等待 | `WaitForMultipleObjects` 的 [64 个位置](windows/nanosig_platform_port.h)中有 1 个留给 WaitableTimer，最多注册 63 个句柄。 |

Windows 后端收到首个就绪句柄后，以零超时检查其余句柄，一次等待可以返回多项结果。自动复位事件在等待成功时已经复位，`ns_platform_event_drain` 直接返回成功。

## FreeRTOS 后端

在任务上下文中初始化 nanosig。固件用 `NANOSIG_PLATFORM=freertos`，通过 `NANOSIG_FREERTOS_INCLUDE_DIRS` 提供内核、移植层和 `FreeRTOSConfig.h` 的包含路径，并链接 FreeRTOS 内核。[后端](freertos/port.c)要求 `configUSE_QUEUE_SETS`、`configSUPPORT_DYNAMIC_ALLOCATION` 和 `configUSE_MUTEXES` 均为 1。

### 监听队列和信号量

1. **选成员并核算容量。** `primitive` 可指向可加入 queue set 的队列、二值或计数信号量。队列按深度计，信号量按最大计数计。成员容量之和再加最大成员容量不得超过 `NANOSIG_FREERTOS_WAITSET_CAP`（默认 32），超限返回 `NS_E_TOO_MANY_HANDLES`。最大成员容量这一项为残留通知预留空间。核算 broker 容量时算上内部唤醒信号量。例如深度为 15 的数据队列加一个二值信号量需要 `15 + 1 + 15 = 31` 个位置。
2. **先注册再生产。** 成员加入集合时必须为空，否则返回 `NS_E_INVAL`。注册后由生产者向成员发送消息或释放信号量。`ns_platform_event_t` 自身使用二值信号量，触发用 `xSemaphoreGive`，读净用非阻塞 `xSemaphoreTake`。
3. **就绪后处理到空。** `xQueueSelectFromSet` 取出通知，消息仍在成员中。一次 wait 会合并同一成员的多条通知。只取一条消息就再次等待时，剩余消息可能要等到下一次发送才被处理。
4. **注销前停止生产。** 需要保留消息时先让消费者排空队列，再调用 `ns_broker_remove` 或底层的 `ns_platform_waitset_remove`。后端先调用 `xQueueReset`，再调用 `xQueueRemoveFromSet`，此时未读消息丢失。后端等待时跳过已注销成员的通知，在添加新成员前清理残留通知，防止复用句柄时误派发。

### 任务、唤醒和时钟

- `xTaskCreate` 创建任务。任务返回时先释放专用的 join 信号量再调用 `vTaskDelete(NULL)`。互斥量用 `xSemaphoreCreateMutex`，动态内存用 `pvPortMalloc` 和 `vPortFree`。
- 每个 wakeup 使用独立二值信号量，已满时再触发也算成功。若改用同一任务的共享通知值，loop 和等待 broker 操作完成的代码可能互相消费通知。
- `ns_platform_clock_monotonic_us` 在任务临界区读取 `xTaskGetTickCount`，把 `TickType_t` 的无符号差值累加到 64 位计数，再按 `configTICK_RATE_HZ` 换算成微秒。**相邻采样间隔必须小于一个 tick 计数器回绕周期**，否则会漏计整个周期。1 kHz 下，32 位约为 49.7 天，16 位约为 65.5 秒。长时间空闲的系统需安排定期采样或使用更宽的计数器。有限等待按 tick 向上取整。

### host POSIX harness 覆盖面

Linux 和 macOS 的 `freertos-release` 预置启用 `NANOSIG_BUILD_FREERTOS_POSIX=ON`。[构建脚本](../cmake/FreeRTOSPosix.cmake)使用 FreeRTOS-Kernel V11.1.0 的 GCC/Posix 移植层。[waitset 测试](../test/freertos/test_freertos_waitset.c)覆盖非空成员、容量、残留通知、移除后数据、事件生命周期与栈请求边界。[broker 测试](../test/freertos/test_freertos_broker.c)验证端到端投递。编译契约使用同一套 SDK 头。

可另跑 `freertos-debug-asan` 和 `freertos-debug-ubsan`。该 POSIX 移植层启用 TSan 时曾在启动阶段挂起，故没有 FreeRTOS TSan 预置。`linux-debug-tsan` 运行的是 Linux 后端。

宿主结果不能证明目标板上的实际栈深度与溢出处理、tick 精度和回绕、优先级抢占、断言停机或 SMP 行为。单核抢占的历史实测范围见 [MCXN947 回归](../test/hardware/README.md)。

## Zephyr 后端

通过 [Zephyr module](../zephyr/module.yml) 接入，应用配置 `CONFIG_NANOSIG_ZEPHYR=y`。顶层 CMake 传 `NANOSIG_PLATFORM=zephyr` 会报错并提示改用 Zephyr 构建系统。核对[模块 Kconfig](../zephyr/Kconfig)与[后端](zephyr/port.c)的要求。

- **内核与堆**需启用 `CONFIG_MULTITHREADING=y`、`CONFIG_POLL=y` 并配置 `CONFIG_HEAP_MEM_POOL_SIZE > 0`。模块选择 poll 和动态线程栈所需的 `DYNAMIC_THREAD`、`THREAD_STACK_INFO`、`DYNAMIC_THREAD_ALLOC`。动态栈支持会开启实验性功能并增加线程记账开销。
- **线程与内存**由后端在 init 时分配线程对象，另用 `k_thread_stack_alloc` 申请内核栈，调用 `k_thread_create` 启动线程。`k_thread_join` 后释放内核栈和线程对象。一般分配使用 `k_malloc` 和 `k_free`。互斥量用 `k_mutex`，每个 wakeup 用上限为 1 的独立 `k_sem`。
- **时钟**用 `k_uptime_ticks` 和 `k_ticks_to_us_floor64` 换算成微秒，读取精度取决于 `CONFIG_SYS_CLOCK_TICKS_PER_SEC`。等待时用 `K_USEC` 向上取整到 tick。0 对应 `K_NO_WAIT`，无限等待对应 `K_FOREVER`。

### 轮询和复位

`k_poll` 每次按当前注册项重建事件数组，使用 `K_POLL_TYPE_SIGNAL` 和 `K_POLL_MODE_NOTIFY_ONLY`。仅支持 `k_poll_signal`，使用 `ns_platform_event_t` 提供的句柄。`CONFIG_NANOSIG_ZEPHYR_WAITSET_CAP` 限制活跃成员数，默认 32，超出返回 `NS_E_TOO_MANY_HANDLES`。[平台头](zephyr/nanosig_platform_port.h)优先读取 Kconfig，再读同名去掉 `CONFIG_` 的编译定义。

`k_poll_signal_raise` 触发后，信号一直保持就绪。**由执行 wait 的线程调用 `ns_platform_event_drain` 复位信号**，这是后端调用 `k_poll_signal_reset` 的唯一位置。移除成员只撤销注册，未复位就重新注册会立即再次就绪。

### native_sim 契约测试覆盖面

按 [Zephyr CI 命令](../docs/CI.md#zephyr)在 Linux 的 `native_sim/native/64` 上运行 [ztest](../test/zephyr/src/main.c)。测试使用真实的 Zephyr 内核接口，覆盖容量、增删、重复就绪、复位、超时、线程与栈请求边界、时钟和 broker。真实硬件的 tick 精度、栈溢出停机和 SMP 竞态需另行验证。

## 裸机后端（能力子集后端）

配置 `NANOSIG_PLATFORM=baremetal`，应用从单个执行上下文驱动信号槽与定时器。核心路径使用静态存储，`ns_init()` 初始化定时器管理器，整个过程不创建线程、不使用堆。

### 时钟契约

在 `ns_init()` **之前**调用 `ns_baremetal_set_now_us(now_us)`。应用提供 `uint64_t now_us(void)`，返回单调不减的微秒时间，并在应用侧处理硬件计数器回绕。[裸机实现](baremetal/port.c)直接调用该函数，缺少时钟时初始化返回 `NS_E_INVAL`。计数器在低功耗模式下会停走的系统还要考虑休眠期间的时间补偿。

### 单静态 loop 与驱动接口

1. 调用 `ns_loop_create`，将 `stack_size` 和 `flags` 保持为 0。`queue_byte_capacity` 取 2 的幂，不能超过 `NANOSIG_BAREMETAL_LOOP_QUEUE_BYTES`，否则返回 `NS_E_INVAL`。请求更小容量时仍使用编译期的实际容量。缩小[静态队列](../docs/BUILD_CONFIG.md#平台与运行时入口)后，要检查默认请求是否仍然可用。已有实例时再次创建返回 `NS_E_EXISTS`。
2. 包含 [nanosig_baremetal_api.h](baremetal/nanosig_baremetal_api.h)，在最外层主循环调用 `ns_loop_poll(loop, 0u)`。每轮先将到期定时器的回调入队，再派发队列中的记录。slot 中禁止重入 poll，以免重复消费当前记录。
3. 检查返回值。[轮询实现](../src/nanosig.c)会转交定时器派发的首个错误，例如队列已满。未创建或已销毁的 loop 返回 `NS_E_INVAL`，运行时已关闭则返回 `NS_E_SHUTDOWN`。`max_wait_us` 为 0 只跑一轮，非零最多跑 `NANOSIG_BAREMETAL_POLL_MAX_ROUNDS` 轮（默认 4）。轮数耗尽本身不报错。**poll 不睡眠，也不保证在给定微秒数内返回。**
4. 需要休眠时调用 `ns_loop_next_timeout(loop, &us)`，结合其他唤醒源决定睡眠时长。没有已启动的定时器时，`us` 为 `NS_PLATFORM_WAIT_INFINITE_US`。退出时停止轮询，按[资源释放顺序](../docs/THREAD_LOOP_BINDING.md#退出顺序)清理。销毁 loop 会丢弃未派发的记录。

### 生命周期与不可用 API

[裸机平台头](baremetal/nanosig_platform_port.h)定义唯一的能力判定宏 `NANOSIG_BAREMETAL`。mutex、wakeup、waitset 和 thread 的占位类型只为满足公共声明。`ns_platform_event_t` 由通用头定义。裸机的 `port.c` 仅导出三个 `ns_platform_*` 功能函数，即 `ns_platform_init`、`ns_platform_shutdown`、`ns_platform_clock_monotonic_us`。`ns_platform_abi_baremetal` 是只读探针数据。

分配、锁、线程、wakeup、event、waitset 以及 watcher、broker 在裸机上均不可用。引用这些接口或 `ns_loop_start`、`ns_loop_stop`、`ns_loop_run`、`ns_loop_quit` 会导致链接失败。[顶层源码清单](../CMakeLists.txt)还排除了 `src/ds/ns_hashtbl.c`。

### 格式化与调试

[格式化实现](../src/ns_formatio.c)的弱函数 `stdout_write` 默认丢弃输出。裸机需要日志时，由应用提供自己的实现。运行时全局默认等级为 `NS_DBG_DEBUG`，模块编译期默认等级为 `NS_DBG_SYS`。调低全局等级或去掉时间戳时见[日志配置](../docs/BUILD_CONFIG.md#工具模块入口)。

整数实际数字超过 16 位，或浮点格式化所需的临时数字缓冲超过 16 字节时，裸机没有堆可供扩展，整个数值字段会被跳过，其他文字仍会输出。例如 `%b` 显示 65536 需要 17 个二进制数字，`%llu` 显示 10 的 16 次方需要 17 个十进制数字。该限制针对数字缓冲，字段填充宽度另算。

### 宿主验证范围

[裸机测试](../test/baremetal/main.c)在开发主机上注入可控时钟，验证单例、超时、到期派发和失败路径。[C++ 测试](../test/baremetal/test_cpp_link.cpp)验证链接。配置阶段的[反向用例](../test/baremetal/no_watcher.c)要求 `ns_watcher_init` 无法链接。宿主测试没有覆盖目标交叉工具链、原子操作实现、链接脚本、真实时基、低功耗和中断行为。

## MPSC 预留与抢占

如果同核高优先级生产者在低优先级生产者持有 busy 时抢占，并持续等待 busy 清除，后者就无法继续运行。[记录环](../src/ds/ns_mpsc_record_ring.c)在尝试取得 busy 前调用 `ns_platform_preempt_enter`，取得后复核容量、初始化记录头、发布写位置并清除 busy，再调用 `ns_platform_preempt_leave`。队列已满也须先清除 busy 再退出保护区。载荷复制和最终提交放在保护区外。跨核生产者仍由 [CAS 和内存序](../docs/MPSC_MEMORY_ORDER.md)协调。

每个后端头自行定义 `ns_platform_preempt_state_t` 和两个内联钩子。调用者在同一任务内按嵌套顺序配对，保护区内只做预留操作，避免阻塞、分配、唤醒和调用用户回调。

| 后端 | 恢复方式 |
|---|---|
| [FreeRTOS](freertos/nanosig_platform_port.h) | `taskENTER_CRITICAL` 和 `taskEXIT_CRITICAL` 依靠内核嵌套计数恢复。状态值仅是标记，不能恢复应用手工修改的中断掩码。 |
| [Zephyr](zephyr/nanosig_platform_port.h) | supervisor 任务保存 `irq_lock` 的 key，用 `irq_unlock` 恢复。用户态任务不能直接入队。 |
| 桌面与单执行上下文的裸机 | 两个钩子为空操作，不额外保证调度顺序。 |

这些钩子只用于任务上下文。**不支持在 ISR 中直接入队**，包括高于 FreeRTOS 内核屏蔽阈值的中断和 Zephyr 零延迟中断。[单元测试](../test/unit/test_mpsc_record_ring_preempt.c)替换钩子来验证进出边界和复制顺序。[MCXN947 实机回归](../test/hardware/README.md)记录单核 FreeRTOS 的实际中断和任务切换。SMP 上的抢占行为与保护开销要在对应目标测量。

## 新增后端清单

新增后端时保持其他后端实现和既有公开签名不变。需要扩展通用契约时，另行核对所有受影响后端。操作系统身份判断留在平台层。

| 步骤 | 完成条件 | [裸机验收](../docs/specs/深度访谈-裸机后端接入规格.md) |
|---|---|---|
| 1. 定义平台类型 | `platform/<后端>/nanosig_platform_port.h` 提供句柄及有效性判断、wakeup、mutex、thread、waitset 类型、ABI 探针和抢占钩子。 | AC11、AC2。仅后端头定义 `NANOSIG_BAREMETAL`。 |
| 2. 实现原语 | `port.c` 实现[平台接口](../include/nanosig/nanosig_port.h)中的外部函数。只实现部分能力时按下方规则验证。 | AC2、AC3。核对三个功能函数。 |
| 3. 接入构建 | 在 [Platform.cmake](../cmake/Platform.cmake) 同时选入实现和头文件路径。自带构建系统的 RTOS 可参考 [Zephyr 入口](../zephyr/module.yml)。 | AC1。检查源码裁剪和公开配置。 |
| 4. 编译检查 | 重新配置对应预置，零警告完成构建。 | AC1。平台头通过[编译契约](../test/unit/test_platform_contract_compile.c)。 |
| 5. 验证平台契约 | 桌面运行 `nanosig_test_platform_backend`。RTOS 使用各自的契约测试，覆盖生命周期、注册和移除、超时、单个和多个事件源。 | AC12、AC13。用宿主假时钟测试及负向链接检查。 |
| 6. 运行完整测试 | 按[本地复现](../docs/CI.md#本地复现)构建 `api-compile-checks` 并运行对应预置的 CTest。Zephyr 运行模块构建和 ztest。 | AC13。核对 `baremetal-debug` 及其 ASan、UBSan 预置。 |
| 7. 按需测量性能 | 按[基准说明](../docs/agents/bench/AGENTS.md)记录环境和测量值。 | 可选。宿主假时钟无法反映 MCU 延迟。 |

### 能力子集后端的替代规则

第 2、5 步按实际支持的能力调整。用 `nm` 核对后端对象导出的 `ns_platform_*` 函数集合，区分函数和只读数据。对缺失的能力保留未定义符号，检查[负向链接测试](../test/CMakeLists.txt)确实到达链接阶段并报告预期缺失的符号。对已支持的能力，注册独立的宿主 CTest 用例。裸机各项判据详见[接入计划](../docs/plans/子计划-裸机后端接入.md)。
