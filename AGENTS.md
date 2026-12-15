# nanosig 协作规范

nanosig 是 C11 信号槽库。**连接时显式指定目标 loop。** 发送只把调用记录放进队列，slot 由目标 loop 派发。先从[可运行示例](demos/README.md)或失败的测试找到入口，再沿调用链核对公开契约和实现。

## 定位改动

| 要改的内容 | 先读 | 需要核对 |
|---|---|---|
| 公共头、宏、C++ 兼容 | [头文件规范](docs/agents/include/AGENTS.md) | 调用方、示例、正反向编译检查和公开布局 |
| loop、signal、模块注册、timer、broker 或队列 | [运行时规范](docs/agents/src/AGENTS.md)与[事件流](docs/ARCHITECTURE.md) | 谁持有存储、在哪个线程执行、失败和退出时谁清理 |
| 平台移植、时钟、线程、等待 | [后端规范](docs/agents/platform/AGENTS.md) | 逐个核对受影响后端。OS 预处理分支只放在 `platform/`，裸机按能力子集验证 |
| 构建、测试、示例或基准 | [按目录选择规范](docs/agents/AGENTS.md) | 在对应构建目录确认新目标实际注册并运行 |
| 设计决策、说明文档 | [文档维护](docs/AGENTS.md) | 设计依据为[共识计划](docs/plans/共识计划.md)和[需求访谈](docs/specs/需求访谈.md)及后续专题修订。示例须与当前头文件、实现和测试一致 |
| 审查、处理审查问题、归档 | **先读[审查规范](docs/review/AGENTS.md)**，工具见[审查文档操作](docs/review/README.md) | 每位审查者只查分配的模块，范围排除 test/ 和 demos/。跨模块问题记到[全局审查](docs/review/global-review.md)。**作者建议为空时，修复 agent 不得实施修复** |

目录规范集中维护在 [docs/agents/](docs/agents/AGENTS.md)。保留根目录和参考源码下已有的 AGENTS.md，隐藏工作目录只作缓存。除非作者明确要求，不在隐藏目录新增协作规范。

## 实现约定

- 公开符号用 `ns_*`，常量、声明、初始化器和类型宏用 `NS_*`，像函数一样调用的 init、connect、emit 宏用小写。复用[公共工具宏](include/nanosig/nanosig_types.h)，新增通用宏在同一处写明用途。公开 API 暂不加 `__safety` 注解。
- 头文件依次引入系统与稳定头、第三方库、通用项目头、业务头，各组空行分隔。C 示例用指定初始化器，多资源按取得顺序检查返回值，用 `goto` 标签逆序释放每一项已取得的资源。
- 同一操作的包装宏共用底层实现，通过参数表达差异。借鉴 eventhub_os 时按[风格取舍](docs/EVENTHUB_OS_STYLE.md)处理，保留 `ns_*` 命名。阶段编号只写入设计文档，源码、注释、字符串、标识符和构建脚本均用功能名称。
- 调用方持有 signal、connection、timer 和 watcher 的存储。loop 用 `ns_loop_create` / `ns_loop_destroy` 管理。保留 emit 和派发路径的零分配约束，初始化阶段的分配单独核对。

## 验证改动

1. 修复行为前先用针对性测试复现。用 `cmake --list-presets` 选择当前平台预置，按[本地复现](docs/CI.md#本地复现)配置、构建和运行 CTest。保持警告即错误，核对目标用例确实运行。
2. 改公开 API 或示例时构建 `api-compile-checks`，再运行相关示例。改运行时或构建时按影响范围补跑对应后端与 sanitizer 预置的测试及 `sanitize-all` 审计。未启用 sanitizer 的空目标不能作为审计证据。
3. 分别报告实际命令、通过和失败的用例、跳过项及原因。宿主模拟和硬件验证分开记录。

<!-- MANUAL: Any manually added notes below this line are preserved on regeneration -->

## AI Agent 行为规则

- 作者以“以后……”明确提出的长期规则，立即记入本节并在后续工作中遵守。
- 日常构建与 CTest 中，`nanosig_test_mpsc_record_ring_stress` 限时 20 秒。[CTest 登记](test/CMakeLists.txt)已设置 `NS_MPSC_RECORD_RING_STRESS_DURATION_SEC=20`。单独做完整稳定性验证时才直接运行未覆盖时长的二进制。
- 源码定位使用仓库根相对路径，每行一条 `file:line`，无前导 `./`，路径外不加反引号。讨论审查问题时同时给出审查文档行号。按模块分组，组内按 🟠、🟡、🟢 排序，从 1 连续编号。示意格式如下。

```text
### 模块名

**1. ISSUE-ID** 🟠 高 | type

一句话说明问题和后果
- 定位: src/file.c:42
- Review: docs/review/example-code-review.md:18
```

### 提交与交付

1. 默认在特性分支工作，完成后保留工作区改动。**只有作者明确要求提交才执行 `git commit`**。修改、继续工作或认可方案均不构成提交授权。该规则覆盖旧的自动提交约定，也适用于工具和子 agent。
2. 提交、推送、开 PR 和合并分别授权。禁止直接推送到 `master`。开 PR 前先向作者报告文件范围、验证结果、拟用标题和要点，获明确授权后再创建。每次授权仅覆盖一个 PR，除非作者明确给出长期豁免。
3. 合并前用 `gh pr checks <PR号> --required` 核对分支保护要求的全部检查，另按[夜间 CI](docs/CI.md#夜间-cinightlyyml)手动触发该分支的验证。确认两者对应同一最新提交。全部通过且作者明确授权合并后，用 `gh pr merge --rebase` 保持线性历史，确认合并后删除特性分支。
