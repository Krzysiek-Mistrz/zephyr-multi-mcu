#ifndef APP_H
#define APP_H

#include <zephyr/kernel.h>
#include <zephyr/zbus/zbus.h>
#include <projects/proto.h>


typedef enum {
    MODE_NORMAL = 0,
    MODE_FAST,
    MODE_SLEEP,
} app_mode_t;

typedef struct {
    app_mode_t mode;
} mode_msg_t;

ZBUS_CHAN_DECLARE(chan_telemetry, chan_mode);

// config.c
int config_init(void);
uint32_t config_period_ms(void);
int config_set_period_ms(uint32_t period_ms); // saves 2 flash 2

// telemetry.c
void telemetry_trigger(void); // wakes thread up, measures now

// comm.c
int comm_init(void);
int comm_ping(void);
int comm_set_remote_period(uint32_t period_ms);
void comm_stats(uint32_t *ok, uint32_t *crc_errors, uint32_t *dropped);

// ui.c
int ui_init(void);
uint32_t ui_presses(void);

// main.c, 4 threads: register in task watchdog & die loudly on failure
int app_wdt_add(const char *name);

// telemetry.c & comm.c threads start delayed till main finished init
extern struct k_event app_events;
#define APP_EVT_READY BIT(0)

#endif // APP_H
