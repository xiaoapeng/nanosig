# nanosig

nanosig 是一个 C11 信号槽库，支持 Linux、macOS、Windows、FreeRTOS、Zephyr 和裸机。发送方发出信号（signal），接收方在连接时指定回调（slot）和事件循环（loop）。**驱动这个 loop 的线程执行回调。裸机则在主循环轮询时执行。**

例如，按键驱动只上报键值。应用可以把界面更新和数据记录分别接到两个 loop，无需在驱动里管理这两个线程。每个连接各占一条队列记录，发送路径使用预分配的空间。

## 跑通第一个示例

准备 CMake 3.20+、C11 和 C++ 编译器。在 Linux 或 macOS 上，从仓库根目录运行下面三条命令。Windows 使用 MinGW-w64 的 GCC、G++ 和 Ninja，配置时在第一条命令末尾加 `-G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++`。

```sh
cmake -S . -B build/demo -DCMAKE_BUILD_TYPE=Debug
cmake --build build/demo --target nanosig_demo_same_thread
ctest --test-dir build/demo -R "^nanosig_demo_same_thread$" --output-on-failure --no-tests=error
```

看到 `nanosig_demo_same_thread` 显示 `Passed` 即可。程序成功时无需打印日志。打开[示例源码](demos/demo_same_thread.c)，按以下顺序看一次投递。

1. `ns_signal_connect_typed` 把两个信号接到同一个 loop。一个传递采样值，另一个用 `ns_no_payload_t` 表示无载荷。
2. `ns_signal_emit` 先发送数值 42，再以 `NS_NO_PAYLOAD` 发送退出通知。此时 loop 还没运行，两个回调都在排队。
3. `ns_loop_run` 派发采样回调和退出回调。后者调用 `ns_loop_quit`。程序检查收到的值和退出标志，再断开连接并释放资源。

