# 测试注册与验收

在[测试清单](../../../test/CMakeLists.txt)的对应平台分支注册用例。新增行为同时覆盖正常路径和边界或失败路径。

| 要验证的行为 | 放在哪里、怎样验证 |
| --- | --- |
| 公开宏、类型和函数签名 | 在 [unit/](../../../test/unit/) 用 `nanosig_add_api_compile_check` 登记只编译用例。C++ 传 `LANGUAGE CXX`。构建 `api-compile-checks`，确认对应目标被执行。 |
| 运行时返回值、资源释放或 ABI | 用 `nanosig_add_test_program` 注册可执行单元测试。C++ 默认初始化等涉及字段值的行为参考[运行时兼容测试](../../../test/unit/test_cpp_compat_runtime.cpp)。 |
| 多组件协作 | 在 [integration/](../../../test/integration/) 添加场景。需要独立运行时，用 `SCENARIO_MAIN` 注册并核对对应分层测试。依据[CI 测试标签](../../CI.md)区分快速、夜间和长稳用例。 |
| 平台特有行为 | 按[各后端验证要求](../platform/AGENTS.md)选择宿主、FreeRTOS、Zephyr、裸机或实板用例。 |
| 构建选项与宏传播 | 用 [test/cmake/](../../../test/cmake/) 夹具和独立 `TEST_BINARY_ROOT`，按[配置回归](../../BUILD_CONFIG.md#配置回归验证)单独运行，避免普通 CTest 递归配置整个工程。 |

对可能阻塞的测试设置 `TIMEOUT`，长稳测试另加标签。日常 MPSC 压测时长遵循[仓库规范](../../../AGENTS.md)。运行 CTest 时用 `-R` 选择目标、`--no-tests=error` 防止匹配为空。核对实际执行的用例和退出状态。并发改动再跑相关 sanitizer 预置。
