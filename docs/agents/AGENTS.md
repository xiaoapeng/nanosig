# 按改动选择目录规范

先读[仓库规范](../../AGENTS.md)，再按改动查下表。跨目录改动同时核对涉及的接口和实现。

| 改动 | 先读 |
| --- | --- |
| 新增头文件、调整包含关系或 C/C++ 兼容性 | [头文件边界](include/AGENTS.md) |
| 修改公开类型、宏、所有权或生命周期 | [公开 API 契约](include/nanosig/AGENTS.md) |
| 改事件派发、MPSC、定时器、broker 或模块初始化 | [运行时实现](src/AGENTS.md) |
| 改平台原语、线程栈、waitset，移植后端 | [平台接入与验证](platform/AGENTS.md) |
| 改构建选项、编译检查、模块链接或 sanitizer | [CMake 配置](cmake/AGENTS.md) |
| 增补编译契约、单元、集成或压力测试 | [测试注册与验收](test/AGENTS.md) |
| 改可运行示例或文档中的调用方式 | [示例与清理路径](demos/AGENTS.md) |
| 测延迟或吞吐量、整理测量结果 | [基准测试](bench/AGENTS.md) |

职责或验证方式变化时，同步更新对应页和本索引。
