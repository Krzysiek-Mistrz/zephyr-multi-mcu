#include "app.h"

// publishers dont know who listens -> adding new consumer = 1 observer more
ZBUS_OBS_DECLARE(comm_listener, log_listener, ui_mode_listener, telemetry_mode_listener);

ZBUS_CHAN_DEFINE(chan_telemetry, proto_telemetry_t, NULL, NULL,
                 ZBUS_OBSERVERS(comm_listener, log_listener),
                 ZBUS_MSG_INIT(0));

ZBUS_CHAN_DEFINE(chan_mode, mode_msg_t, NULL, NULL,
                 ZBUS_OBSERVERS(ui_mode_listener, telemetry_mode_listener),
                 ZBUS_MSG_INIT(.mode = MODE_NORMAL));
