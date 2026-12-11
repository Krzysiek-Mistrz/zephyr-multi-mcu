#include "app.h"
#include <zephyr/logging/log.h>


// registering logging mod w/ Zephyr logging
LOG_MODULE_REGISTER(main, CONFIG_APP_LOG_LEVEL);
K_EVENT_DEFINE(app_events); // global event object for app events
// global msgqueue 4 telem data 4m node -> mqtt thread
K_MSGQ_DEFINE(telemetry_queue, sizeof(proto_telemetry_t), 16, 4);

int main(void)
{
	const int ret = node_init();

	if (ret != 0) {
		LOG_ERR("node uart failed: %d", ret);
		return ret;
	}

	wifi_start();

	return 0;
}
