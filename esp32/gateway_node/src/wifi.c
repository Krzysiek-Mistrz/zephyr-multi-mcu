/*
example of uasage:
wifi_start()
  ├── rejestruje callbacki
  └── k_work_reschedule(1s)
        │
        ▼
  connect_work_handler()
        │
        ▼
  net_mgmt(WIFI_CONNECT)  ──asynch──>  on_wifi()
                                          │
                          ┌───────────────┴───────────────┐
                          ▼                               ▼
                    success (status==0)           fail / disconnect
                    "waiting 4 ip"               k_work_reschedule(5s) → retry
                          │
                          ▼
                    on_ip() → NET_EVENT_IPV4_DHCP_BOUND
                          │
                          ▼
                    k_event_set_masked(EVT_NET_UP)
                    → rest of app knows the net workin 
*/

#include "app.h"
#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>

#define RETRY_S 5


LOG_MODULE_REGISTER(app_wifi, CONFIG_APP_LOG_LEVEL);

static struct net_mgmt_event_callback wifi_cb;
static struct net_mgmt_event_callback ip_cb;
static void connect_work_handler(struct k_work *work);
// define a delayable work item for wifi connection attempts
static K_WORK_DELAYABLE_DEFINE(connect_work, connect_work_handler);

// @brief work handler 4 wifi connect work item
static void connect_work_handler(struct k_work *work) {
    struct net_if *iface = net_if_get_default(); // get default network interface
    struct wifi_connect_req_params params = { // prepare wifi connection parameters
        .ssid = (const uint8_t *)CONFIG_APP_WIFI_SSID,
        .ssid_length = strlen(CONFIG_APP_WIFI_SSID),
        .psk = (const uint8_t *)CONFIG_APP_WIFI_PSK,
        .psk_length = strlen(CONFIG_APP_WIFI_PSK),
        .security = WIFI_SECURITY_TYPE_PSK,
        .channel = WIFI_CHANNEL_ANY,
        .band = WIFI_FREQ_BAND_2_4_GHZ,
        .mfp = WIFI_MFP_OPTIONAL,
    };
    ARG_UNUSED(work);
    LOG_INF("connecting 2 %s", CONFIG_APP_WIFI_SSID);
    // send wifi connect request 2 network management subsystem
    const int ret = net_mgmt(NET_REQUEST_WIFI_CONNECT, iface, &params, sizeof(params));

    if (ret != 0) {
        LOG_WRN("connect request failed: %d", ret);
        k_work_reschedule(&connect_work, K_SECONDS(RETRY_S));
    }
}

// @brief callback function 4 wifi events
static void on_wifi(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface) {
    ARG_UNUSED(iface);
    const struct wifi_status *status = cb->info;

    if (event == NET_EVENT_WIFI_CONNECT_RESULT) {
        if (status->status != 0) {
            LOG_WRN("connect failed: %d", status->status);
            // reschedule connect work item 2 retry after RETRY_S seconds
            k_work_reschedule(&connect_work, K_SECONDS(RETRY_S));
            return;
        }

        LOG_INF("connected, waiting 4 ip");
    } else if (event == NET_EVENT_WIFI_DISCONNECT_RESULT) {
        LOG_WRN("disconnected");
        // set network down event in app_events and clear network up event
        k_event_set_masked(&app_events, EVT_NET_DOWN, EVT_NET_UP | EVT_NET_DOWN);
        k_work_reschedule(&connect_work, K_SECONDS(RETRY_S));
    }
}

static void on_ip(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface) {
    ARG_UNUSED(cb);
    ARG_UNUSED(iface);

    // if the event is ipv4 dhcp bound, set network up event in app_events and clear network down event
    if (event == NET_EVENT_IPV4_DHCP_BOUND) {
        LOG_INF("got ip address");
        k_event_set_masked(&app_events, EVT_NET_UP, EVT_NET_UP | EVT_NET_DOWN); // set network up event in app_events and clear network down event
    }
}

void wifi_start(void) {
    net_mgmt_init_event_callback(&wifi_cb, on_wifi, NET_EVENT_WIFI_CONNECT_RESULT | NET_EVENT_WIFI_DISCONNECT_RESULT); // init wifi event callback
    net_mgmt_add_event_callback(&wifi_cb); // add wifi event callback 2 network
    net_mgmt_init_event_callback(&ip_cb, on_ip, NET_EVENT_IPV4_DHCP_BOUND); // init ip event callback
    net_mgmt_add_event_callback(&ip_cb); // add ip event callback 2 network
    k_work_reschedule(&connect_work, K_SECONDS(1)); // schedule connect work item 2 run immediately
}