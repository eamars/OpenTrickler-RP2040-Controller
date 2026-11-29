/*
 * The network on the ESP32-S3 (chip_net.h; ADR-007, gate 5): ESP-IDF's Wi-Fi, its netif and its events, the station
 * and the hotspot side by side when both are up; the hotspot's DHCP server ESP-IDF's, its DNS server ours, on a
 * socket; the unit announced by lwIP's own mDNS responder, the RP chips' too, compiled here from ESP-IDF's copy of
 * lwIP (CMakeLists.txt); and the module's own LED.
 *
 * The Wi-Fi's settings are kept in RAM (ADR-007, E5): the EEPROM is the one store, and the settings follow the
 * controller board. NVS holds only what the radio keeps of its own calibration.
 */
#include "chip_net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "configuration.h"
#include "dhcpserver/dhcpserver.h"
#include "driver/spi_master.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/apps/mdns.h"
#include "lwip/priv/tcpip_priv.h"     // tcpip_api_call(): a call run in lwIP's own task, waited for
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "nvs_flash.h"

#define NET_GOT_IP BIT0             // the station has its address
#define NET_JOIN_ENDED BIT1         // a join ended without one: its reason in net_reason
#define NET_SERVICES_MOST 4
#define NET_DNS_PORT 53
#define NET_DNS_MESSAGE_MOST 512

static esp_netif_t *net_station;
static esp_netif_t *net_hotspot;
static EventGroupHandle_t net_events;
static volatile uint8_t net_reason;
static volatile bool net_joined;
static volatile bool net_scanning;
static volatile uint32_t net_given;
static chip_net_heard_fn net_heard;
static bool net_station_on;
static bool net_hotspot_on;


// --- The radio's mode, from what is up

static void net_mode(void) {
    wifi_mode_t mode = net_station_on && net_hotspot_on ? WIFI_MODE_APSTA
                       : net_hotspot_on                 ? WIFI_MODE_AP
                       : net_station_on                 ? WIFI_MODE_STA
                                                        : WIFI_MODE_NULL;
    esp_wifi_set_mode(mode);
}


static chip_net_security_t net_security(wifi_auth_mode_t mode) {
    switch (mode) {
        case WIFI_AUTH_WPA_PSK: return CHIP_NET_WPA_TKIP;
        case WIFI_AUTH_WPA_WPA2_PSK: return CHIP_NET_WPA2_MIXED;
        case WIFI_AUTH_WPA2_PSK:
        case WIFI_AUTH_WPA2_WPA3_PSK:
        case WIFI_AUTH_WPA3_PSK: return CHIP_NET_WPA2_AES;
        default: return CHIP_NET_OPEN;
    }
}


// A scan's records handed over, one by one, from the event loop's task
static void net_scan_done(void) {
    uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);
    wifi_ap_record_t *records = count > 0 ? calloc(count, sizeof(wifi_ap_record_t)) : NULL;
    if (records != NULL && esp_wifi_scan_get_ap_records(&count, records) == ESP_OK && net_heard != NULL) {
        for (uint16_t idx = 0; idx < count; idx += 1) {
            wifi_ap_record_t *record = &records[idx];
            wifi_auth_mode_t mode = record->authmode;
            chip_net_heard_t heard = {
                .ssid = record->ssid,
                .ssid_len = (uint8_t) strnlen((const char *) record->ssid, sizeof(record->ssid)),
                .rssi = record->rssi,
                .channel = record->primary,
                .security = net_security(mode),
                .joinable = mode == WIFI_AUTH_OPEN || mode == WIFI_AUTH_WPA_PSK || mode == WIFI_AUTH_WPA2_PSK ||
                            mode == WIFI_AUTH_WPA_WPA2_PSK || mode == WIFI_AUTH_WPA2_WPA3_PSK ||
                            mode == WIFI_AUTH_WPA3_PSK,
            };
            memcpy(heard.bssid, record->bssid, sizeof(heard.bssid));
            net_heard(&heard);
        }
    }
    else {
        esp_wifi_clear_ap_list();
    }
    free(records);
    net_scanning = false;
}


static void net_on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void) arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        net_joined = false;
        net_reason = ((wifi_event_sta_disconnected_t *) data)->reason;
        xEventGroupSetBits(net_events, NET_JOIN_ENDED);
    }
    else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        net_scan_done();
    }
    else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        net_joined = true;
        xEventGroupSetBits(net_events, NET_GOT_IP);
    }
    else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        net_joined = false;
    }
    else if (base == IP_EVENT && id == IP_EVENT_ASSIGNED_IP_TO_CLIENT) {
        net_given += 1;
    }
}


