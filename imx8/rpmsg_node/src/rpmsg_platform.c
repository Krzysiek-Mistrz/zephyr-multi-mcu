#include "rpmsg_platform.h"
#include <addr_translation.h>
#include <metal/io.h>
#include <metal/sys.h>
#include <resource_table.h>
#include <zephyr/device.h>
#include <zephyr/drivers/ipm.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(rpmsg_platform);

#define SHM_NODE DT_CHOSEN(zephyr_ipc_shm)
#define SHM_ADDR DT_REG_ADDR(SHM_NODE)
#define SHM_SIZE DT_REG_SIZE(SHM_NODE)


static const struct device *const ipm = DEVICE_DT_GET(DT_CHOSEN(zephyr_ipc)); // device is device struct 4 Inter-Processor Mailbox chosen in the device tree
static metal_phys_addr_t shm_phys = SHM_ADDR; // metal_phys_addr_t is type for physical address representation
static metal_phys_addr_t rsc_phys;
static struct metal_io_region shm_io; // metal_io_region is struct representing a memory-mapped I/O region
static struct metal_io_region rsc_io;
static struct rpmsg_virtio_device rvdev; // rpmsg_virtio_device is struct representing a virtio device for RPMsg communication
static void *rsc_table; // pointer 2 resource table, which table is used by the remote processor 2 describe its resources 2 the host
static K_SEM_DEFINE(notify_sem, 0, 1);

/// @brief IPM interrupt service routine
static void ipm_isr(const struct device *dev, void *ctx, uint32_t id, volatile void *data) {
    ARG_UNUSED(dev);
    ARG_UNUSED(ctx);
    ARG_UNUSED(id);
    ARG_UNUSED(data);
    k_sem_give(&notify_sem);
}

/// @brief notify Linux side using IPM device
static int notify_linux(void *priv, uint32_t id) {
    ARG_UNUSED(priv);

    // send a notification to the Linux side using the IPM device
    return ipm_send(ipm, 0, id, &id, sizeof(id));
}

/// @brief set up shared memory and resource table for RPMsg communication
static int setup_memory(void) {
    struct metal_init_params params = METAL_INIT_DEFAULTS;
    int rsc_size;

    if (metal_init(&params) != 0) {
        return -EIO;
    }

    // initialize the shared memory I/O region with the physical address and size of the shared memory
    metal_io_init(&shm_io, (void *)SHM_ADDR, &shm_phys, SHM_SIZE, -1, 0,
                  addr_translation_get_ops(shm_phys));

    // linux reads this table 4m elf 2 know where vrings are
    rsc_table_get(&rsc_table, &rsc_size);
    rsc_phys = (uintptr_t)rsc_table;
    metal_io_init(&rsc_io, rsc_table, &rsc_phys, rsc_size, -1, 0, NULL);

    return 0;
}

/// @brief set up virtio vring for RPMsg communication
static int setup_vring(struct virtio_device *vdev, int idx, struct fw_rsc_vdev_vring *vring) {
    // virtio_device is struct representing a virtio device, idx is index of the vring, fw_rsc_vdev_vring 
    // is struct representing a virtio vring resource in the resource table
    return rproc_virtio_init_vring(vdev, idx, vring->notifyid, (void *)vring->da, &rsc_io,
                                   vring->num, vring->align);
}

/// @brief initialize RPMsg platform for communication w/ Linux side
struct rpmsg_device *rpmsg_platform_init(void) {
    if (!device_is_ready(ipm) || setup_memory() != 0) {
        LOG_ERR("platform not ready");
        return NULL;
    }

    // register the IPM interrupt service routine and enable the IPM device
    ipm_register_callback(ipm, ipm_isr, NULL);
    
    // enable the IPM device to allow notifications 2 be sent 2 the Linux side
    if (ipm_set_enabled(ipm, 1) != 0) {
        LOG_ERR("mailbox not enabled");

        return NULL;
    }

    // create a virtio device for RPMsg communication using the resource table and shared memory I/O region
    struct virtio_device *vdev = rproc_virtio_create_vdev(VIRTIO_DEV_DEVICE, VDEV_ID,
                                                          rsc_table_to_vdev(rsc_table), &rsc_io,
                                                          NULL, notify_linux, NULL);

    if (vdev == NULL) {
        LOG_ERR("no vdev");

        return NULL;
    }

    rproc_virtio_wait_remote_ready(vdev); // blocks till linux driver is up

    // set up the virtio vrings and initialize the RPMsg device using the virtio device and shared memory I/O region
    if (setup_vring(vdev, 0, rsc_table_get_vring0(rsc_table)) != 0 ||
        setup_vring(vdev, 1, rsc_table_get_vring1(rsc_table)) != 0 ||
        rpmsg_init_vdev(&rvdev, vdev, NULL, &shm_io, NULL) != 0) {
        LOG_ERR("vring/rpmsg init failed");
        rproc_virtio_remove_vdev(vdev);
        
        return NULL;
    }

    // return RPMsg device 4 com w/ Linux side
    return rpmsg_virtio_get_rpmsg_device(&rvdev);
}

/// @brief process RPMsg platform events, waiting for notifications from the Linux side
void rpmsg_platform_process(k_timeout_t timeout) {
    if (k_sem_take(&notify_sem, timeout) == 0) {
        // notify the virtio device that a notification has been received 4m Linux side, allowing the RPMsg com 2 proceed
        rproc_virtio_notified(rvdev.vdev, VRING1_ID);
    }
}
