# CI 流程

## 本地复现

从仓库根目录运行。先用 `cmake --list-presets` 确认本机可选项。[预置文件](../CMakePresets.json)采用格式版本 6，需要 CMake 3.25+。Linux 和 macOS 使用 Make，Windows 使用 Ninja 和 MinGW-w64。

**Linux 和 macOS**　下面以 macOS 的 UBSan 为例。换成 `linux-debug-ubsan` 可在 Linux 重现同类检查。只验证普通构建时用 `macos-release` 或 `linux-release`。

```sh
preset=macos-debug-ubsan
cmake --preset "$preset"
cmake --build --preset "$preset"
cmake --build --preset "$preset" --target api-compile-checks
ctest --preset "$preset" -LE nightly --no-tests=error
cmake --build --preset "$preset" --target sanitize-all
```

**Windows**　源码使用 GNU 扩展，broker 测试依赖 POSIX 线程。用 `gcc -v` 确认 `Thread model` 是 `posix`，再按 CI 显式指定编译器。

```powershell
cmake --preset windows-release -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build --preset windows-release
ctest --preset windows-release -LE nightly --no-tests=error
```

**核对结果**　用 `ctest --test-dir build -N -LE nightly` 查看实际登记的用例，再对照测试输出检查目标用例已运行且通过。上例额外使用 `--no-tests=error`，让空测试集直接报错。宿主和 FreeRTOS 预置共用 `build/`，**切换预置后先重新配置再构建**。裸机预置各用独立的 `build-baremetal-*` 目录。若曾关闭测试或修改参数，检查构建目录内的 CMakeCache.txt。自定义[模块配置](BUILD_CONFIG.md#工具模块入口)会保留。

**区分运行和审计。** CTest 执行测试，`sanitize-all` 另做[静态检查](#sanitizer-与-sanitize-all)。Release 预置没有启用 sanitizer，输出 `no sanitizer enabled` 表示没有运行审计。

## 总览

| 任务 | 工作流 | 覆盖 |
|---|---|---|
| PR 或推送到 `master` | [快速 CI](../.github/workflows/ci.yml) | 桌面、FreeRTOS、裸机和 Zephyr。CTest 排除 `nightly` 标签。 |
| 每天 02:17 UTC 或手动指定分支 | [夜间 CI](../.github/workflows/nightly.yml) | Linux ThreadSanitizer 运行完整 CTest，包含长时集成用例。 |

工作流列出会运行的作业。合并前按[交付规则](../AGENTS.md#提交与交付)和当前 PR 的必需检查核对同一提交。

## 快速 CI（`ci.yml`）

| 作业 | 运行环境和配置 | 需要核对 |
|---|---|---|
| `linux` | Ubuntu，ASan、UBSan、Release | 各预置运行 CTest 和 `sanitize-all`。Release 另跑 `python3 cmake/scripts/review_docs.py validate`。 |
| `macos` | macOS，ASan、UBSan、Release | 各预置运行 CTest 和 `sanitize-all`。若 ASan 在首个测试前挂起，查 dyld 与 ASan 初始化栈及 runner 镜像版本。 |
| `windows` | Windows，`windows-release` | 运行 CTest，`sanitize-all` 只输出提示。仓库另有 `windows-debug-asan` 预置，快速 CI 不使用它。 |
| [`freertos`](#freertos) | Ubuntu、macOS 各自串行跑 Release、ASan、UBSan | 每轮都运行宿主 POSIX 移植测试，不调用 `sanitize-all`。 |
| [`baremetal`](#baremetal) | Ubuntu，Debug、ASan、UBSan | 三轮均检查 watcher 链接失败并执行 CTest，后两轮另跑 `sanitize-all`。 |
| [`zephyr`](#zephyr) | Ubuntu，Zephyr `native_sim/native/64` | 直接运行 ztest 可执行文件。 |

[常规目标](../cmake/CompileWarnings.cmake)默认启用 `NANOSIG_WERROR=ON`，[Zephyr 测试应用](../test/zephyr/prj.conf)启用 `CONFIG_COMPILER_WARNINGS_AS_ERRORS=y`。出现新警告时修正代码，保留这两项检查。

### FreeRTOS

依次用 `freertos-release`、`freertos-debug-asan`、`freertos-debug-ubsan` 执行[本地复现](#本地复现)中的配置、构建和 CTest。[FreeRTOSPosix.cmake](../cmake/FreeRTOSPosix.cmake) 通过 FetchContent 获取 FreeRTOS-Kernel V11.1.0。macOS 让 pthread 使用宿主默认栈，Linux 使用上游 POSIX 移植。升级内核后若补丁定位失败，核对 `pthread_attr_setstacksize` 的调用位置。

检查 waitset、broker、MPSC 抢占和平台头契约用例。该移植在 TSAN 下曾于测试前挂起，线程竞争由 Linux 宿主夜间作业另测。验证 Cortex-M 上的实际抢占交错见 [MCXN947 实机回归](../test/hardware/README.md)。

### Baremetal

用 `baremetal-debug`、`baremetal-debug-asan`、`baremetal-debug-ubsan` 在宿主工具链下运行。配置时 CMake 用[负向用例](../test/baremetal/no_watcher.c)尝试链接 `ns_watcher_init`。裸机不提供 watcher，预期看到 `baremetal: ns_watcher_init correctly absent (link-time gate ok)`。配置中止时核对链接诊断，排除头文件缺失和语法错误。运行时用假时钟验证轮询与定时器。

### Zephyr

在 Linux 准备 Zephyr v3.7.0 的 west 工作区、Ninja、设备树编译器和 Zephyr Python 依赖，完整安装步骤见[工作流](../.github/workflows/ci.yml)。从 nanosig 根目录记录路径，进入已初始化的 west 工作区。以下假设该工作区位于当前目录下的 `zephyrproject`。

```sh
nanosig_root=$PWD
cd zephyrproject
export ZEPHYR_TOOLCHAIN_VARIANT=host
west build -b native_sim/native/64 -d build-nanosig "$nanosig_root/test/zephyr"
./build-nanosig/zephyr/zephyr.exe
```

[测试工程](../test/zephyr/CMakeLists.txt)用 `EXTRA_ZEPHYR_MODULES` 加载本仓库。确认 [`nanosig_zephyr` 测试套件](../test/zephyr/src/main.c)通过。该路径使用宿主工具链，覆盖 `k_poll_signal`、线程和 broker。实板 tick 精度、栈溢出与 SMP 行为需要单独验证。

## 夜间 CI（`nightly.yml`）

在 Linux 上复现 `linux-tsan` 时，保留全部测试。

```sh
cmake --preset linux-debug-tsan
cmake --build --preset linux-debug-tsan
ctest --preset linux-debug-tsan
```

在 GitHub 上手动验证已推送的特性分支时，先确认分支名与目标提交。触发后按分支、提交 SHA 和触发时间选中本次运行，再用 `gh run watch <运行编号> --exit-status` 跟踪结果。

```sh
branch=$(git branch --show-current)
gh workflow run nightly.yml --ref "$branch"
gh run list --workflow nightly.yml --branch "$branch" --event workflow_dispatch \
  --json databaseId,headSha,createdAt,status,conclusion,url
```

本地 macOS TSAN 曾因无法识别 wakeup 同步而误报。以 Linux 夜间作业核对线程竞争，保留本地报告供排查。

## 测试标签与 `-LE nightly`

[测试注册](../test/CMakeLists.txt)中的 `LABELS` 决定过滤结果。`-LE nightly` 仅排除带 `nightly` 标签的用例，仍会运行无标签的单元测试、演示和编译检查。用 `ctest --test-dir build -N -L nightly` 列出夜间增加的用例。

| 用例 | 快速 CI | 夜间 CI |
|---|---|---|
| `nanosig_test_integration_layer1`、`layer2`、`nanosig_test_scenario_*` | 运行 | 运行 |
| `nanosig_test_mpsc_record_ring_stress` | 20 秒 | 20 秒 |
| `nanosig_test_integration_layer3`、`nanosig_test_integration_hive` | 排除 | 运行 |

MPSC 压测虽有 `long-stability` 标签，CTest 在两条流水线中都设 `NS_MPSC_RECORD_RING_STRESS_DURATION_SEC=20`。需要验证默认长时负载时，单独运行未设置该变量的测试二进制。

## API 编译期契约检查（`api-compile-checks`）

`NANOSIG_BUILD_API_CHECKS=ON` 时，即便关闭运行时测试，也可单独构建 `api-compile-checks`。[编译检查函数](../cmake/ApiCompileChecks.cmake)用库公开的头文件路径和宏执行语法检查，并注册同名 CTest。若编译通过但运行异常，仍需检查最终链接和实际对象布局。

- **各顶层后端**都检查平台头。FreeRTOS 的 API 检查只注册此项，使用对应的内核与移植层头文件。
- **宿主与裸机**另查宏组合、数据结构、类型、C++ 兼容性。[C++11 静态断言检查](../test/cmake/static_assert/CMakeLists.txt)要求真断言编译通过、假断言编译失败，后者的 `Failed` 是预期输出。
- **宿主**另查 broker 契约。改动编译定义和 ABI 时，补跑[独立应用配置检查](BUILD_CONFIG.md#配置回归验证)。

## Sanitizer 与 `sanitize-all`

[Sanitizers.cmake](../cmake/Sanitizers.cmake) 控制插桩。`NANOSIG_ENABLE_ASAN` 与 `NANOSIG_ENABLE_TSAN` 互斥，`NANOSIG_ENABLE_UBSAN` 独立。[SanitizeAll.cmake](../cmake/SanitizeAll.cmake) 为启用的 sanitizer 注册审计目标，Windows 跳过 TSAN 审计。

检查[审计脚本](../cmake/scripts/audit_runner.sh)的四段输出。A1 编译 API 契约，A2 核对配置，A3 检查公开头文件的线程安全说明，A4 检查 UTF-8 和乱码。完整验收需启用 API 检查并准备 Python 3。确认四段实际执行，末尾出现 `sanitize-all audit OK`，另记所有跳过项。