bool chip_net_start(void) {
    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();      // the radio's calibration alone is kept there: it measures again
        nvs = nvs_flash_init();
    }
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    net_events = xEventGroupCreate();
    if (nvs != ESP_OK || net_events == NULL || esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK) {
        printf("ESP32-S3: the network's stack did not start\n");
        return false;
    }
    net_station = esp_netif_create_default_wifi_sta();
    net_hotspot = esp_netif_create_default_wifi_ap();
    if (net_station == NULL || net_hotspot == NULL || esp_wifi_init(&config) != ESP_OK ||
        esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) {
        printf("ESP32-S3: the radio did not start\n");
        return false;
    }
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, net_on_event, NULL);
    esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, net_on_event, NULL);
    esp_wifi_set_mode(WIFI_MODE_NULL);
    if (esp_wifi_start() != ESP_OK) {
        return false;
    }
    // No power save: ESP-IDF's default wakes the station at each beacon (100 ms), and a web reply waits for it
    esp_wifi_set_ps(WIFI_PS_NONE);
    return true;
}


void chip_net_station_up(const char *host_name) {
    if (net_station_on) {
        return;
    }
    // The name DHCP tells, set before the interface asks for an address
    esp_netif_set_hostname(net_station, host_name);
    net_station_on = true;
    net_mode();
}


static wifi_auth_mode_t net_threshold(chip_net_security_t security) {
    switch (security) {
        case CHIP_NET_WPA_TKIP:
        case CHIP_NET_WPA2_MIXED: return WIFI_AUTH_WPA_PSK;
        case CHIP_NET_WPA2_AES: return WIFI_AUTH_WPA2_PSK;
        case CHIP_NET_OPEN:
        default: return WIFI_AUTH_OPEN;
    }
}


chip_net_join_t chip_net_join(const char *ssid, const char *key, chip_net_security_t security, const uint8_t *bssid,
                              uint32_t timeout_ms) {
    wifi_config_t config = {0};
    strncpy((char *) config.sta.ssid, ssid, sizeof(config.sta.ssid));
    if (key != NULL) {
        strncpy((char *) config.sta.password, key, sizeof(config.sta.password));
    }
    config.sta.threshold.authmode = net_threshold(security);
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    config.sta.failure_retry_cnt = 1;
    config.sta.pmf_cfg.capable = true;
    if (bssid != NULL) {
        config.sta.bssid_set = true;
        memcpy(config.sta.bssid, bssid, sizeof(config.sta.bssid));
    }
    if (!net_station_on) {
        net_station_on = true;
        net_mode();
    }
    if (net_joined) {
        esp_wifi_disconnect();
    }
    xEventGroupClearBits(net_events, NET_GOT_IP | NET_JOIN_ENDED);
    if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK || esp_wifi_connect() != ESP_OK) {
        return CHIP_NET_JOIN_FAILED;
    }
    // Joined once it has its address, as the RP chips' link is up; ended by the radio's reason, or by the time
    EventBits_t bits = xEventGroupWaitBits(net_events, NET_GOT_IP | NET_JOIN_ENDED, pdTRUE, pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    if ((bits & NET_GOT_IP) != 0) {
        return CHIP_NET_JOINED;
    }
    if ((bits & NET_JOIN_ENDED) == 0) {
        esp_wifi_disconnect();
        return CHIP_NET_NOT_FOUND;
    }
    // The radio's own reason, which the interface's three kinds of failure lose
    printf("ESP32-S3: the join of %s ended, the radio's reason %u\n", ssid, (unsigned) net_reason);
    switch (net_reason) {
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_MIC_FAILURE:
        case WIFI_REASON_802_1X_AUTH_FAILED:
            return CHIP_NET_WRONG_KEY;
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
            return CHIP_NET_NOT_FOUND;
        default:
            return CHIP_NET_JOIN_FAILED;
    }
}


bool chip_net_leave(void) {
    return esp_wifi_disconnect() == ESP_OK;
}


bool chip_net_joined(void) {
    return net_joined;
}


static bool net_address(esp_netif_t *netif, char *buf, size_t len) {
    esp_netif_ip_info_t info;
    if (netif == NULL || esp_netif_get_ip_info(netif, &info) != ESP_OK || info.ip.addr == 0) {
        return false;
    }
    return esp_ip4addr_ntoa(&info.ip, buf, (int) len) != NULL;
}


bool chip_net_station_address(char *buf, size_t len) {
    return net_joined && net_address(net_station, buf, len);
}


bool chip_net_hotspot_address(char *buf, size_t len) {
    return net_hotspot_on && net_address(net_hotspot, buf, len);
}


bool chip_net_rssi(int32_t *rssi) {
    wifi_ap_record_t record;
    if (esp_wifi_sta_get_ap_info(&record) != ESP_OK) {
        return false;
    }
    *rssi = record.rssi;
    return true;
}


