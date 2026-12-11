/**
 * @file ns_module.c
 * @brief nanosig 模块的顺序初始化和逆序退出，参考 eventhub_os 模块机制。
 *
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#include <nanosig/nanosig_module.h>

enum ns_module_state {
    NS_MODULE_IDLE,
    NS_MODULE_STARTING,
    NS_MODULE_ACTIVE,
    NS_MODULE_STOPPING
};

static ns_module_registry_t g_registry;
static size_t g_started_count;
static enum ns_module_state g_state;

static void ns_module_stop_started(void)
{
    g_state = NS_MODULE_STOPPING;
    while (g_started_count != 0u) {
        ns_module_deinit_fn deinit = g_registry.records[--g_started_count].deinit;
        if (deinit != NULL) {
            deinit();
        }
    }

    ns_module_registry_close(&g_registry);
    g_state = NS_MODULE_IDLE;
}

int ns_module_init(void)
{
    if (g_state != NS_MODULE_IDLE) {
        return g_state == NS_MODULE_ACTIVE ? NS_E_EXISTS : NS_E_BUSY;
    }

    g_state = NS_MODULE_STARTING;
    int status = ns_module_registry_open(&g_registry);
    if (status != NS_OK) {
        g_state = NS_MODULE_IDLE;
        return status;
    }

    while (g_started_count < g_registry.count) {
        ns_module_init_fn init = g_registry.records[g_started_count].init;
        status = init != NULL ? init() : NS_E_INVAL;
        if (status != NS_OK) {
            ns_module_stop_started();
            return status;
        }
        ++g_started_count;
    }

    g_state = NS_MODULE_ACTIVE;
    return NS_OK;
}

void ns_module_deinit(void)
{
    if (g_state == NS_MODULE_ACTIVE) {
        ns_module_stop_started();
    }
}
