/**
 * @file registry.c
 * @brief 从 ELF 链接器边界获取模块表。
 */

#include <stdint.h>

#include <nanosig/internal/ns_module_registry.h>
#include <nanosig/nanosig_status.h>

extern const unsigned char __start_ns_init_fini_array[];
extern const unsigned char __end_ns_init_fini_array[];

int ns_module_registry_open(ns_module_registry_t *registry)
{
    const uintptr_t start = (uintptr_t)__start_ns_init_fini_array;
    const uintptr_t end = (uintptr_t)__end_ns_init_fini_array;

    *registry = (ns_module_registry_t){0};
    if (end < start || start % _Alignof(ns_module_record_t) != 0 ||
        (end - start) % sizeof(ns_module_record_t) != 0) {
        return NS_E_CORRUPT;
    }
    registry->records = (const ns_module_record_t *)start;
    registry->count = (end - start) / sizeof(ns_module_record_t);
    return NS_OK;
}

void ns_module_registry_close(ns_module_registry_t *registry)
{
    *registry = (ns_module_registry_t){0};
}