bool chip_net_scan_start(chip_net_heard_fn heard) {
    // A scan is the station's: with the hotspot alone, the station's side comes up beside it, unjoined
    if (!net_station_on) {
        net_station_on = true;
        net_mode();
    }
    net_heard = heard;
    net_scanning = true;
    esp_err_t err = esp_wifi_scan_start(NULL, false);
    if (err != ESP_OK) {
        net_scanning = false;
        printf("Wi-Fi: a scan did not start (%d)\n", err);
    }
    return err == ESP_OK;
}


bool chip_net_scanning(void) {
    return net_scanning;
}


// --- The hotspot's DNS server: every question answered with the hotspot's own address, as the RP chips' does. Its
// task and socket stay once started (lwIP cannot shut a UDP socket down to wake its reader); it answers only while the
// hotspot is up

static int net_dns_socket = -1;
static volatile uint32_t net_dns_address;       // network order
static volatile bool net_dns_answering;

static void net_dns_task(void *arg) {
    (void) arg;
    uint8_t message[NET_DNS_MESSAGE_MOST];
    while (true) {
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        int len = lwip_recvfrom(net_dns_socket, message, sizeof(message) - 16, 0, (struct sockaddr *) &from,
                                &from_len);
        // A standard query with a question, its name's labels within the message
        if (!net_dns_answering || len < 12 || (message[2] & 0x80) != 0 || (message[2] & 0x78) != 0 ||
            (message[4] == 0 && message[5] == 0)) {
            continue;
        }
        int at = 12;
        while (at < len && message[at] != 0) {
            if (message[at] > 63) {
                at = len;
                break;
            }
            at += message[at] + 1;
        }
        at += 1 + 4;    // the name's end, its type and its class
        if (at > len || at - 12 > 255 + 5) {
            continue;
        }
        static const uint8_t answer[] = {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4};   // A, IN, 60 s, 4 bytes
        uint32_t address = net_dns_address;
        memcpy(message + at, answer, sizeof(answer));
        memcpy(message + at + sizeof(answer), &address, 4);
        message[2] = 0x84;      // a response, authoritative
        message[3] = 0x80;      // recursion available
        message[4] = 0;
        message[5] = 1;         // one question
        message[6] = 0;
        message[7] = 1;         // one answer
        memset(message + 8, 0, 4);
        lwip_sendto(net_dns_socket, message, at + sizeof(answer) + 4, 0, (struct sockaddr *) &from, from_len);
    }
}


static void net_dns_start(uint32_t address) {
    net_dns_address = address;
    net_dns_answering = true;
    if (net_dns_socket >= 0) {
        return;
    }
    int fd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = PP_HTONS(NET_DNS_PORT), .sin_addr.s_addr = INADDR_ANY};
    if (fd < 0 || lwip_bind(fd, (struct sockaddr *) &at, sizeof(at)) != 0) {
        printf("ESP32-S3: the hotspot's DNS server did not start\n");
        if (fd >= 0) {
            lwip_close(fd);
        }
        return;
    }
    net_dns_socket = fd;
    if (xTaskCreate(net_dns_task, "DNS", 3072, NULL, 3, NULL) != pdPASS) {
        printf("ESP32-S3: the hotspot's DNS server did not start\n");
    }
}


static void net_dns_stop(void) {
    net_dns_answering = false;
}


