/**
 * @file nanosig_platform_module.h
 * @brief Mach-O 模块导出段。
 */

#ifndef NANOSIG_PLATFORM_MODULE_H
#define NANOSIG_PLATFORM_MODULE_H

#define NS_MACHO_MODULE_SEGMENT "__NS_IFA_DATA"
#define NS_PLATFORM_MODULE_EXPORT(initializer, finalizer, priority) \
    NS_INTERNAL_MODULE_RECORD(initializer, finalizer, NS_MACHO_MODULE_SEGMENT "," priority)

#endif /* NANOSIG_PLATFORM_MODULE_H */
