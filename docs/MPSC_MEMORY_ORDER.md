# MPSC 记录环的内存序

[变长记录环](DATA_STRUCTURES.md#传递变长记录)支持多个生产者和一个消费者。分析错序、覆盖或停顿时，先分清三个值。**写位置表示预留到了哪里，记录头表示数据能否读取，读位置表示哪些空间可以复用。**

| 状态 | 谁写入 | 读者可据此判断 |
|---|---|---|
| `write_pos` | 生产者 | 最低位 `busy` 表示有生产者独占预留步骤，屏蔽该位后得到已发布的预留边界 |
| 记录头 `meta` | 生产者初始化并提交，消费者读完后清零 | `valid` 表示记录可读，`fake` 标记绕回环首时用于跳过尾部的占位记录 |
| `read_pos` | 唯一的消费者 | 此位置之前的空间已归还，生产者可以重新使用 |

[实现](../src/ds/ns_mpsc_record_ring.c)用一个原子 `size_t` 存储记录总长、对齐填充字节数和两个标志。32 位与 64 位目标的位布局不同，以 `NS_MPSC_META_*` 定义为准。公开结构的缓存行间距由[构建配置](BUILD_CONFIG.md#mpsc-缓存行间距)决定，库与调用方必须一致。

## 生产者如何发布一条记录

### 1. 独占预留

`ns_mpsc_record_ring_try_pushv` 先检查各片段及总长。随后进入[平台抢占保护](#为什么预留期间要保护抢占)，用 relaxed load 探测 `write_pos`。若位置已被占用或 CAS 失败，重新读取。成功的 CAS 用 `acq_rel` 设置 `busy`，与上一位生产者清除该位的 release store 衔接。

取得独占权后才以 acquire 读取 `read_pos`，计算剩余空间、对齐和绕回开销。即使旧的 CAS 期望值在整周回绕后再次出现，本次也会按新的读位置重算容量。位置差用无符号减法计算，不能直接按计数器数值大小判断先后。

- 空间不足时，用 release store 写回原位置并清除 `busy`，恢复抢占状态，返回 `NS_E_QUEUE_FULL`。记录和预留边界都保持原样。
- 空间足够但环尾放不下连续记录时，在尾部写入有效的占位记录，真实记录从环首开始。两段空间都计入本次预留。

### 2. 发布预留边界

生产者先用 release store 将真实记录的 `meta` 置零，防止消费者把旧内容误认为本次提交。再用**一次 release store** 写入新的 `write_pos` 并清除 `busy`，随后恢复抢占状态。下一位生产者已经可以预留下一段空间。

### 3. 提交载荷

生产者在保护区外复制各片段，最后用 release store 写入带 `valid` 的记录头。消费者以 acquire 读到该次提交的 `meta` 后才能读取载荷。平台唤醒让 loop 重新检查队列，数据可见性由记录头的 release/acquire 配对保证。

例如 A 先预留，B 后预留却先提交。此时 `write_pos` 已越过两条记录，但队首 A 仍然无效。消费者返回 `NS_E_EMPTY`。等 A 提交后，消费者依次读到 A 和 B。这个顺序也说明生产者中途终止可能让队列永久停在队首。

## 消费者如何归还空间

1. `try_acquire` 以 relaxed 读自己的 `read_pos`，以 acquire 读 `write_pos` 并屏蔽 `busy`。即使生产者正在预留，消费者仍可处理此前发布的记录。读到占用位时，CAS 的读改写操作延续前一次发布的 release sequence。
2. 两个位置相等或队首 `meta` 尚未提交时返回 `NS_E_EMPTY`。遇到占位记录，清零记录头并推进读位置，再检查下一条。真实记录通过长度检查后返回环内指针。
3. 消费者处理完记录，将原指针传给 `ns_mpsc_record_ring_release`。它以 relaxed store 清零 `meta`，再以 release store 推进 `read_pos`。生产者以 acquire 观察到读位置前进后，才可覆盖这片空间。

`free_capacity` 也会屏蔽占用位，结果只代表一次并发快照。它不能替生产者预订空间，也不能保证下一次推送成功。

## 为什么预留期间要保护抢占

单核 RTOS 上，低优先级生产者持有 `busy` 时若被高优先级生产者抢占，后者会一直等待，前者没有机会清除占用位。生产者因此在第一次尝试 CAS 前调用 `ns_platform_preempt_enter`，在成功发布位置或队满撤销后调用 `ns_platform_preempt_leave`。两条路径都恢复调用方原来的嵌套状态。

[各后端的抢占钩子](../platform/README.md#mpsc-预留与抢占)由平台头提供。这个机制只保护预留阶段，多个生产者仍能并行复制各自的载荷。整个算法不保证无锁进度，也不提供 ISR 发送接口。

## 验证并发协议

用[宿主预置](CI.md#本地复现)构建后，在仓库根目录运行以下命令。

```sh
ctest --test-dir build -R "^nanosig_test_mpsc_record_ring" --output-on-failure --no-tests=error
```

确认[基本操作](../test/unit/test_mpsc_record_ring.c)、[整周回绕](../test/unit/test_mpsc_record_ring_aba.c)、[抢占交错](../test/unit/test_mpsc_record_ring_preempt.c)和[多生产者压力测试](../test/unit/test_mpsc_record_ring_stress.c)都执行并通过。抢占用例在测试副本中拦截 CAS 和复制，检查清除占用位、恢复抢占、复制载荷的先后顺序。目标板上的真实调度交错见 [MCXN947 实机回归](../test/hardware/README.md)。
