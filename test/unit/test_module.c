/**
 * @file test_module.c
 * @brief 验证模块导出顺序、回退和默认 loop 生命周期。
 *
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#include <stdbool.h>
#include <stddef.h>

#include <nanosig/nanosig.h>

#include "test_macros.h"
#include "test_module_records.h"

enum {
    DRIVER_DEFAULT = 31,
    MID_DEFAULT = 32,
    BIZ_DEFAULT = 33,
    APP_ALIAS = 34,
    MODULE_COUNT = APP_ALIAS,
    LAST_MODULE = 30,
    REENTRANT_MODULE = 3,
    FAILING_START = 20,
    /* 含驱动和中间层的两个默认级别别名。 */
    START_ATTEMPTS = FAILING_START + 2
};

static int events[MODULE_COUNT * 2];
static size_t event_count;
static int callback_failures;
static int fail_init;
static ns_loop_t *expected_loop;

static int record_module_event(int event)
{
    if(event_count == sizeof(events) / sizeof(events[0])){
        return NS_E_RANGE;
    }
    events[event_count++] = event;
    if(ns_loop_get_default() != expected_loop){
        return NS_E_NO_LOOP;
    }
    if(event == REENTRANT_MODULE || event == -REENTRANT_MODULE){
        const int status = ns_module_init();
        EXPECT_EQ_CONT(status, NS_E_BUSY, callback_failures);
        /* 回调内的退出请求不应打断当前的启动或清理。 */
        ns_module_deinit();
    }
    return NS_OK;
}

int test_module_start(int id)
{
    const int status = record_module_event(id);
    if(status != NS_OK){
        return status;
    }
    return id == fail_init ? NS_E_PARAM : NS_OK;
}

void test_module_stop(int id)
{
    const int status = record_module_event(-id);
    EXPECT_EQ_CONT(status, NS_OK, callback_failures);
}

/* 刻意按反序以及跨层登记，由收集机制确定最终顺序。 */
TEST_MODULE_RECORD(29, ns_biz_module_level8_export);
TEST_MODULE_RECORD(19, ns_mid_module_level8_export);
TEST_MODULE_RECORD(9, ns_driver_module_level8_export);
TEST_MODULE_RECORD(27, ns_biz_module_level6_export);
TEST_MODULE_RECORD(17, ns_mid_module_level6_export);
TEST_MODULE_RECORD(7, ns_driver_module_level6_export);
TEST_MODULE_RECORD(25, ns_biz_module_level4_export);
TEST_MODULE_RECORD(15, ns_mid_module_level4_export);
TEST_MODULE_RECORD(5, ns_driver_module_level4_export);
TEST_MODULE_RECORD(23, ns_biz_module_level2_export);
TEST_MODULE_RECORD(13, ns_mid_module_level2_export);
TEST_MODULE_RECORD(3, ns_driver_module_level2_export);
TEST_MODULE_RECORD(21, ns_biz_module_level0_export);
TEST_MODULE_RECORD(11, ns_mid_module_level0_export);
TEST_MODULE_RECORD(1, ns_driver_module_level0_export);
TEST_MODULE_RECORD(DRIVER_DEFAULT, ns_driver_module_export);
TEST_MODULE_RECORD(MID_DEFAULT, ns_mid_module_export);
TEST_MODULE_RECORD(BIZ_DEFAULT, ns_biz_module_export);

static int module_priority(int event)
{
    switch(event){
    case DRIVER_DEFAULT: return 6;
    case MID_DEFAULT: return 16;
    case BIZ_DEFAULT: return 26;
    case APP_ALIAS: return 27;
    default: return event;
    }
}

static int expect_start_order(size_t count, int last_event)
{
    bool seen[MODULE_COUNT + 1] = {0};
    int previous_priority = 0;

    EXPECT_OK(event_count >= count);
    for(size_t index = 0; index < count; ++index){
        const int event = events[index];
        EXPECT_OK(event > 0 && event <= MODULE_COUNT);
        EXPECT_OK(!seen[event]);
        seen[event] = true;
        const int priority = module_priority(event);
        EXPECT_OK(priority >= previous_priority);
        previous_priority = priority;
    }
    EXPECT_EQ(events[count - 1], last_event);
    for(int event = 1; event <= MODULE_COUNT; ++event){
        EXPECT_EQ(seen[event], module_priority(event) <= module_priority(last_event));
    }
    return 0;
}

static int expect_reverse(size_t offset, size_t started)
{
    EXPECT_EQ(callback_failures, 0);
    EXPECT_EQ(event_count, offset + started);
    for(size_t index = 0; index < started; ++index){
        EXPECT_EQ(events[offset + index], -events[started - 1 - index]);
    }
    return 0;
}

static int test_start_and_stop(void)
{
    event_count = 0;
    EXPECT_OK(ns_module_init() == NS_OK);
    EXPECT_EQ(event_count, MODULE_COUNT);
    EXPECT_OK(expect_start_order(MODULE_COUNT, LAST_MODULE) == 0);
    EXPECT_OK(ns_module_init() == NS_E_EXISTS);
    EXPECT_EQ(event_count, MODULE_COUNT);
    ns_module_deinit();
    EXPECT_OK(expect_reverse(MODULE_COUNT, MODULE_COUNT) == 0);
    ns_module_deinit();
    EXPECT_EQ(event_count, MODULE_COUNT * 2);
    return 0;
}

static int test_rollback_and_restart(void)
{
    event_count = 0;
    fail_init = FAILING_START;
    EXPECT_OK(ns_module_init() == NS_E_PARAM);
    EXPECT_OK(expect_start_order(START_ATTEMPTS, FAILING_START) == 0);
    EXPECT_OK(expect_reverse(START_ATTEMPTS, START_ATTEMPTS - 1) == 0);
    ns_module_deinit();
    EXPECT_EQ(event_count, START_ATTEMPTS * 2 - 1);

    fail_init = 0;
    EXPECT_OK(test_start_and_stop() == 0);
    return 0;
}

static int test_modules_can_get_default_loop(void)
{
    ns_loop_t *loop = NULL;
    EXPECT_OK(ns_loop_get_default() == NULL);
    EXPECT_OK(ns_init() == NS_OK);
    const int create_status = ns_loop_create(&loop, NULL);
    if(create_status != NS_OK){
        (void)ns_shutdown();
        EXPECT_EQ(create_status, NS_OK);
    }
    ns_loop_set_default(loop);
    expected_loop = loop;

    const int result = test_start_and_stop();
    if(result != 0){
        ns_module_deinit();
    }
    EXPECT_OK(ns_loop_get_default() == loop);

    expected_loop = NULL;
    ns_loop_set_default(NULL);
    EXPECT_OK(ns_loop_get_default() == NULL);
    EXPECT_OK(ns_loop_destroy(loop) == NS_OK);
    EXPECT_OK(ns_shutdown() == NS_OK);
    return result;
}

int main(void)
{
    EXPECT_OK(ns_loop_get_default() == NULL);
    EXPECT_OK(test_start_and_stop() == 0);
    EXPECT_OK(test_rollback_and_restart() == 0);
    EXPECT_OK(test_modules_can_get_default_loop() == 0);
    return 0;
}
