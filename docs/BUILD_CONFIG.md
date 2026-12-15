# 构建与模块配置

## 选择构建入口

- **运行仓库测试**　从根目录按 [CI 本地复现](CI.md#本地复现)选择预置、构建并运行测试。
- **用 CMake 接入应用**　从[桌面工程示例](../README.md#接入应用)开始。使用模块导出宏时，另按[模块链接方式](#应用模块自动注册)选择目标。
- **已有固件构建系统**　按[直接集成源码与 Zephyr](#直接集成源码与-zephyr)选择源文件、平台头和编译定义。

[顶层构建](../CMakeLists.txt)默认选择宿主后端。需要更换后端时，在 `add_subdirectory` 前设置 [`NANOSIG_PLATFORM`](../cmake/Platform.cmake)。库和应用必须使用同一后端的 `port.c` 和 `nanosig_platform_port.h`，链接目标会传递所需的头文件路径和公共宏。

| 目标 | 选择方式 | 接入条件 |
|---|---|---|
| Linux、macOS、Windows | `host` | 按目标系统选后端。Linux、macOS 链接 Threads，Windows 用 MinGW-w64。 |
| FreeRTOS 固件 | `freertos` | `NANOSIG_FREERTOS_INCLUDE_DIRS` 包含内核、移植层及 FreeRTOSConfig.h 所在目录。应用链接内核，启用 queue set、动态分配和互斥量。[编译检查](../platform/freertos/port.c) |
| 裸机 | `baremetal` | 仅编入单事件循环所需的功能。应用在 `ns_init()` 前用 `ns_baremetal_set_now_us()` 安装[单调微秒时钟](../platform/README.md#时钟契约)。 |
| Zephyr | [Zephyr module](../zephyr/module.yml) | 走 `west build`。顶层 CMake 收到 `NANOSIG_PLATFORM=zephyr` 会停止并提示接入方法。 |

`NANOSIG_BUILD_TESTS` 和 `NANOSIG_BUILD_API_CHECKS` 分别控制运行时测试和编译期检查。宿主演示与基准测试各有独立开关 `NANOSIG_BUILD_DEMOS` 和 `NANOSIG_BUILD_BENCH`，前者默认开启，后者默认关闭。

## 工具模块入口

[ModuleConfig.cmake](../cmake/ModuleConfig.cmake) 把同名 CMake 缓存变量转为 C 宏。`PUBLIC` 同时传给库、调用方和 API 检查，`PRIVATE` 只传给库。空值沿用源码默认值，`0` 是显式输入。同一构建目录会保留自定义参数，传 `-DNS_CONFIG_STDOUT_MEM_CACHE_SIZE=` 可重置该项。

| 配置项 | 默认值 | 输入 | 传播 |
|---|---|---|---|
| `NS_CONFIG_DEFAULT_DEBUG_LEVEL` | `NS_DBG_DEBUG` | 0–5 或对应的 [`NS_DBG_*` 等级](../include/nanosig/ns_debug.h) | PRIVATE |
| `NS_DBG_MODULE_LEVEL_DEFAULT` | `NS_DBG_SYS` | 同上 | PUBLIC |
| `NS_DBG_MODULE_LEVEL_` 加 `CORE`、`TIMER`、`BROKER`、`MPSC` 或 `PLATFORM` | 默认模块等级 | 同上 | PRIVATE |
| `NS_CONFIG_DEBUG_FLAGS` | 等级标签和单调时间戳 | C 表达式，如 `NS_DBG_FLAGS_DEBUG_TAG` | PUBLIC |
| `NS_CONFIG_DEBUG_ENTER_SIGN` | `"\n"` | 带双引号的 C 字符串 | PUBLIC |
| `NS_CONFIG_STDOUT_MEM_CACHE_SIZE` | 512 字节 | 正十进制整数 | PRIVATE |
| `NS_CONFIG_HASHTBL_MIN_SIZE` | 16 个桶 | 不小于 8 的 2 的幂 | PUBLIC |
| `NS_PLATFORM_WAIT_EMPTY_MAX_US` | 1000000 微秒 | 正十进制整数 | PUBLIC |

**分模块设置日志**时，用 `NS_DBG_MODULE_LEVEL_*` 设编译期等级，用 `NS_CONFIG_DEFAULT_DEBUG_LEVEL` 设运行时初值。应用自定义模块可用 `#define NS_DBG_MODULE_LEVEL_MY_APP NS_DBG_MODULE_LEVEL_DEFAULT` 继承默认等级。

以下命令在独立目录构建，打开 broker 的 Debug 日志，保留等级标签并使用 CRLF。

```sh
cmake -S . -B build/log-demo \
  -DNS_DBG_MODULE_LEVEL_BROKER=NS_DBG_DEBUG \
  -DNS_CONFIG_DEBUG_FLAGS=NS_DBG_FLAGS_DEBUG_TAG \
  '-DNS_CONFIG_DEBUG_ENTER_SIGN="\r\n"'
cmake --build build/log-demo --target nanosig
```

每项只接受一个编译定义。换行用转义字符，`'-DNS_CONFIG_DEBUG_ENTER_SIGN=""'` 关闭自动换行。含分号或实际换行的输入会被拒绝，日志标志表达式的语义由 C 编译器检查。
CMake 会丢弃含原始 `#` 的编译定义，导致库和 API 检查收到不同的公共宏。配置阶段会拒绝这种输入。要输出 `#`，传 `'-DNS_CONFIG_DEBUG_ENTER_SIGN="\043"'`。

## 应用模块自动注册

要使用[模块导出宏与生命周期回调](../README.md#应用模块自动注册)，把[桌面工程示例](../README.md#接入应用)末行的 `nanosig::nanosig` 换成 `nanosig::modules`。后者公开链接核心库，并提供 `<nanosig/nanosig_module.h>` 需要的注册表后端。按模块源码的组织方式选一种链接写法。

**有源码**时，把文件加入 `my_app`，或用 `OBJECT` 库把含注册记录的对象直接交给链接器。

```cmake
add_library(app_modules OBJECT heartbeat.c)
target_link_libraries(app_modules PRIVATE nanosig::modules)
target_link_libraries(my_app PRIVATE nanosig::modules app_modules)
```

**只有静态归档**时，普通链接会跳过没有外部符号引用的成员。CMake 3.24+ 且工具链支持 `WHOLE_ARCHIVE` 时，只对包含注册记录的库启用整库加载。

```cmake
target_link_libraries(my_app PRIVATE nanosig::modules
    "$<LINK_LIBRARY:WHOLE_ARCHIVE,app_modules_archive>")
```

若 ARM GNU 工具链未向 CMake 声明此特性，用 `"-Wl,--whole-archive" app_modules_archive "-Wl,--no-whole-archive"` 替换上例的生成器表达式。Apple 链接器用 `-force_load` 指定归档。

**自定义 ELF 链接脚本**时，参考[默认脚本](../platform/module/elf/nanosig_module.ld)，在可加载的只读区域按记录类型对齐表首，用 `KEEP(*(SORT(.ns_init_fini_array.*)))` 收集记录，导出 `__start_ns_init_fini_array` 和 `__end_ns_init_fini_array`。自建核心库的工程可引入 [ModuleRegistry.cmake](../cmake/ModuleRegistry.cmake)，调用 `nanosig_add_modules(app_registry my_core PROVIDED_LINKER_SECTION)` 并链接 `app_registry`，避免再注入默认脚本。

**验收时观察模块的初始化回调。** [空表也能启动成功](../test/unit/test_module_empty.c)。若 `ns_module_init()` 返回 `NS_OK` 却没有回调，先看链接映射文件中是否有对应的对象文件，再查注册段是否保留。`KEEP` 只能保留已参与链接的段。宿主测试覆盖[启动顺序、失败回滚和默认循环](../test/unit/test_module.c)，在仓库根目录用宿主预置构建后，运行 `ctest --test-dir build -R '^nanosig_test_module' --output-on-failure --no-tests=error` 单独复测。

## 平台与运行时入口

| 配置项 | 默认值 | 如何选择 |
|---|---|---|
| `NANOSIG_BROKER_STACK_SIZE` | 0 字节，使用后端默认值 | 非裸机，`PRIVATE`。按最深的 watcher 回调估算 [broker 栈](../platform/README.md#broker-线程的栈)。后台事件循环另用 `ns_loop_config_t.stack_size`。 |
| `NANOSIG_FREERTOS_WAITSET_CAP` | 32 | FreeRTOS 的 queue set 容量至少覆盖成员容量之和再加最大成员容量，计入 broker 自唤醒信号量。 |
| `NANOSIG_FREERTOS_TASK_PRIORITY` | 1 | FreeRTOS 后端创建任务时使用的优先级。 |
| `NANOSIG_BAREMETAL_LOOP_QUEUE_BYTES` | 1024 字节 | 至少 `3 * sizeof(size_t)`，取 2 的幂。实际容量固定，请求超过它会返回 `NS_E_INVAL`。缩小时同步调整 `queue_byte_capacity`。 |
| `NANOSIG_BAREMETAL_POLL_MAX_ROUNDS` | 4 | 裸机单次 `ns_loop_poll` 的轮数上限。`max_wait_us` 为 0 时只执行一轮。 |

表中除 broker 栈外的参数由对应后端以 `PUBLIC` 传播。`NANOSIG_BAREMETAL` 由平台头定义。

### MPSC 缓存行间距

`NS_MPSC_CACHELINE_ALIGNED` 和 `NS_MPSC_CACHELINE_SIZE` 决定 [`ns_mpsc_record_ring_t`](../include/nanosig/nanosig_mpsc_record_ring.h) 中读写位置与只读字段的间距。**修改任一项后，库和调用方要一起重新编译**，否则双方会按不同的偏移访问同一个对象。

顶层 CMake 在 `WIN32 OR UNIX` 时启用隔离，Zephyr 也启用。显式传 `-DNS_MPSC_CACHELINE_SIZE=128` 可指定目标 CPU 的间距，值须是至少 16 的十进制 2 的幂。传空值恢复自动选择。配置时检查 `MPSC cache-line spacing` 输出中的字节数和来源。

- **本机编译**　[配置期探针](../platform/cache_line_probe.c)在 [macOS](https://developer.apple.com/documentation/apple-silicon/addressing-architectural-differences-in-your-macos-code) 查询 `hw.cachelinesize`，在 [Linux](https://www.kernel.org/doc/Documentation/ABI/testing/sysfs-devices-system-cpu) 优先取各 CPU 缓存的 `coherency_line_size` 最大值，再尝试 `sysconf`，在 [Windows](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-cache_relationship) 取数据和统一缓存的最大行长。
- **交叉编译、目标架构或 SDK 不匹配、探测失败**　[CacheLine.cmake](../cmake/CacheLine.cmake) 回退到 64 字节。向其他机器发布时可显式指定部署目标的值。
- **Zephyr**　显式配置优先，其次依次尝试有效的 `CONFIG_DCACHE_LINE_SIZE`、设备树 `/cpus/cpu@0` 的 `d-cache-line-size`、64 字节。全局编译定义保证应用和库一致。

## 直接集成源码与 Zephyr

**自行编译源码**时，构建系统需要承担以下工作。

1. 根据[顶层工程](../CMakeLists.txt)的 `project(VERSION)` 展开[版本头模板](../include/nanosig/nanosig_version.h.in)，生成 `<生成目录>/nanosig/nanosig_version.h`。库和应用都加入 `include/`、生成目录及唯一选中的 `platform/<后端>/`。
2. 按 `NANOSIG_LIB_SOURCES` 展开核心与数据结构源文件，包含所选后端的 `port.c`。裸机去掉 `ns_broker.c` 和 `ns_hashtbl.c`。GCC、Clang 编译 `ns_formatio.c` 时加 `-ffp-contract=off`，避免浮点格式化末位跨平台漂移。
3. 编入 broker 时显式定义 `NANOSIG_BROKER_STACK_SIZE`，即使采用平台默认值也要传 `=0`。其他参数用编译器定义覆盖，公共参数对库和应用保持一致。手工启用缓存行隔离需定义 `NS_MPSC_CACHELINE_ALIGNED`，头文件默认间距为 64 字节。
4. 使用[模块注册](#应用模块自动注册)时，另编译 [ns_module.c](../src/ns_module.c) 和 [ELF、Mach-O 或 PE 后端](../platform/module)中的一个 `registry.c`，公开该目录以提供 `nanosig_platform_module.h`。

**Zephyr 应用**通过 [module 构建入口](../zephyr/CMakeLists.txt)编译核心库。参照[测试应用](../test/zephyr/prj.conf)启用 `CONFIG_NANOSIG_ZEPHYR=y` 和多线程，设置非零堆。[Kconfig](../zephyr/Kconfig) 自动选中 `POLL` 和动态线程栈支持，转发 `CONFIG_NANOSIG_BROKER_STACK_SIZE`。waitset 容量与线程优先级按 Kconfig、去掉 `CONFIG_` 前缀的编译定义、平台头默认值的顺序选取。工具模块参数需在 Zephyr 构建中设置编译定义，顶层缓存变量不会自动转发。该入口包含默认事件循环接口，未编入静态模块注册表。

## 配置回归验证

改动编译定义、默认值、参数校验或对象布局时，从仓库根目录单独运行以下检查。两份脚本都会配置和编译独立工程，常规 CTest 不运行它们。

```sh
work=$(mktemp -d)
cmake -DTEST_BINARY_ROOT="$work/modules" -P test/cmake/check_module_config.cmake
cmake -DTEST_BINARY_ROOT="$work/zephyr" -P test/cmake/check_zephyr_cacheline.cmake
```

- [模块配置检查](../test/cmake/check_module_config.cmake)用独立应用验证公共宏传播、私有宏隔离、日志门限与转义、缓冲和哈希表容量、C/C++ 布局与实际入出队。确认各组合 `passed`、非法输入 `all rejected`，关闭 API 检查的四种布尔写法都通过审计。
- [Zephyr 间距检查](../test/cmake/check_zephyr_cacheline.cmake)无需 SDK。确认优先级和回退用例均 `passed`，显式非法值被拒绝。验证后端运行行为另跑 [native_sim](CI.md#zephyr)。

<a id="本轮重构验证2026-11-07"></a>

## CMake 重构验证记录（2026-11-07）

以下为 `refactor/cmake-module-config` 相对 `db44636` 的历史记录，当前宿主测试范围用 `ctest --test-dir build -N` 查询。

- 默认宿主的 53 项测试名称、属性与程序路径一致。源文件及编译参数一致，仅对象文件迁到子目录。48 项公开预置展开后的原字段一致，新增后端、FreeRTOS POSIX 和覆盖率复位值。
- macOS Release、ASAN、UBSAN 常规测试各 51 项通过，两种 sanitizer 审计通过。裸机默认配置和自定义容量、轮数的 UBSAN 配置各通过 7 项，保留 watcher 负向链接检查。FreeRTOS POSIX Release 通过 3 项。
- 关闭运行时测试后，演示与基准测试独立构建并通过 8 项。针对 AppleClang 的两处 `size_t` 转 `double` 警告增加显式转换，保留百分位算法。
- 默认、自定义和零值参数通过库、应用及 C/C++ API 检查，覆盖空格路径、CRLF、位运算和非法输入。`review-docs-check` 无错误和警告，仅同步源码定位，保留原裁决。
- 当时未修改 CI 工作流，也未执行云端 CI、Linux、Windows、Zephyr 构建或 nightly 长测。
