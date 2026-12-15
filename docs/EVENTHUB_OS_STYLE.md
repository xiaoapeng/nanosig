# 借鉴 eventhub_os 的编码约定

移植 eventhub_os 的思路时，先核对 nanosig 的[公开接口](API_DESIGN.md)和[仓库约定](../AGENTS.md#实现约定)。两个项目各自维护 API。原始风格记录取自本地参考副本 tmp/eventhub_os/，构建和测试无需该副本。

## 哪些做法可以沿用

| 参考做法 | nanosig 的选择 | 核对示例 |
|---|---|---|
| 名称前缀区分公共接口、平台与内部实现 | 公共函数 `ns_*`、类型 `ns_*_t`、常量 `NS_*`、平台原语 `ns_platform_*`。实现细节优先用文件内 `static` 函数 | [平台契约](../include/nanosig/nanosig_port.h) |
| 宏区分操作与声明 | init、connect、emit 等函数包装用小写。声明、类型检查、载荷元数据和初始化器用大写。多语句宏用 `do { ... } while (0)` | [信号宏](../include/nanosig/nanosig_signal.h) |
| 节点嵌入业务对象 | 通用容器支持侵入式节点。需要固定成员偏移时用静态断言验证。应用持有连接存储，loop 通过不透明句柄管理 | [数据结构](DATA_STRUCTURES.md)、[定时器首成员](../include/nanosig/nanosig_timer.h) |
| 定时器内嵌事件 | 定时器的首成员为无载荷信号，间隔单位为微秒，重复与重排策略用标志位组合 | [定时器](TIMER_DESIGN.md) |
| 链接段注册模块 | 导出宏登记回调，应用显式启动和退出。模块需要 loop 时借用已登记的实例，再把非空指针传给连接接口 | [模块自动注册](../README.md#应用模块自动注册) |
| 平台分配器隔离系统差异 | 核心经 `ns_platform_alloc` 和 `ns_platform_free` 管理动态分配。裸机核心使用静态存储。信号发送和派发复用预分配队列 | [运行时架构](ARCHITECTURE.md) |

原始参考覆盖了信号、定时器、原子操作、链表、哈希表、环形缓冲区、平台实现与测试。引入新实现时按当前契约选取需要的部分，保持公开头中的 nanosig 命名。原子操作的适配集中在 [nanosig_atomic.h](../include/nanosig/nanosig_atomic.h)。

## 接口和错误处理

- 同一个操作的宏包装共用一种底层实现。例如 `ns_signal_connect_typed` 在 C11 中先检查槽函数签名，再调用 `ns_signal_connect`。默认 loop 的登记不改变目标参数的非空要求。
- 返回状态的接口用 `int` 表达结果，成功为 `NS_OK`，失败为负的 [`NS_E_*`](../include/nanosig/nanosig_status.h)。返回指针的构造函数沿用各自的失败约定，公开接口不引入错误指针编码。
- 保留对称的获取和释放路径。取得多个资源时用具名 `goto` 标签逆序清理，只跳到已成功取得的资源。完整例子见[同线程示例](../demos/demo_same_thread.c)。
- 系统相关类型由[构建选中的平台头](../platform/README.md#平台类型注入)注入。新增等待或同步能力时，同时明确裸机构建能否提供，并为对应平台登记[契约测试](agents/test/AGENTS.md)。

## 文件与注释

新建 C 源文件和头文件时，使用 Doxygen 文件头说明文件名与职责。头文件沿用 `NANOSIG_*_H` 包含保护，按[头文件规范](agents/include/AGENTS.md)处理依赖与 C++ 链接。缩进用四个空格，指针和大括号位置与所在文件一致。

公开声明与宏用中文 Doxygen 注释。用 `@param`、`@return` 写明单位、取值和失败结果，用 `@pre`、`@warning` 标明存储归属、并发前提和失败后状态。实现注释放在对应分支附近，说明为什么需要这一步。例如[记录环](MPSC_MEMORY_ORDER.md)必须先发布无效记录头，才能推进预留边界。

## 中文编码检查

源码、构建文件和 Markdown 使用 UTF-8，新文件不带 BOM。批量改写时显式指定严格 UTF-8 编解码，尤其注意不同 PowerShell 版本的默认编码。脚本枚举中文路径可用 `git -c core.quotePath=false ls-files` 并跳过工作区已删除的文件。

```sh
python3 cmake/scripts/audit_encoding.py --source-dir .
```

确认脚本报告 `OK`，并核对改动中的中文仍然可读。字节能解码的文件也可能包含二次转码产生的乱码。只修编码时保留代码行为和已有技术含义。
