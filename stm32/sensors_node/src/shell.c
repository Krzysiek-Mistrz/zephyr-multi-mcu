#include "app.h"
#include <stdlib.h>
#include <zephyr/shell/shell.h>


static int cmd_status(const struct shell *sh, size_t argc, char **argv) {
    uint32_t ok;
    uint32_t crc_errors;
    uint32_t dropped;

    ARG_UNUSED(argc);
    ARG_UNUSED(argv);

    comm_stats(&ok, &crc_errors, &dropped);
    shell_print(sh, "period:  %u ms", config_period_ms());
    shell_print(sh, "presses: %u", ui_presses());
    shell_print(sh, "link:    ok=%u crc_err=%u dropped=%u", ok, crc_errors, dropped);

    return 0;
}

static int cmd_period(const struct shell *sh, size_t argc, char **argv) {
    int err = 0;
    const unsigned long value = shell_strtoul(argv[1], 10, &err);

    ARG_UNUSED(argc);

    if (err == 0) {
        err = config_set_period_ms((uint32_t)value);
    }
    if (err != 0) {
        shell_error(sh, "failed: %d (allowed 100..60000)", err);
    }

    return err;
}

static int cmd_ping(const struct shell *sh, size_t argc, char **argv) {
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    shell_print(sh, "ping sent, w/ D8-D2 wire u should see pong in logs");

    return comm_ping();
}

static int cmd_remote(const struct shell *sh, size_t argc, char **argv) {
    int err = 0;
    const unsigned long value = shell_strtoul(argv[1], 10, &err);

    ARG_UNUSED(sh);
    ARG_UNUSED(argc);

    return (err != 0) ? err : comm_set_remote_period((uint32_t)value);
}

static int cmd_hang(const struct shell *sh, size_t argc, char **argv) {
    ARG_UNUSED(argc);
    ARG_UNUSED(argv);
    shell_warn(sh, "locking scheduler, watchdog should reset us...");
    k_msleep(100); // let shell print it
    k_sched_lock();
    for (;;) {
    }

    return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(node_cmds,
    SHELL_CMD_ARG(status, NULL, "show state", cmd_status, 1, 0),
    SHELL_CMD_ARG(period, NULL, "period <ms>, saved in flash", cmd_period, 2, 0),
    SHELL_CMD_ARG(ping, NULL, "send ping over link uart", cmd_ping, 1, 0),
    SHELL_CMD_ARG(remote, NULL, "remote <ms>, set period by link", cmd_remote, 2, 0),
    SHELL_CMD_ARG(hang, NULL, "test of watchdog", cmd_hang, 1, 0),
    SHELL_SUBCMD_SET_END
);
SHELL_CMD_REGISTER(node, &node_cmds, "sensor node", NULL);
