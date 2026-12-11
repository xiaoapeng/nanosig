/**
 * @file ns_default_loop.c
 * @brief 应用可选的默认事件循环登记。
 */

#include <nanosig/nanosig_atomic.h>
#include <nanosig/nanosig_loop.h>

static _Atomic(ns_loop_t *) default_loop;

void ns_loop_set_default(ns_loop_t *loop)
{
    ns_atomic_store_explicit(&default_loop, loop, ns_memory_order_release);
}

ns_loop_t *ns_loop_get_default(void)
{
    return ns_atomic_load_explicit(&default_loop, ns_memory_order_acquire);
}