bool chip_net_hotspot_start(const char *name, const char *key, uint8_t channel, const char *address) {
    esp_netif_ip_info_t ip = {0};
    if (esp_netif_str_to_ip4(address, &ip.ip) != ESP_OK) {
        return false;
    }
    ip.gw = ip.ip;
    ip.netmask.addr = esp_netif_htonl(0xffffff00u);

    net_hotspot_on = true;
    net_mode();
    wifi_config_t config = {0};
    strncpy((char *) config.ap.ssid, name, sizeof(config.ap.ssid));
    config.ap.ssid_len = (uint8_t) strnlen(name, sizeof(config.ap.ssid));
    strncpy((char *) config.ap.password, key, sizeof(config.ap.password));
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.max_connection = 4;
    uint8_t now = 1;
    wifi_second_chan_t second;
    if (channel == 0) {
        esp_wifi_get_channel(&now, &second);
    }
    config.ap.channel = channel != 0 ? channel : now;
    if (esp_wifi_set_config(WIFI_IF_AP, &config) != ESP_OK) {
        printf("ESP32-S3: the hotspot's settings were refused\n");
        return false;
    }

    // Its address, and the DHCP server's leases about it, offering the hotspot itself as the DNS server
    esp_netif_dhcps_stop(net_hotspot);
    esp_netif_set_ip_info(net_hotspot, &ip);
    dhcps_offer_t offer = OFFER_DNS;
    esp_netif_dhcps_option(net_hotspot, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
    esp_netif_dns_info_t dns = {.ip.u_addr.ip4 = ip.ip, .ip.type = ESP_IPADDR_TYPE_V4};
    esp_netif_set_dns_info(net_hotspot, ESP_NETIF_DNS_MAIN, &dns);
    esp_netif_dhcps_start(net_hotspot);
    net_dns_start(ip.ip.addr);
    return true;
}


void chip_net_hotspot_stop(void) {
    net_dns_stop();
    net_hotspot_on = false;
    net_mode();
}


uint32_t chip_net_hotspot_addresses_given(void) {
    return net_given;
}


// --- mDNS: lwIP's responder on the station's interface, under lwIP's own task

static const char *net_host_name;
static const chip_net_service_t *net_services;
static size_t net_service_count;
static const char *const *net_txt;
static size_t net_txt_count;

static void net_service_txt(struct mdns_service *service, void *userdata) {
    (void) userdata;
    for (size_t idx = 0; idx < net_txt_count; idx += 1) {
        size_t len = strlen(net_txt[idx]);
        if (len == 0 || len > 255 || mdns_resp_add_service_txtitem(service, net_txt[idx], (u8_t) len) != ERR_OK) {
            printf("mdns add service txt failed\n");
            return;
        }
    }
}


static err_t net_announce_in_lwip(struct tcpip_api_call_data *call) {
    (void) call;
    struct netif *station = esp_netif_get_netif_impl(net_station);
    if (station == NULL) {
        return ERR_IF;
    }
    mdns_resp_init();
    err_t err = mdns_resp_add_netif(station, net_host_name);
    for (size_t idx = 0; idx < net_service_count && idx < NET_SERVICES_MOST; idx += 1) {
        mdns_resp_add_service(station, net_services[idx].instance, net_services[idx].type, DNSSD_PROTO_TCP,
                              net_services[idx].port, net_service_txt, NULL);
    }
    return err;
}


void chip_net_announce(const char *host_name, const chip_net_service_t *services, size_t service_count,
                       const char *const *txt, size_t txt_count) {
    net_host_name = host_name;
    net_services = services;
    net_service_count = service_count;
    net_txt = txt;
    net_txt_count = txt_count;
    struct tcpip_api_call_data call;
    if (tcpip_api_call(net_announce_in_lwip, &call) != ERR_OK) {
        printf("ESP32-S3: mDNS did not start\n");
    }
}


// --- The module's own LED, in the Pico W's radio LED's place: a WS2812 on its pin, sent by SPI3, a WS2812's bit as
// three of SPI's at 2.5 MHz (a 1 high 800 ns and low 400, a 0 high 400 and low 800). On: a dim green

static spi_device_handle_t net_led;

void chip_net_led(bool on) {
    if (net_led == NULL) {
        spi_bus_config_t bus = {.mosi_io_num = MODULE_LED_PIN, .miso_io_num = -1, .sclk_io_num = -1,
                                .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 16};
        spi_device_interface_config_t device = {.mode = 0, .clock_speed_hz = 2500000, .spics_io_num = -1,
                                                .queue_size = 1};
        // The S3's SPI3, ESP-IDF's SPI3_HOST (its hosts are numbered one lower). Tried once: a failure says so once
        static bool tried;
        if (tried) {
            return;
        }
        tried = true;
        if (spi_bus_initialize((spi_host_device_t) (MODULE_LED_SPI - 1), &bus, SPI_DMA_DISABLED) != ESP_OK ||
            spi_bus_add_device((spi_host_device_t) (MODULE_LED_SPI - 1), &device, &net_led) != ESP_OK) {
            net_led = NULL;
            printf("ESP32-S3: the module's LED did not open\n");
            return;
        }
    }
    // Red, green, blue in that order, as the 12864's LEDs take them: green first showed red (the owner's eye, gate 5)
    uint32_t grb = on ? 0x002000u : 0u;
    uint8_t bits[10] = {0};     // a low byte first, then the LED's 24 bits as 72
    unsigned int at = 8;
    for (int bit = 23; bit >= 0; bit -= 1) {
        unsigned int pattern = (grb >> bit) & 1u ? 6u : 4u;     // 110 or 100
        for (int piece = 2; piece >= 0; piece -= 1) {
            if ((pattern >> piece) & 1u) {
                bits[at / 8] |= (uint8_t) (0x80u >> (at % 8));
            }
            at += 1;
        }
    }
    spi_transaction_t send = {.length = at, .tx_buffer = bits};
    spi_device_polling_transmit(net_led, &send);
}
