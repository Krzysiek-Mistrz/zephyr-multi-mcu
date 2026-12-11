#include "app.h"
#include <errno.h>
#include <string.h>
#include <zephyr/data/json.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/mqtt.h>
#include <zephyr/net/socket.h>


LOG_MODULE_REGISTER(app_mqtt, CONFIG_APP_LOG_LEVEL);

#define TOPIC_TELEMETRY "projects/gateway_node/telemetry" // where we publish telem data
#define TOPIC_CMD "projects/gateway_node/cmd" // 
#define RETRY_S 5

static struct mqtt_client client; // mqtt client instance
static struct sockaddr_storage broker; // broker address
// buffers for mqtt client
static uint8_t rx_buf[256]; 
static uint8_t tx_buf[256];
static bool connected;

// command structure for parsing JSON commands
struct cmd {
    int32_t period_ms;
};

// json object descriptor 4 command structure
static const struct json_obj_descr cmd_descr[] = {
    JSON_OBJ_DESCR_PRIM(struct cmd, period_ms, JSON_TOK_NUMBER), // period in ms
};

// json object descriptor 4 telemetry structure
static const struct json_obj_descr telemetry_descr[] = {
    JSON_OBJ_DESCR_PRIM(proto_telemetry_t, uptime_ms, JSON_TOK_UINT), 
    JSON_OBJ_DESCR_PRIM(proto_telemetry_t, temp_mc, JSON_TOK_NUMBER),
    JSON_OBJ_DESCR_PRIM(proto_telemetry_t, presses, JSON_TOK_UINT),
};

// @brief subscribe 2 topic
static int subscribe(struct mqtt_client *c) {
    // creating topic of type mqtt_topic for subscription only 1
    struct mqtt_topic topic = { 
        .topic = {
            .utf8 = (const uint8_t *)TOPIC_CMD,
            .size = strlen(TOPIC_CMD),
        },
        .qos = MQTT_QOS_0_AT_MOST_ONCE,
    };

    // subscr list 4 u can subrcibe multiple topics
    const struct mqtt_subscription_list list = {
        .list = &topic,
        .list_count = 1,
        .message_id = 1,
    };

    return mqtt_subscribe(c, &list); // subscribe to the topic 4m now on broker send us msgs 4m these topics...
}

// @brief we subsciribe only 1 top so theres no need 2 check its name
static void on_publish(struct mqtt_client *c, const struct mqtt_publish_param *pub) {
    char payload[64];
    uint32_t left = pub->message.payload.len;
    struct cmd cmd;

    if (left >= sizeof(payload)) {
        while (left > 0U) {
            // read the payload in chunks if its too long 4 us
            const uint32_t chunk = MIN(left, sizeof(payload));

            // mqtt_readall_publish_payload reads the payload & stores it in the buffer
            if (mqtt_readall_publish_payload(c, (uint8_t *)payload, chunk) != 0) {
                return;
            }

            left -= chunk;
        }

        LOG_WRN("cmd too long");

        return;
    }

    // read the payload in one go if its small enough & save it in the buffer
    if (mqtt_readall_publish_payload(c, (uint8_t *)payload, left) != 0) {
        return;
    }

    // parse json, BIT(0) = 1st (& only) field of struct cmd was found
    if (json_obj_parse(payload, left, cmd_descr, ARRAY_SIZE(cmd_descr), &cmd) != BIT(0) || 
        cmd.period_ms <= 0) {
        LOG_WRN("bad cmd");
        return;
    }

    LOG_INF("set period %d ms", cmd.period_ms);
    node_set_period((uint32_t)cmd.period_ms); // set the new period 4 telem data collection
}

static void on_mqtt(struct mqtt_client *c, const struct mqtt_evt *evt) {
    switch (evt->type) {
        // handle the connack event which is 4 successful connection 2 the broker
        case MQTT_EVT_CONNACK:
            if (evt->result != 0) {
                LOG_ERR("connack: %d", evt->result);
                break;
            }

            LOG_INF("broker connected");
            connected = true;
            subscribe(c); // subscribe 2 the topic 4m receiving commands
            break;

        case MQTT_EVT_DISCONNECT:
            LOG_WRN("broker disconnected");
            connected = false;
            break;

        case MQTT_EVT_PUBLISH:
            on_publish(c, &evt->param.publish); // handle the publish event which is 4 receiving a message from the broker
            break;

        default:
            break;
    }
}

