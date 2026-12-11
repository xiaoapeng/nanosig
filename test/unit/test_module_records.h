/**
 * @file test_module_records.h
 * @brief 模块注册回归的共享记录函数。
 *
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#ifndef NANOSIG_TEST_MODULE_RECORDS_H
#define NANOSIG_TEST_MODULE_RECORDS_H

#include <nanosig/nanosig_module.h>

#ifdef __cplusplus
extern "C" {
#endif
int test_module_start(int id);
void test_module_stop(int id);
#ifdef __cplusplus
}
#endif

#define TEST_MODULE_RECORD(id, export_module) \
    static int test_module_init_##id(void) { return test_module_start(id); } \
    static void test_module_deinit_##id(void) { test_module_stop(id); } \
    export_module(test_module_init_##id, test_module_deinit_##id)

#endif /* NANOSIG_TEST_MODULE_RECORDS_H */
