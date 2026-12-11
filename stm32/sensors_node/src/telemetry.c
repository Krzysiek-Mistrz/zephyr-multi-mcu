#include "app.h"
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>
#include <zephyr/task_wdt/task_wdt.h>

LOG_MODULE_REGISTER(telemetry, CONFIG_APP_LOG_LEVEL);

#define WAKE_SLICE_MS 1000

static const struct device *const temp_dev = DEVICE_DT_GET(DT_ALIAS(die_temp0));
static K_SEM_DEFINE(trigger, 0, 1);
static atomic_t mode = ATOMIC_INIT(MODE_NORMAL);

void telemetry_trigger(void) {
    k_sem_give(&trigger);
}

// @brief listener runs in publisher thread so only fast things here
static void on_mode(const struct zbus_channel *chan) {
    const mode_msg_t *msg = zbus_chan_const_msg(chan);

    atomic_set(&mode, msg->mode);
    k_sem_give(&trigger);
}
ZBUS_LISTENER_DEFINE(telemetry_mode_listener, on_mode);

static uint32_t current_period(void) {
    const uint32_t base = config_period_ms();

    switch (atomic_get(&mode)) {
        case MODE_FAST:
            return MAX(base / 4U, 100U);
        case MODE_SLEEP:
            return base * 10U;
        default:
            return base;
    }
}

static int read_temp_mc(int32_t *out) {
    struct sensor_value val;
    int ret = sensor_sample_fetch(temp_dev);

    if (ret == 0) {
        ret = sensor_channel_get(temp_dev, SENSOR_CHAN_DIE_TEMP, &val);
    }
    if (ret == 0) {
        *out = (int32_t)sensor_value_to_milli(&val);
    }

    return ret;
}

// @brief sleeps whole period but in slices -> wdt can be fed even when period is 1 min
static void wait_for_next(int wdt) {
    const int64_t start = k_uptime_get();

    for (;;) {
        task_wdt_feed(wdt);

        const int64_t left = start + current_period() - k_uptime_get();

        if (left <= 0) {
            return;
        }
        if (k_sem_take(&trigger, K_MSEC(MIN(left, WAKE_SLICE_MS))) == 0) {
            return;
        }
    }
}

static void telemetry_thread(void *p1, void *p2, void *p3) {
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    k_event_wait(&app_events, APP_EVT_READY, false, K_FOREVER);

    const int wdt = app_wdt_add("telemetry");

    if (!device_is_ready(temp_dev)) {
        LOG_ERR("temp sensor not ready");
        task_wdt_delete(wdt);
        return;
    }

    for (;;) {
        proto_telemetry_t telemetry = {
            .uptime_ms = k_uptime_get_32(),
            .presses = ui_presses(),
        };
        int ret = read_temp_mc(&telemetry.temp_mc);

        if (ret == 0) {
            ret = zbus_chan_pub(&chan_telemetry, &telemetry, K_MSEC(100));
        }
        if (ret != 0) {
            LOG_WRN("sample lost: %d", ret);
        }

        wait_for_next(wdt);
    }
}
K_THREAD_DEFINE(telemetry_tid, 1536, telemetry_thread, NULL, NULL, NULL, 7, 0, 0);

static void on_log(const struct zbus_channel *chan) {
    const proto_telemetry_t *t = zbus_chan_const_msg(chan);

    LOG_INF("t=%u ms temp=%d mC presses=%u", t->uptime_ms, t->temp_mc, t->presses);
}
ZBUS_LISTENER_DEFINE(log_listener, on_log);
