/**
 * @file nanosig_platform_module.h
 * @brief PE 模块导出段。
 */

#ifndef NANOSIG_PLATFORM_MODULE_H
#define NANOSIG_PLATFORM_MODULE_H

/* PE 映像中的段名空间为八字节，完整级别可直接保存在段头。 */
#define NS_PE_MODULE_SECTION_PREFIX ".ns"
#define NS_PLATFORM_MODULE_EXPORT(initializer, finalizer, priority) \
    NS_INTERNAL_MODULE_RECORD(initializer, finalizer, NS_PE_MODULE_SECTION_PREFIX priority)

#endif /* NANOSIG_PLATFORM_MODULE_H */