要改成自己的程序，可以从[独立的 C11 示例](docs/API_DESIGN.md#发送并验证一次信号)开始。要看两个线程怎样互相通知、如何把定时器和按键事件串起来，见[示例索引](demos/README.md)。

## 接入应用

将仓库作为应用的 `nanosig/` 子目录，并将[单文件示例](docs/API_DESIGN.md#发送并验证一次信号)保存为 `main.c`。下面是一个桌面工程的完整 CMake 入口。

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_app LANGUAGES C CXX)

set(NANOSIG_BUILD_DEMOS OFF CACHE BOOL "")
set(NANOSIG_BUILD_TESTS OFF CACHE BOOL "")
set(NANOSIG_BUILD_API_CHECKS OFF CACHE BOOL "")
add_subdirectory(nanosig)

add_executable(my_app main.c)
target_link_libraries(my_app PRIVATE nanosig::nanosig)
```

CMake 目标会提供头文件搜索路径、生成的版本头和平台配置。[手工编译源码](docs/BUILD_CONFIG.md#直接集成源码与-zephyr)时，凡是编入 broker 的后端都要定义 `NANOSIG_BROKER_STACK_SIZE`，单位为字节，0 表示[平台默认栈](platform/README.md#broker-线程的栈)。CMake 和 Zephyr module 自动提供这个定义，裸机不编入 broker。

在应用根目录运行 `cmake -S . -B build`，再运行 `cmake --build build --target my_app`。运行生成的 `my_app`，退出码为 0 表示示例收到了预期的值。

| 运行环境 | 驱动方式 | 平台事件 |
|---|---|---|
| Linux、macOS、Windows | 当前线程运行 `ns_loop_run`，或用 `ns_loop_start` 启动后台线程 | [watcher](docs/BROKER_DESIGN.md) 监听 POSIX 文件描述符或 Windows 句柄 |
| [FreeRTOS](platform/README.md#freertos-后端) | 在任务里初始化和驱动 loop，启用 `configUSE_QUEUE_SETS` | 用 queue set 监听队列或信号量。注销数据队列前先处理需要保留的消息 |
| [Zephyr](platform/README.md#zephyr-后端) | 在线程中运行，启用 `CONFIG_POLL` | 用 `k_poll_signal` 通知 broker |
| [裸机](docs/THREAD_LOOP_BINDING.md#裸机轮询) | 在 `ns_init` 前注入单调微秒时钟，主循环反复调用 `ns_loop_poll` | 单个静态 loop 支持信号和定时器，无 broker 和 watcher |

中断里使用平台提供的 ISR 接口，把工作交给任务或主循环。例如在 FreeRTOS 中用 `xSemaphoreGiveFromISR` 通知信号量，由 watcher 回调发出应用信号。nanosig 的 `emit`、`quit` 等 API 只在任务、线程或裸机主循环中调用。

## 选择事件源

| 需求 | 入口 | 执行位置 |
|---|---|---|
| 发送数据或无参数通知 | [信号的初始化、连接与发送](docs/API_DESIGN.md#选择连接接口) | 连接指定的 loop 执行 slot |
| 延时一次或周期执行 | [定时器](docs/TIMER_DESIGN.md)到期时发送内嵌的 `timer.signal` | slot 同样在目标 loop 执行 |
| 处理句柄就绪 | [注册 watcher](docs/BROKER_DESIGN.md)，读净事件源 | handler 直接在 broker 线程执行。耗时工作通过应用信号交给 loop |

## 应用模块自动注册

多个模块需要按依赖顺序启动时，将应用链接到 `nanosig::modules`。它会传递核心库依赖。模块源文件引入 `<nanosig/nanosig_module.h>`，定义 `int heartbeat_init(void)` 和 `void heartbeat_deinit(void)` 后，在文件作用域单独写一行。

```c
ns_biz_module_export(heartbeat_init, heartbeat_deinit);
```

驱动、中间层、业务依次使用 `ns_driver_module_export`、`ns_mid_module_export`、`ns_biz_module_export`。每层按 0 到 9 启动，默认 5。同级按链接布局排列。存在先后依赖时，为被依赖方指定更早的级别，例如 `ns_biz_module_level2_export`。[全部导出宏](include/nanosig/nanosig_module.h)

1. 应用创建 loop。模块需要借用它时，先用 `ns_loop_set_default(loop)` 登记，再调用 `ns_module_init()`。模块用 `ns_loop_get_default()` 取得指针，检查非空后显式传给连接接口。
2. 初始化成功后驱动 loop。**初始化失败的模块自行释放本次申请的资源**。框架只逆序清理此前启动成功的模块，跳过后续模块并返回原错误。
3. 正常退出时先停止派发，再调用 `ns_module_deinit()`。成功与失败路径都要在销毁 loop 前[撤销登记并等借用者退出](docs/THREAD_LOOP_BINDING.md#退出顺序)。

若模块编译成功却没有执行，先查[静态库提取和链接脚本](docs/BUILD_CONFIG.md#应用模块自动注册)。[模块测试](test/unit/test_module.c)覆盖启动顺序、失败回滚和默认 loop 的可用时间。

## 排查运行问题

| 现象 | 先查什么 |
|---|---|
| 发送成功却没有回调 | 确认这个信号已有连接，且[目标 loop 在派发](docs/THREAD_LOOP_BINDING.md#选择驱动方式)。`NS_OK` 不保证接收方已处理 |
| 广播只送达部分订阅者 | [逐个入队](docs/API_DESIGN.md#发送结果)遇到满队列会返回 `NS_E_QUEUE_FULL`，之前成功的记录仍保留。直接重发可能重复投递 |
| 每次发送都返回 `NS_E_INVAL` | 核对初始化类型、发送字节数和[单条记录上限](docs/THREAD_LOOP_BINDING.md#配置队列和线程栈) |
| 断开后还有回调 | [断开连接](docs/API_DESIGN.md#断开连接)只影响后续入队。保留 `user_data` 和载荷中指向的对象，直到相关回调结束或记录被丢弃 |
| 后台 loop 无法退出 | slot 里用 `ns_loop_quit`，由控制线程调用 `ns_loop_stop` 等待退出。销毁前核对[清理顺序](docs/THREAD_LOOP_BINDING.md#退出顺序) |

### 调试输出

引入 [ns_debug.h](include/nanosig/ns_debug.h)，先用 `ns_sysln("ready")` 确认输出路径。桌面后端默认写 stdout，Zephyr 写控制台，FreeRTOS 和裸机默认丢弃。需要串口或 RTT 日志时，在应用中实现以下签名，裸机将函数名换为 `stdout_write`。

```c
void platform_stdout_write(void *stream, const uint8_t *buf, size_t size);
```

写入函数只把这 `size` 个字节交给输出设备。在里面再次调用调试宏会重入日志锁。若只有部分日志缺失，先查模块宏的编译期等级，再查 `ns_dbg_set_level()` 设置的运行时等级。运行时只能显示编译时保留的日志。[日志宏与构建参数](docs/BUILD_CONFIG.md#工具模块入口)

## 深入阅读

[运行时架构](docs/ARCHITECTURE.md) · [数据结构与存储](docs/DATA_STRUCTURES.md) · [MPSC 内存序](docs/MPSC_MEMORY_ORDER.md) · [平台移植](platform/README.md) · [构建和测试](docs/CI.md#本地复现) · [基准结果](bench/results/README.md) · [MIT 许可](LICENSE)
