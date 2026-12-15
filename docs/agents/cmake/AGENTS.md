# 构建配置

从[顶层目标](../../../CMakeLists.txt)追到对应的 CMake 函数。编译选项限定到目标，设置选项用 `nanosig_apply_*`，注册目标用 `nanosig_add_*`。改动后至少重新配置一个受影响的预置并完成构建。

| 改动 | 实现和验收 |
| --- | --- |
| 编译警告与预处理 | [CompileWarnings.cmake](../../../cmake/CompileWarnings.cmake) 保留 MSVC 的 `/Zc:preprocessor`，公开宏依赖标准预处理语义。 |
| 模块配置与 ABI | [ModuleConfig.cmake](../../../cmake/ModuleConfig.cmake) 沿用 C 宏名。空值沿用源码默认，显式 `0` 交给对应校验。公开头可见的值用 `PUBLIC`，仅实现使用的值用 `PRIVATE`。改动 [MPSC 缓存行间距](../../../cmake/CacheLine.cmake)时核对库与调用方的结构布局。按[配置回归](../../BUILD_CONFIG.md#配置回归验证)单独运行相关夹具。 |
| 编译契约 | [ApiCompileChecks.cmake](../../../cmake/ApiCompileChecks.cmake) 复用库的公开包含路径和宏定义，只检查语法。验证 `NANOSIG_BUILD_TESTS=OFF` 且 `NANOSIG_BUILD_API_CHECKS=ON` 时仍可构建 `api-compile-checks`。 |
| 可执行程序 | 在测试、示例或基准各自的 `CMakeLists.txt` 调用 [nanosig_add_test_program](../../../cmake/TestPrograms.cmake)，保留构建根目录作为输出位置和 CTest 工作目录。 |
| Sanitizer | [插桩选项](../../../cmake/Sanitizers.cmake)和[审计目标](../../../cmake/SanitizeAll.cmake)分别维护。工具链支持时配置对应 sanitizer 预置，构建后分别运行 CTest 和 `sanitize-all`。未开启 sanitizer 时该目标只输出提示。 |

## 模块链接

[ModuleRegistry.cmake](../../../cmake/ModuleRegistry.cmake) 把模块注册实现放入 `nanosig::modules`。ELF 默认附加[链接脚本](../../../platform/module/elf/nanosig_module.ld)。只有集成方自行收集注册段并提供边界符号时才传 `PROVIDED_LINKER_SECTION`。

运行 `nanosig_test_module` 和 `nanosig_test_module_empty` 核对有记录与空表两种情况。CMake 3.24 及以上还要运行 `nanosig_test_module_archive`，确认静态库中没有直接符号引用的注册记录仍能被收集。
