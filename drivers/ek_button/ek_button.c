/*
 * Out of tree driver: gpio irq wakes it up, then delayable work samples the pin till
 * embedkit debounce is stable. No polling while nothing happens.
 */
 
#define DT_DRV_COMPAT embedkit_button

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "debounce.h"

LOG_MODULE_REGISTER(ek_button, CONFIG_PRACTICE_BUTTON_LOG_LEVEL);

// const -> lands in flash
struct ek_button_config {
    struct gpio_dt_spec gpio;
    uint16_t code;
    uint32_t sample_ms;
    uint32_t stable_samples;
};

// mutable -> ram
struct ek_button_data {
    const struct device *dev;
    struct gpio_callback cb;
    struct k_work_delayable work;
    debounce_t debounce;
};

static void ek_button_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins) {
    struct ek_button_data *data = CONTAINER_OF(cb, struct ek_button_data, cb);

    ARG_UNUSED(port);
    ARG_UNUSED(pins);
    // schedule (not reschedule) -> bouncing doesnt postpone already planned sample
    k_work_schedule(&data->work, K_NO_WAIT);
}

static void ek_button_work(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct ek_button_data *data = CONTAINER_OF(dwork, struct ek_button_data, work);
    const struct ek_button_config *cfg = data->dev->config;
    const int raw = gpio_pin_get_dt(&cfg->gpio); // takes GPIO_ACTIVE_LOW into account

    if (raw < 0) {
        LOG_ERR("gpio read failed: %d", raw);
        return;
    }

    const debounce_event_t evt = debounce_update(&data->debounce, raw != 0);

    if (evt != DEBOUNCE_NONE) {
        input_report_key(data->dev, cfg->code, evt == DEBOUNCE_EVT_PRESSED, true, K_NO_WAIT);
    }

    const debounce_state_t state = debounce_state(&data->debounce);

    if (state == DEBOUNCE_DEBOUNCING || state == DEBOUNCE_RELEASING) {
        k_work_schedule(&data->work, K_MSEC(cfg->sample_ms));
    }
}

static int ek_button_init(const struct device *dev) {
    const struct ek_button_config *cfg = dev->config;
    struct ek_button_data *data = dev->data;
    int ret;

    if (!gpio_is_ready_dt(&cfg->gpio)) {
        return -ENODEV;
    }

    data->dev = dev;
    debounce_init(&data->debounce, cfg->stable_samples);
    k_work_init_delayable(&data->work, ek_button_work);

    ret = gpio_pin_configure_dt(&cfg->gpio, GPIO_INPUT);
    if (ret < 0) {
        return ret;
    }

    gpio_init_callback(&data->cb, ek_button_isr, BIT(cfg->gpio.pin));
    ret = gpio_add_callback_dt(&cfg->gpio, &data->cb);
    if (ret < 0) {
        return ret;
    }

    return gpio_pin_interrupt_configure_dt(&cfg->gpio, GPIO_INT_EDGE_BOTH);
}

#define EK_BUTTON_DEFINE(n)                                                                        \
    static const struct ek_button_config ek_button_config_##n = {                                  \
        .gpio = GPIO_DT_SPEC_INST_GET(n, gpios),                                                   \
        .code = DT_INST_PROP(n, zephyr_code),                                                      \
        .sample_ms = DT_INST_PROP(n, sample_ms),                                                   \
        .stable_samples = DT_INST_PROP(n, stable_samples),                                         \
    };                                                                                             \
    static struct ek_button_data ek_button_data_##n;                                               \
    DEVICE_DT_INST_DEFINE(n, ek_button_init, NULL, &ek_button_data_##n, &ek_button_config_##n,     \
                          POST_KERNEL, CONFIG_INPUT_INIT_PRIORITY, NULL);

// 1 driver instance 4 each enabled devicetree node w/ compatible = "embedkit,button"
DT_INST_FOREACH_STATUS_OKAY(EK_BUTTON_DEFINE)
