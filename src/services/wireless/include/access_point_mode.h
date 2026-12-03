#ifndef ACCESS_POINT_MODE_H_
#define ACCESS_POINT_MODE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


uint8_t access_point_mode_menu();

// The hotspot on its channel (0: the radio's), and its end, its DHCP and DNS servers with it
bool access_point_mode_start(uint8_t channel);
bool access_point_mode_stop(void);
// The access point's key, `opentrickler` on every unit (ADR-021), as the screen's Wi-Fi page shows it
const char *access_point_mode_key(void);
// The addresses its DHCP server has given since the unit started: it rises when a phone joins (the set-up's code)
uint32_t access_point_mode_addresses_given(void);
// Its own address, as a person types it (access_point_mode_start gives the interface the same)
#define ACCESS_POINT_MODE_ADDRESS "192.168.4.1"

#ifdef __cplusplus
}
#endif

#endif  // ACCESS_POINT_MODE_H_