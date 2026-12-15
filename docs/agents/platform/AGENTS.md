# 平台接入与验证

从 [nanosig_port.h](../../../include/nanosig/nanosig_port.h) 确认受影响的原语。通用契约变化时逐一核对下表中提供该能力的后端。新增后端同时提供实现、契约测试和[平台说明](../../../platform/README.md)。

## 共用约束

- **类型与实现**使用同一后端目录的 `nanosig_platform_port.h` 和 `port.c`。[顶层 CMake](../../../cmake/Platform.cmake) 通过 `PUBLIC` 包含路径把该目录传给调用方，Zephyr 使用独立模块入口。通用头按固定文件名引入平台类型。核对 `NS_PLATFORM_ABI_PROBE` 和[编译契约](../../../test/unit/test_platform_contract_compile.c)。
- **存储**由调用方提供。wakeup、mutex、waitset 配对使用 `init/deinit`，线程使用 `init/join`。按值存储的对象用显式状态标志跟踪初始化。Zephyr 线程对象和栈的所有权见下表。
- **线程栈**按字节传给 `ns_platform_thread_init`，0 选后端默认值。`ns_platform_thread_stack_range` 的下界是可接受的最小非零请求。单位换算和范围检查留在后端。broker 线程执行 watcher handler，估算 `NANOSIG_BROKER_STACK_SIZE` 时计入最深回调的用栈。
- **等待**分别验证 loop 的单个 wakeup 和 broker 的 waitset。宿主 waitset 测试用[原生等待对象](../../../test/test_helpers.h)，覆盖初始化、增删、超时、单个及多个对象就绪、注销后再注册。

## 按后端验证

| 后端 | 实现约束 | 验证 |
| --- | --- | --- |
| [Linux](../../../platform/linux/port.c)、[macOS](../../../platform/macos/port.c)、[Windows](../../../platform/windows/port.c) | 同步修改通用线程、锁和等待契约。分别核对 epoll、kqueue、WaitForMultipleObjects。Windows 用 `_beginthreadex`，最小栈值由本库规定。 | 在对应宿主运行 Release 预置，确认 [nanosig_test_platform_backend](../../../test/unit/test_platform_backend.c) 通过。 |
| [FreeRTOS](../../../platform/freertos/port.c) | 每个 wakeup 使用独立二值信号量，queue set 只支持 IN。栈字节数向上取整为 `StackType_t` 字数。 | 用 `freertos-release` 跑 [POSIX 环境的 waitset 和 broker 测试](../../../test/freertos/)。验证 MPSC 抢占时，另查 [MCXN947 实板用例](../../../test/hardware/README.md)的工程前提。 |
| [Zephyr](../../../platform/zephyr/port.c) | 经 [Zephyr module](../../../zephyr/CMakeLists.txt) 构建，启用 [CONFIG_NANOSIG_ZEPHYR](../../../zephyr/Kconfig)，核对多线程、poll、动态线程栈和非零堆。后端在 init 分配线程对象和内核栈，join 后回收。仅轮询线程在 `ns_platform_event_drain` 中复位 `k_poll_signal`。 | 用 `native_sim/native/64` 跑 [ztest](../../../test/zephyr/)，核对电平触发、注销和栈边界。 |
| [裸机](../../../platform/baremetal/port.c) | 初始化前注入单调微秒时钟。单个静态 loop 由应用轮询，引用线程、waitset 或 broker 等未提供的能力时应在链接阶段失败。 | 用 `baremetal-debug` 重新配置，确认 `ns_watcher_init` 负向链接检查通过，再跑[假时钟及 C++ 链接测试](../../../test/baremetal/)。 |

静态模块按目标文件格式选择 [ELF、Mach-O 或 PE 注册实现](../../../platform/module/)，选择规则和验证见[模块链接](../cmake/AGENTS.md#模块链接)。
