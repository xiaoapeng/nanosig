/**
 * @file ns_module_registry.h
 * @brief nanosig 模块段与平台发现接口。
 *
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#ifndef NANOSIG_NS_MODULE_REGISTRY_H
#define NANOSIG_NS_MODULE_REGISTRY_H

#include <stddef.h>

#include <nanosig/nanosig_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 模块初始化回调，成功时返回 NS_OK。 */
typedef int (*ns_module_init_fn)(void);
/** 模块退出回调，负责释放已成功初始化的资源。 */
typedef void (*ns_module_deinit_fn)(void);

typedef struct ns_module_record {
    ns_module_init_fn init;
    ns_module_deinit_fn deinit;
} ns_module_record_t;

typedef struct ns_module_registry {
    const ns_module_record_t *records;
    size_t count;
} ns_module_registry_t;

/* 按优先级打开模块表。失败时保留空表，成功时由 close 释放平台资源并清空表。 */
extern int ns_module_registry_open(ns_module_registry_t *registry);
extern void ns_module_registry_close(ns_module_registry_t *registry);

#ifdef __cplusplus
}
#endif

/* 模块段是连续的记录表，避免 Clang ASan 为每条记录插入红区。 */
#if defined(__clang__) && NS_HAS_ATTRIBUTE(no_sanitize)
#define NS_INTERNAL_MODULE_NO_ASAN __attribute__((no_sanitize("address")))
#else
#define NS_INTERNAL_MODULE_NO_ASAN
#endif

#define NS_INTERNAL_MODULE_RECORD_NAME(line) NS_INTERNAL_MODULE_RECORD_NAME_INNER(line)
#define NS_INTERNAL_MODULE_RECORD_NAME_INNER(line) ns_module_record_##line

/* 对齐到记录本身，保证链接后相邻模块记录可以按数组遍历。 */
#define NS_INTERNAL_MODULE_RECORD(initializer, finalizer, section_name) \
    static NS_USED NS_SECTION(section_name) NS_ALIGNED(__alignof__(ns_module_record_t)) \
        NS_INTERNAL_MODULE_NO_ASAN const ns_module_record_t NS_INTERNAL_MODULE_RECORD_NAME(__LINE__) = { \
            (initializer), (finalizer) \
        }

#endif /* NANOSIG_NS_MODULE_REGISTRY_H */
