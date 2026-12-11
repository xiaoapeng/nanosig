/**
 * @file test_module_empty.c
 * @brief 验证没有注册记录的模块组可以启动和退出。
 *
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#include <nanosig/nanosig_module.h>
#include <nanosig/nanosig_status.h>

#include "test_macros.h"

int main(void)
{
    ns_module_deinit();
    EXPECT_OK(ns_module_init() == NS_OK);
    ns_module_deinit();
    EXPECT_OK(ns_module_init() == NS_OK);
    ns_module_deinit();
    return 0;
}
