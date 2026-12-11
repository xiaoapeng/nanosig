/**
 * @file nanosig_module.h
 * @brief nanosig 静态模块注册与生命周期 API。
 *
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#ifndef NANOSIG_MODULE_H
#define NANOSIG_MODULE_H

#include <nanosig/nanosig_status.h>
#include <nanosig/internal/ns_module_registry.h>
#include <nanosig_platform_module.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 按驱动、中间层、业务的顺序初始化已注册模块。
 *
 * 每层由第 0 级至第 9 级执行。同级模块的顺序由链接布局决定。
 * init 失败时应自行清理本次调用中申请的资源。框架随后逆序退出
 * 已成功初始化的模块。回调如需事件循环，可以调用 ns_loop_get_default()。
 *
 * @pre 调用方须串行化对模块生命周期 API 的调用。
 * @return NS_OK 表示成功，NS_E_EXISTS 表示已启动，NS_E_BUSY 表示
 *         正在执行回调。发现或初始化失败时返回原始错误。
 */
extern int ns_module_init(void);

/**
 * @brief 按实际启动顺序逆序退出模块。
 *
 * 每个退出回调负责完成自己的清理。模块尚未启动、已退出或正在执行
 * 生命周期回调时，此调用直接返回。
 * @pre 调用方须串行化对模块生命周期 API 的调用。
 */
extern void ns_module_deinit(void);

#ifdef __cplusplus
}
#endif

/*
 * 在文件作用域独占一行登记模块。init 的签名为 int(void)，deinit 的签名
 * 为 void(void)。init 必须提供，deinit 可为 NULL。
 * 回调依赖的模块需要放在更早级别。
 */

/** 将驱动模块登记到第 0 级。 */
#define ns_driver_module_level0_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.0")
/** 将驱动模块登记到第 1 级。 */
#define ns_driver_module_level1_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.1")
/** 将驱动模块登记到第 2 级。 */
#define ns_driver_module_level2_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.2")
/** 将驱动模块登记到第 3 级。 */
#define ns_driver_module_level3_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.3")
/** 将驱动模块登记到第 4 级。 */
#define ns_driver_module_level4_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.4")
/** 将驱动模块登记到第 5 级。 */
#define ns_driver_module_level5_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.5")
/** 将驱动模块登记到第 6 级。 */
#define ns_driver_module_level6_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.6")
/** 将驱动模块登记到第 7 级。 */
#define ns_driver_module_level7_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.7")
/** 将驱动模块登记到第 8 级。 */
#define ns_driver_module_level8_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.8")
/** 将驱动模块登记到第 9 级。 */
#define ns_driver_module_level9_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "2.0.9")
/** 将驱动模块登记到默认的第 5 级。 */
#define ns_driver_module_export(init, deinit) ns_driver_module_level5_export(init, deinit)

/** 将中间层模块登记到第 0 级。 */
#define ns_mid_module_level0_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.0")
/** 将中间层模块登记到第 1 级。 */
#define ns_mid_module_level1_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.1")
/** 将中间层模块登记到第 2 级。 */
#define ns_mid_module_level2_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.2")
/** 将中间层模块登记到第 3 级。 */
#define ns_mid_module_level3_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.3")
/** 将中间层模块登记到第 4 级。 */
#define ns_mid_module_level4_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.4")
/** 将中间层模块登记到第 5 级。 */
#define ns_mid_module_level5_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.5")
/** 将中间层模块登记到第 6 级。 */
#define ns_mid_module_level6_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.6")
/** 将中间层模块登记到第 7 级。 */
#define ns_mid_module_level7_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.7")
/** 将中间层模块登记到第 8 级。 */
#define ns_mid_module_level8_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.8")
/** 将中间层模块登记到第 9 级。 */
#define ns_mid_module_level9_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "4.0.9")
/** 将中间层模块登记到默认的第 5 级。 */
#define ns_mid_module_export(init, deinit) ns_mid_module_level5_export(init, deinit)

/** 将业务模块登记到第 0 级。 */
#define ns_biz_module_level0_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.0")
/** 将业务模块登记到第 1 级。 */
#define ns_biz_module_level1_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.1")
/** 将业务模块登记到第 2 级。 */
#define ns_biz_module_level2_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.2")
/** 将业务模块登记到第 3 级。 */
#define ns_biz_module_level3_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.3")
/** 将业务模块登记到第 4 级。 */
#define ns_biz_module_level4_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.4")
/** 将业务模块登记到第 5 级。 */
#define ns_biz_module_level5_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.5")
/** 将业务模块登记到第 6 级。 */
#define ns_biz_module_level6_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.6")
/** 将业务模块登记到第 7 级。 */
#define ns_biz_module_level7_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.7")
/** 将业务模块登记到第 8 级。 */
#define ns_biz_module_level8_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.8")
/** 将业务模块登记到第 9 级。 */
#define ns_biz_module_level9_export(init, deinit) NS_PLATFORM_MODULE_EXPORT(init, deinit, "7.0.9")
/** 将业务模块登记到默认的第 5 级。 */
#define ns_biz_module_export(init, deinit) ns_biz_module_level5_export(init, deinit)

/** 将业务模块登记到第 0 级的简写。 */
#define ns_module_level0_export(init, deinit) ns_biz_module_level0_export(init, deinit)
/** 将业务模块登记到第 1 级的简写。 */
#define ns_module_level1_export(init, deinit) ns_biz_module_level1_export(init, deinit)
/** 将业务模块登记到第 2 级的简写。 */
#define ns_module_level2_export(init, deinit) ns_biz_module_level2_export(init, deinit)
/** 将业务模块登记到第 3 级的简写。 */
#define ns_module_level3_export(init, deinit) ns_biz_module_level3_export(init, deinit)
/** 将业务模块登记到第 4 级的简写。 */
#define ns_module_level4_export(init, deinit) ns_biz_module_level4_export(init, deinit)
/** 将业务模块登记到第 5 级的简写。 */
#define ns_module_level5_export(init, deinit) ns_biz_module_level5_export(init, deinit)
/** 将业务模块登记到第 6 级的简写。 */
#define ns_module_level6_export(init, deinit) ns_biz_module_level6_export(init, deinit)
/** 将业务模块登记到第 7 级的简写。 */
#define ns_module_level7_export(init, deinit) ns_biz_module_level7_export(init, deinit)
/** 将业务模块登记到第 8 级的简写。 */
#define ns_module_level8_export(init, deinit) ns_biz_module_level8_export(init, deinit)
/** 将业务模块登记到第 9 级的简写。 */
#define ns_module_level9_export(init, deinit) ns_biz_module_level9_export(init, deinit)

#endif /* NANOSIG_MODULE_H */
