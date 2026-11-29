/*
 * The web server's command on the remote control's console (ADR-003): `net`, lwIP's heap and the pools a web
 * connection takes from, the event streams, and `net log on|off`. Handed to the console at start-up
 * (http_server_console_init()), so the console names no web server (ADR-006, gate 6).
 */
#include <stdio.h>
#include <string.h>

#include "chip_net.h"
#include "http_server.h"
#include "remote_control.h"


// The pools `net` reports: those every web connection takes from
static const struct {
    const char *name;
    chip_net_pool_id_t pool;
} remote_control_net_pools[] = {
    {"tcp_pcb", CHIP_NET_TCP_PCB},
    {"tcp_seg", CHIP_NET_TCP_SEG},
    {"pbuf", CHIP_NET_PBUF},
    {"pbuf_pool", CHIP_NET_PBUF_POOL},
};


static bool remote_control_net(const char *args, char *reply, size_t reply_size, remote_control_write_fn write,
                               void *write_ctx) {
    // `net log on|off`: each connection and request on the console, never stored
    if (args != NULL && strncmp(args, "log", 3) == 0) {
        const char *what = args + 3;
        while (*what == ' ') {
            what += 1;
        }
        bool on = strcmp(what, "on") == 0;
        if (!on && strcmp(what, "off") != 0) {
            snprintf(reply, reply_size, "@err usage net [log on|off]");
            return false;
        }
        http_server_log_requests(on);
        snprintf(reply, reply_size, "@ok net log %s", on ? "on" : "off");
        return true;
    }
    // lwIP's heap and pools (ADR-003, gate 1): in use now, the most ever in use, the size, and the allocations
    // that failed, as the chip's lwIP counts them (chip_net.h): one it does not count is said to be so
    chip_net_pool_t counts;
    size_t len;
    if (chip_net_pool(CHIP_NET_HEAP, &counts)) {
        len = snprintf(reply, reply_size, "@ok net heap_used=%u heap_max=%u heap_size=%u heap_err=%lu",
                       (unsigned) counts.used,
                       (unsigned) counts.max,
                       (unsigned) counts.size,
                       (unsigned long) counts.err);
    }
    else {
        len = snprintf(reply, reply_size, "@ok net heap=uncounted");
    }
    for (size_t idx = 0; idx < sizeof(remote_control_net_pools) / sizeof(remote_control_net_pools[0]); idx += 1) {
        const char *name = remote_control_net_pools[idx].name;
        if (len >= reply_size) {
            break;
        }
        if (!chip_net_pool(remote_control_net_pools[idx].pool, &counts)) {
            len += snprintf(reply + len, reply_size - len, " %s=uncounted", name);
            continue;
        }
        len += snprintf(reply + len, reply_size - len, " %s_used=%u %s_max=%u %s_size=%u %s_err=%lu",
                        name, (unsigned) counts.used,
                        name, (unsigned) counts.max,
                        name, (unsigned) counts.size,
                        name, (unsigned long) counts.err);
    }
    // The event streams (ADR-008, gate 2): open now, opened and refused since the start
    http_server_stats_t server;
    http_server_get_stats(&server);
    if (len < reply_size) {
        snprintf(reply + len, reply_size - len, " live=%u live_opened=%lu live_refused=%lu", server.slots_live,
                 (unsigned long) server.live_opened, (unsigned long) server.live_refused);
    }
    return true;
}


bool http_server_console_init(void) {
    return remote_control_register("net", remote_control_net);
}
