/*
 * Copyright (c) 2016 Intel Corporation
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app.h"
#include <stdlib.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/task_wdt/task_wdt.h>


// This file is the main entry point for the STM32 sensors node application
LOG_MODULE_REGISTER(main, CONFIG_APP_LOG_LEVEL);
K_EVENT_DEFINE(app_events); // event group for app events, used to signal readiness

/// @brief watchdog timer callback function, called when a thread is stuck
static void on_wdt(int channel, void *user) {
    ARG_UNUSED(channel);
    // runs in isr, log is deferred so we have 2 flush it manually
    LOG_ERR("thread %s is stuck, reboot", (const char *)user);
    log_panic(); // flush log buffer and halt logging
    sys_reboot(SYS_REBOOT_COLD); // reboot the system
}

/// @brief add thread 2 task watchdog, returns the channel number
int app_wdt_add(const char *name) {
    const int channel = task_wdt_add(CONFIG_APP_WDT_TIMEOUT_MS, on_wdt, (void *)name);
    __ASSERT(channel >= 0, "no free wdt channel");

    return channel;
}

/// @brief func 2 log the reset cause
static void log_reset_cause(void) {
    uint32_t cause = 0U;

    if (hwinfo_get_reset_cause(&cause) == 0) {
        LOG_INF("reset cause: 0x%08x%s", cause, (cause & RESET_WATCHDOG) ? " (watchdog)" : "");
        hwinfo_clear_reset_cause();
    }
}

int main(void) {
	// device hw_wdt 4 watchdog timer, used 2 detect stuck threads
	const struct device *const hw_wdt = DEVICE_DT_GET(DT_ALIAS(watchdog0));
	int ret;
	log_reset_cause(); // log the reset cause, if any
	ret = config_init(); // initialize the configuration subsystem

	if (ret != 0) {
		LOG_WRN("settings failed: %d, defaults used", ret); // not critical
	}

	ret = comm_init(); // initialize the communication subsystem
	
	if (ret != 0) {
		LOG_ERR("comm init failed: %d", ret);
		return ret;
	}

	ret = ui_init(); // initialize the user interface subsystem

	if (ret != 0) {
		LOG_ERR("ui init failed: %d", ret);
		return ret;
	}

	ret = task_wdt_init(device_is_ready(hw_wdt) ? hw_wdt : NULL);

	if (ret != 0) {
		LOG_ERR("wdt init failed: %d", ret);
		return ret;
	}

	LOG_INF("node ready on %s", CONFIG_BOARD);
	// k_event_post sets APP_EVT_READY and wakes up current threads which r pending...
	k_event_post(&app_events, APP_EVT_READY);

	return 0;
}