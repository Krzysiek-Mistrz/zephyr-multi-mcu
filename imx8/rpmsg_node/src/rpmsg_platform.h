#ifndef RPMSG_PLATFORM_H
#define RPMSG_PLATFORM_H

#include <openamp/open_amp.h>
#include <zephyr/kernel.h>


/// @brief waits 4 linux & creates rpmsg device, NULL on failure
struct rpmsg_device *rpmsg_platform_init(void);

/// @brief handles 1 notification 4m linux, rx callbacks run inside
void rpmsg_platform_process(k_timeout_t timeout);


#endif // RPMSG_PLATFORM_H