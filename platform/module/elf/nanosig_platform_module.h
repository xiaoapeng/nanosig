/**
 * @file nanosig_platform_module.h
 * @brief ELF 模块导出段。
 */

#ifndef NANOSIG_PLATFORM_MODULE_H
#define NANOSIG_PLATFORM_MODULE_H

#define NS_PLATFORM_MODULE_EXPORT(initializer, finalizer, priority) \
    NS_INTERNAL_MODULE_RECORD(initializer, finalizer, ".ns_init_fini_array." priority)

#endif /* NANOSIG_PLATFORM_MODULE_H */
