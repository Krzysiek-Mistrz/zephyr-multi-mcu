#include "app.h"
#include <errno.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/input/input.h>
#include <zephyr/logging/log.h>
#include "fsm.h"

LOG_MODULE_REGISTER(ui, CONFIG_APP_LOG_LEVEL);

#define LONG_PRESS_MS 1000
#define LED_STEP_MS 20

enum {
    EV_SHORT = 0,
    EV_LONG,
};

static const struct pwm_dt_spec led = PWM_DT_SPEC_GET(DT_ALIAS(status_led));
static fsm_t mode_fsm;
static atomic_t presses;
static atomic_t led_mode = ATOMIC_INIT(MODE_NORMAL);

static void publish_mode(void *ctx) {
    const fsm_t *f = ctx;
    const mode_msg_t msg = { .mode = (app_mode_t)fsm_state(f) };
    const int ret = zbus_chan_pub(&chan_mode, &msg, K_MSEC(100));

    if (ret != 0) {
        LOG_ERR("mode publish failed: %d", ret);
    }
}

// short press: normal <-> fast, long press: go 2 sleep, any press wakes up
static const fsm_transition_t mode_table[] = {
    { MODE_NORMAL, EV_SHORT, MODE_FAST,   publish_mode },
    { MODE_FAST,   EV_SHORT, MODE_NORMAL, publish_mode },
    { MODE_NORMAL, EV_LONG,  MODE_SLEEP,  publish_mode },
    { MODE_FAST,   EV_LONG,  MODE_SLEEP,  publish_mode },
    { MODE_SLEEP,  EV_SHORT, MODE_NORMAL, publish_mode },
    { MODE_SLEEP,  EV_LONG,  MODE_NORMAL, publish_mode },
};

// all fsm events go through system workqueue -> fsm needs no lock
static void short_press_work(struct k_work *work) {
    ARG_UNUSED(work);
    fsm_dispatch(&mode_fsm, EV_SHORT);
}
static K_WORK_DEFINE(short_work, short_press_work);

static void long_press_work(struct k_work *work) {
    ARG_UNUSED(work);
    fsm_dispatch(&mode_fsm, EV_LONG);
}
static K_WORK_DELAYABLE_DEFINE(long_work, long_press_work);

static void on_input(struct input_event *evt, void *user) {
    ARG_UNUSED(user);

    if (evt->type != INPUT_EV_KEY || evt->code != INPUT_KEY_0) {
        return;
    }

    if (evt->value) {
        atomic_inc(&presses);
        k_work_schedule(&long_work, K_MSEC(LONG_PRESS_MS));
    } else if (k_work_delayable_is_pending(&long_work)) {
        // released b4 long press happend
        k_work_cancel_delayable(&long_work);
        k_work_submit(&short_work);
    }
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_NODELABEL(ek_button)), on_input, NULL);

static void on_mode(const struct zbus_channel *chan) {
    const mode_msg_t *msg = zbus_chan_const_msg(chan);
    static const char *const names[] = { "NORMAL", "FAST", "SLEEP" };

    atomic_set(&led_mode, msg->mode);
    LOG_INF("mode: %s", names[msg->mode]);
}
ZBUS_LISTENER_DEFINE(ui_mode_listener, on_mode);

// @brief led breathes, speed depends on mode
static void led_work_handler(struct k_work *work) {
    static int duty;
    static int dir = 1;
    int step;

    ARG_UNUSED(work);

    switch (atomic_get(&led_mode)) {
        case MODE_FAST:
            step = 8;
            break;
        case MODE_SLEEP:
            step = 0;
            duty = 0;
            break;
        default:
            step = 2;
            break;
    }

    duty += dir * step;

    if (duty >= 100 || duty <= 0) {
        duty = CLAMP(duty, 0, 100);
        dir = (duty == 0) ? 1 : -1;
    }

    pwm_set_pulse_dt(&led, led.period / 100U * (uint32_t)duty);
}
static K_WORK_DEFINE(led_work, led_work_handler);

// @brief timer handler runs in isr, real work goes 2 workqueue
static void led_timer_handler(struct k_timer *timer) {
    ARG_UNUSED(timer);
    k_work_submit(&led_work);
}
static K_TIMER_DEFINE(led_timer, led_timer_handler, NULL);

int ui_init(void) {
    if (!pwm_is_ready_dt(&led)) {
        return -ENODEV;
    }

    fsm_init(&mode_fsm, mode_table, ARRAY_SIZE(mode_table), MODE_NORMAL, &mode_fsm);
    k_timer_start(&led_timer, K_MSEC(LED_STEP_MS), K_MSEC(LED_STEP_MS));

    return 0;
}

uint32_t ui_presses(void) {
    return (uint32_t)atomic_get(&presses);
}
