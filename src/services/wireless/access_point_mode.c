#include <stdbool.h>
#include <stdint.h>

#include "chip_net.h"

#include "access_point_mode.h"
#include "wireless.h"


// The access point's key, every unit's the same, as v1.21's: a unit with no screen can be set up (ADR-021). The
// screen's Wi-Fi page and the set-up's code show it too
const char *access_point_mode_key(void) {
    return "opentrickler";
}


uint32_t access_point_mode_addresses_given(void) {
    return chip_net_hotspot_addresses_given();
}


// The hotspot, named as the unit, at ACCESS_POINT_MODE_ADDRESS, with its DHCP and DNS servers (chip_net.h)
bool access_point_mode_start(uint8_t channel) {
    return chip_net_hotspot_start(wireless_host_name(), access_point_mode_key(), channel, ACCESS_POINT_MODE_ADDRESS);
}


bool access_point_mode_stop(void) {
    chip_net_hotspot_stop();
    return true;
}
