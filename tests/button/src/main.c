#include <zephyr/ztest.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/input/input.h>

#define BUTTON DT_NODELABEL(ek_button)

static const struct gpio_dt_spec pin = GPIO_DT_SPEC_GET(BUTTON, gpios);
static int pressed;
static int released;

static void on_input(struct input_event *evt, void *user) {
    ARG_UNUSED(user);

    if (evt->code != INPUT_KEY_0) {
        return;
    }
    if (evt->value) {
        pressed++;
    } else {
        released++;
    }
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(BUTTON), on_input, NULL);

// button is active low so pressed = 0V
static void set_pressed(bool state) {
    gpio_emul_input_set(pin.port, pin.pin, state ? 0 : 1);
}

static void before(void *fixture) {
    ARG_UNUSED(fixture);
    set_pressed(false);
    k_msleep(100);
    pressed = 0;
    released = 0;
}

ZTEST_SUITE(button, NULL, NULL, before, NULL, NULL);

ZTEST(button, test_press_and_release) {
    set_pressed(true);
    k_msleep(100);
    zassert_equal(pressed, 1);
    zassert_equal(released, 0);

    set_pressed(false);
    k_msleep(100);
    zassert_equal(released, 1);
}

ZTEST(button, test_short_glitch_is_ignored) {
    set_pressed(true);
    k_msleep(3);
    set_pressed(false);
    k_msleep(100);
    zassert_equal(pressed, 0);
    zassert_equal(released, 0);
}

ZTEST(button, test_bouncing_gives_one_press) {
    for (int i = 0; i < 10; i++) {
        set_pressed(i % 2 == 0);
        k_msleep(2);
    }

    set_pressed(true);
    k_msleep(100);
    zassert_equal(pressed, 1);
    zassert_equal(released, 0);
}
