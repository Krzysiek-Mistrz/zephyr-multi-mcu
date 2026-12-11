#ifndef APP_H
#define APP_H

#include <zephyr/kernel.h>
#include <projects/proto.h>

#define EVT_NET_UP BIT(0) // network is up, mqtt can connect BIT(n) simply gives n bit...
#define EVT_NET_DOWN BIT(1) // network is down, mqtt must disconnect

// global event object for app events & queue 4 telem
extern struct k_event app_events; // k_event is 32-bit flag obj in zephyr kernel ity manages threads waiting 4 events
extern struct k_msgq telemetry_queue; // just 4 storing diff telem data 4 prod and receiver threads

// @brief initializes node uart & link, returns 0 on success
int node_init(void);

// @brief sets node telemetry period, returns 0 on success
int node_set_period(uint32_t period_ms);

// @brief starts wifi connection process, returns immediately
void wifi_start(void);

#endif // APP_H