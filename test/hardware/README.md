# MCXN947 FreeRTOS MPSC 实机回归

[2026 年 11 月 19 日的实测记录](../../docs/review/evidence/mpsc-preempt-hardware-2026-11-19.json)比较了同一块 MCXN947 上的两版 MPSC 实现。**修复版完成 128 轮强制抢占和 2571 项检查，旧版在第一轮进入活锁。** 测试环境为 Cortex-M33 Core 0、单核 FreeRTOS V11.1.0、Arm GNU Toolchain 15.3.Rel2 和 J-Link MCU-Link。

## 复现前核对工程

[测试源码](mcxn947_mpsc_preempt.c)依赖当时 FLY 的 `project/mcxn947/freertos-demo`。以下路径对应那份工程。新版模板的应用入口、任务名称和钩子可能不同，先核对以下条件，再在独立测试工程中接入。

1. 保留原 `main.c` 和板级初始化。原工程由 `app/task_main.c` 提供 `main_task`，可用测试文件替换该文件。使用其他入口时，确保调度器启动后运行 `main_task`，其任务优先级低于测试创建的高优先级任务（3），且 `configMAX_PRIORITIES > 3`。
2. 确认能包含 `task_main.h`、芯片寄存器、FreeRTOS、SEGGER RTT 和 nanosig 平台头。测试文件自带断言、栈溢出和分配失败钩子，链接时各保留一份定义。将 nanosig 源码根目录加入应用包含路径，让测试文件能包含 [MPSC 实现](../../src/ds/ns_mpsc_record_ring.c)。
3. 分别构建待测和对照固件。测试文件重命名了它包含的环形队列函数，仅在测试副本中拦截预留 CAS。对照固件只把这份实现换成历史基线 `b3e4d87ff777574baf00dc1199e831daa2f7c5a2` 的同名源文件。保留两份 ELF 和对应源码版本。
4. 烧录前备份现有固件并准备好正常应用的恢复镜像。每次运行都采集 RTT 通道 0 的日志，用对应 ELF 和 J-Link 读取 `g_hw_mpsc`。

## 判断抢占时序

每轮暂时关闭周期性 SysTick 请求。高优先级任务先执行 `vTaskDelay(1)`。低优先级任务通过 CAS 占用写位置后，测试代码挂起一次真实 SysTick。修复版在清除 busy、离开[预留保护区](../../platform/README.md#mpsc-预留与抢占)后才响应这次中断，随后由 PendSV 切换到高优先级任务。旧版的高优先级任务会等待 busy 清除，持有 busy 的低优先级任务却无法继续执行。

| 观测 | RTT 与状态 |
|---|---|
| 修复版完成 | `MPSC PASS rounds=128 checks=2571 high=128 irq=128`。`stage=5`、`failures=0`、`high_saw_busy=0`。每轮按低、高优先级生产者的预留顺序读出两条记录。 |
| 历史基线复现活锁 | `MPSC HIGH entered while busy`。`stage` 停在 3，`high_saw_busy=1`、`high_runs=0`。仅看 `failures=0` 会误判。 |
| 检查失败 | `MPSC FAIL` 或 `ASSERT` 时查 `failure_line`。栈溢出和分配失败有各自的 RTT 报错。 |

测试还检查临界区嵌套和队列已满时的 BASEPRI 恢复。结束后恢复正常应用，核对启动日志和持续运行的计数器。历史记录中恢复的是带修复的普通 demo，JSON 中的镜像路径指向当时的本地构建目录。

**核对源码版本时**，JSON 中 `fixed-test-source.c` 的 SHA-256 对应当时编译的副本。仓库中的测试文件在 `vAssertCalled` 内多了一行限制 RTT 写入长度的代码，两份源码的摘要不同。

该记录只覆盖上述单核任务抢占、嵌套和满队列路径。SMP、最坏中断延迟、长期稳定性和实体按键交互需另行验证。
