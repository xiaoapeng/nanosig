# 头文件边界

- **公开接口**放在 [include/nanosig/](../../../include/nanosig/)，遵循[公开 API 契约](nanosig/AGENTS.md)。检查用户能否只包含目标头文件就调用它。使用包含保护，C 函数声明加 `extern "C"` 保护，C++ 模板放在该区块外。
- **入口头** [nanosig.h](../../../include/nanosig/nanosig.h) 汇总核心接口。静态模块单独包含 `<nanosig/nanosig_module.h>` 并链接 `nanosig::modules`，避免普通用户依赖模块注册后端。
- **内部接口**沿用 [internal/](../../../include/nanosig/internal/) 的写法，供实现与测试共享。平台类型通过 [nanosig_port.h](../../../include/nanosig/nanosig_port.h) 引入，具体类型由[后端](../platform/AGENTS.md)提供。
- **版本**取自[顶层工程](../../../CMakeLists.txt)的 `project(VERSION)`。要改生成格式，编辑[模板](../../../include/nanosig/nanosig_version.h.in)。

包含关系变化后重新配置并构建。在宿主构建 `api-compile-checks` 检查 C11 和 C++11 调用，另构建并运行[示例](../demos/AGENTS.md)。改公开布局或初始化宏时，还要跑 [C++ 运行时测试](../../../test/unit/test_cpp_compat_runtime.cpp)。
