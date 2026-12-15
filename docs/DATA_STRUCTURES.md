# 数据结构与存储所有权

应用可以直接包含 [`<nanosig/nanosig_ds.h>`](../include/nanosig/nanosig_ds.h) 使用通用容器。只需通过信号传递数据时，直接[连接槽函数](API_DESIGN.md#选择连接接口)，由 loop 管理内部队列。

## 选择容器

| 需求 | 容器 | 存储由谁提供 |
|---|---|---|
| 按节点直接删除，或双向遍历 | [双向链表](../include/nanosig/nanosig_list.h) | 调用方在对象中嵌入 `ns_list_node_t` |
| 用较少的指针实现队列或栈 | [单向链表](../include/nanosig/nanosig_slist.h) | 调用方提供表头和 `ns_slist_node_t` |
| 按自定义顺序查找，频繁取最小项 | [红黑树](../include/nanosig/nanosig_rbtree.h) | 调用方提供树根、比较函数和 `ns_rbtree_node_t` |
| 按字符串或二进制键查找 | [哈希表](../include/nanosig/nanosig_hashtbl.h) | 库动态分配表和键值节点，裸机构建不编入该实现 |
| 单写单读，按字节处理连续数据流 | [字节环形缓冲区](../include/nanosig/nanosig_ringbuf.h) | 调用方提供 `ns_ringbuf_t` 和字节数组 |
| 多个生产者向一个消费者投递完整消息 | [MPSC 变长记录环](../include/nanosig/nanosig_mpsc_record_ring.h) | 调用方提供 `ns_mpsc_record_ring_t` 和对齐的存储区 |

链表、树和哈希表的并发访问由调用方同步。结构体字段公开是为了支持嵌入或静态存储。用公开接口更新链表、树和环形缓冲区，让实现维护链接关系、最小节点缓存和读写位置。

## 在业务对象中嵌入节点

把节点作为结构体成员，容器直接链接这个成员。节点挂入期间，外层对象必须保持存活且地址稳定。同一对象需要同时出现在两个容器时，为每个容器分配独立成员。[容器调用示例](../test/unit/test_data_structures_contract_compile.c)展示了同一结构体嵌入三种节点的写法。

- 双向链表用 `ns_list_init` 初始化表头和节点。`ns_list_entry` 可从节点取回外层对象。移除后还要复用节点时，用 `ns_list_remove_init` 恢复初始状态。
- 单向链表用 `ns_slist_node_init` 初始化节点。先进先出用 `ns_slist_enqueue` 与 `ns_slist_dequeue`，后进先出用 `ns_slist_push` 与 `ns_slist_pop`。
- 红黑树用 `ns_rbtree_root_init` 设置比较函数，用 `ns_rbtree_node_init` 初始化节点。先摘除节点，再修改排序键并重新插入。`ns_rbtree_add` 返回节点自身表示它成为新的最小项，返回 `NULL` 也已插入成功。[定时器管理器](../src/ns_timer.c)据此判断是否要更新等待时间。

## 管理哈希表节点

1. 用 `ns_hashtbl_create` 创建表。按键类型选择 `ns_hashtbl_node_new_with_string_refresh` 或 `ns_hashtbl_node_new_refresh` 创建节点。两类创建操作都用 `NULL` 表示失败。
2. 通过 `ns_hashtbl_node_value` 填充值，调用 `ns_hashtbl_insert` 并检查结果。不同节点可以使用相同的键。需要键唯一时，由应用在同一临界区内查找再插入。
3. `ns_hashtbl_remove` 只摘除节点。要回收节点，调用 `ns_hashtbl_node_delete`，它也能直接删除仍在表内的节点。`ns_hashtbl_destroy` 会释放表和仍在其中的节点。创建后未插入或已摘除的节点，须在销毁表前单独删除或重新插入。

遍历宏名中的 `_safe` 只允许删除当前节点。把查找、刷新键和插入安排在遍历之外。即使只做查找，[哈希表实现](../src/ds/ns_hashtbl.c)也可能分步重建桶，导致遍历漏项或重复访问。

## 处理字节流

`ns_ringbuf_init` 接受 1 到 `UINT32_MAX / 3` 字节的缓冲区。读写可能只完成一部分，按实际返回的字节数推进应用自己的偏移量。

- 先查看数据再决定消费多少时，用 `ns_ringbuf_peek`。数据连续时返回内部指针，输出长度可能大于请求长度。跨越环尾时，函数把请求的字节复制到调用方的缓冲区。数据不足时返回 `NULL`。确认消费后再用 `ns_ringbuf_read_skip` 推进读位置。
- 读者可用 `ns_ringbuf_clear` 丢弃未读数据。`ns_ringbuf_reset` 同时重置读写位置，调用前让双方停止访问。

## 传递变长记录

记录环按整条消息读写。生产者用 `ns_mpsc_record_ring_try_push` 复制单块数据，或用 `ns_mpsc_record_ring_try_pushv` 把多个片段拼成一条记录。消费者借用环里的连续数据，读完后用原指针归还，才能继续取下一条。

下面的 C11 程序链接到 `nanosig::nanosig`，退出码为 0 表示两个片段拼成了一条四字节记录，并已归还。

```c
#include <string.h>

#include <nanosig/nanosig_ds.h>

int main(void)
{
    _Alignas(NS_MPSC_RECORD_RING_ALIGNMENT) unsigned char storage[NS_CAPACITY_128];
    ns_mpsc_record_ring_t ring;
    const ns_mpsc_record_part_t parts[] = {
        { .data = "ab", .size = 2u },
        { .data = "cd", .size = 2u }
    };
    void *record = NULL;
    size_t size = 0u;

    if (ns_mpsc_record_ring_init(&ring, storage, NS_CAPACITY_128) != NS_OK) return 1;
    if (ns_mpsc_record_ring_try_pushv(&ring, parts, NS_ARRAY_SIZE(parts)) != NS_OK) return 1;
    if (ns_mpsc_record_ring_try_acquire(&ring, &record, &size) != NS_OK) return 1;

    int matched = size == 4u && memcmp(record, "abcd", 4u) == 0;
    if (ns_mpsc_record_ring_release(&ring, record) != NS_OK) return 1;
    return matched ? 0 : 1;
}
```

### 容量限制

存储区按 `NS_MPSC_RECORD_RING_ALIGNMENT` 对齐，容量以字节计，须为 2 的幂且至少为 `3 * sizeof(size_t)`。32 位目标最大为 65536 字节。用 `ns_mpsc_record_ring_max_record_size` 查询单条上限。并发时空闲容量只是快照，以实际推送结果为准。超出单条上限返回 `NS_E_INVAL`，暂时放不下则返回 `NS_E_QUEUE_FULL`。

### 并发与归还

生产者串行预留空间，可并行复制数据。让每个生产者完整执行推送，中途终止可能使消费者永久等在未提交的记录上。只有一个消费者可以取记录。`NS_E_EMPTY` 表示当前无可读记录，也可能是队首刚预留、尚未提交。零长度记录会成功借出，仍需归还。归还后，生产者即可覆盖原内容。

修改并发协议时，先读[预留、提交与回收的内存序](MPSC_MEMORY_ORDER.md)。直接集成源码时，按[构建配置](BUILD_CONFIG.md)统一库与应用的缓存行宏，否则双方看到的结构体布局可能不同。

## 运行时对象的所有权

| 对象 | 存储和释放 |
|---|---|
| `ns_loop_t` | 不透明句柄。线程后端在创建时为 loop 与队列分配内存，裸机借出静态单例。应用负责[停止并销毁](THREAD_LOOP_BINDING.md#退出顺序)。 |
| `ns_signal_t`、`ns_connection_t` | 应用提供两者的存储。信号内嵌连接表头，连接内嵌链表节点。连接和发送路径使用已有存储。断开后仍须遵守[在途回调的生命周期](API_DESIGN.md#断开连接)。 |
| `ns_timer_t` | 应用提供存储，定时器内嵌无载荷信号和红黑树节点。由 [timer 接口](../include/nanosig/nanosig_timer.h)管理这两个成员。 |
| `ns_watcher_t` | 应用提供零初始化的存储。按 [watcher 接口](../include/nanosig/nanosig_broker.h)注销并反初始化后再回收。 |

底层开发可查阅[公共类型与编译器辅助宏](../include/nanosig/nanosig_types.h)、[原子操作](../include/nanosig/nanosig_atomic.h)和[数据结构实现](../src/ds/)。
