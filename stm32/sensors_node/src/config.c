#include "app.h"
#include <errno.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(config, CONFIG_APP_LOG_LEVEL);

#define PERIOD_MIN_MS 100U
#define PERIOD_MAX_MS 60000U

// read by telemetry, written by shell & comm threads
static atomic_t period = ATOMIC_INIT(CONFIG_APP_DEFAULT_PERIOD_MS);

static bool period_valid(uint32_t ms) {
    return ms >= PERIOD_MIN_MS && ms <= PERIOD_MAX_MS;
}

// @brief called by settings_load 4 each key under "app/"
static int app_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    uint32_t value;

    if (!settings_name_steq(name, "period", NULL)) {
        return -ENOENT;
    }
    if (len != sizeof(value)) {
        return -EINVAL;
    }

    const ssize_t count = read_cb(cb_arg, &value, sizeof(value));

    if (count < 0) {
        return (int)count;
    }
    if (count != sizeof(value) || !period_valid(value)) {
        return -EINVAL;
    }

    atomic_set(&period, (atomic_val_t)value);

    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(app, "app", NULL, app_set, NULL, NULL);

int config_init(void) {
    int ret = settings_subsys_init();

    if (ret != 0) {
        return ret;
    }

    ret = settings_load_subtree("app");
    LOG_INF("period: %u ms", config_period_ms());

    return ret;
}

uint32_t config_period_ms(void) {
    return (uint32_t)atomic_get(&period);
}

int config_set_period_ms(uint32_t period_ms) {
    if (!period_valid(period_ms)) {
        return -EINVAL;
    }

    atomic_set(&period, (atomic_val_t)period_ms);
    telemetry_trigger(); // new period works immediately

    return settings_save_one("app/period", &period_ms, sizeof(period_ms));
}