// @brief setup mqtt client instance
static int client_setup(void) {
    // setup the broker address
    struct sockaddr_in *addr = (struct sockaddr_in *)&broker;

    addr->sin_family = AF_INET; // set the address family to AF_INET for IPv4
    addr->sin_port = htons(CONFIG_APP_MQTT_PORT); // set the port number 2 configured MQTT port

    // convert broker address 4m string to binary form
    if (zsock_inet_pton(AF_INET, CONFIG_APP_MQTT_BROKER, &addr->sin_addr) != 1) {
        return -EINVAL;
    }

    // initialize mqtt client instance
    mqtt_client_init(&client);
    client.broker = &broker;
    client.evt_cb = on_mqtt;
    client.client_id.utf8 = (const uint8_t *)"practice_gateway";
    client.client_id.size = strlen("practice_gateway");
    client.protocol_version = MQTT_VERSION_3_1_1;
    client.rx_buf = rx_buf;
    client.rx_buf_size = sizeof(rx_buf);
    client.tx_buf = tx_buf;
    client.tx_buf_size = sizeof(tx_buf);
    client.transport.type = MQTT_TRANSPORT_NON_SECURE;

    return 0;
}

// @brief waits up 2 timeout 4 data on socket & handles it, then keepalive
static int process(int timeout_ms) {
    // poll the socket for incoming data
    struct zsock_pollfd fd = {
        .fd = client.transport.tcp.sock,
        .events = ZSOCK_POLLIN,
    };

    int ret = zsock_poll(&fd, 1, timeout_ms);

    if (ret < 0) {
        return -errno;
    }
    if (ret > 0) {
        // process incoming data 4m the broker
        ret = mqtt_input(&client);
        if (ret != 0) {
            return ret;
        }
    }

    ret = mqtt_live(&client); // send keepalive ping 2 the broker if needed

    return (ret == -EAGAIN) ? 0 : ret; // EAGAIN = not time yet 4 ping
}

// @brief publish telem data 2 broker
static int publish(const proto_telemetry_t *telemetry) {
    char json[96];
    const int ret = json_obj_encode_buf(telemetry_descr, ARRAY_SIZE(telemetry_descr), telemetry,
                                        json, sizeof(json));

    if (ret != 0) {
        return ret;
    }

    const struct mqtt_publish_param param = {
        .message = {
            .topic = {
                .topic = {
                    .utf8 = (const uint8_t *)TOPIC_TELEMETRY,
                    .size = strlen(TOPIC_TELEMETRY),
                },
                .qos = MQTT_QOS_0_AT_MOST_ONCE,
            },
            .payload = { .data = (uint8_t *)json, .len = strlen(json) },
        },
    };

    return mqtt_publish(&client, &param);
}

// @brief handle the mqtt session, including connecting to the broker, subscribing to topics, and publishing telemetry data
static void session(void) {
    proto_telemetry_t telemetry;
    int ret = client_setup(); // setup the mqtt client instance

    if (ret == 0) {
        ret = mqtt_connect(&client); // connect to the broker
    }
    if (ret != 0) {
        LOG_WRN("mqtt_connect failed: %d", ret);

        return;
    }

    ret = process(5000); // wait 4 connack

    if (ret != 0 || !connected) {
        LOG_WRN("no connack: %d", ret);
        mqtt_abort(&client); // abort the mqtt session if no connack received

        return;
    }

    // main loop 4 handling incoming messages & publishing telemetry data
    while (connected && ret == 0) {
        if (k_event_test(&app_events, EVT_NET_DOWN) != 0U) {
            break;
        }

        ret = process(100); // wait 4 incoming messages

        while (ret == 0 && connected &&
               // check if there is telemetry data in the queue & save it 2 the telemetry var
               k_msgq_get(&telemetry_queue, &telemetry, K_NO_WAIT) == 0) {
            ret = publish(&telemetry); // publish the telemetry data 2 the broker
        }
    }

    LOG_WRN("session end: %d", ret);

    if (connected) {
        // abort the mqtt session if still connected
        mqtt_abort(&client);
        connected = false;
    }
}

static void mqtt_thread(void *p1, void *p2, void *p3) {
    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    for (;;) {
        k_event_wait(&app_events, EVT_NET_UP, false, K_FOREVER); // wait 4 network up event
        session(); // handle mqtt session
        k_sleep(K_SECONDS(RETRY_S)); // wait 4 retry interval b4 trying 2 connect again
    }
}

K_THREAD_DEFINE(mqtt_tid, 4096, mqtt_thread, NULL, NULL, NULL, 7, 0, 0); // define the mqtt thread with a stack size of 4096 bytes and priority of 7