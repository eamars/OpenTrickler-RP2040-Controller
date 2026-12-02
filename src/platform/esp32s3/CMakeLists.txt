ot_module(SRCS chip_esp32s3.c rtos_port_esp32s3.c chip_gpio_esp32s3.c chip_i2c_esp32s3.c chip_spi_esp32s3.c
               chip_leds_esp32s3.c chip_serial_esp32s3.c step_pulses_esp32s3.c fault_handler_esp32s3.c
               chip_servo_esp32s3.c chip_net_esp32s3.c update_slots_esp32s3.c
          PRIV_REQUIRES app_update board bootloader_support esp_app_format esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_driver_pcnt esp_driver_rmt esp_driver_spi esp_hal_pcnt esp_hal_wdt esp_partition
                        esp_driver_uart esp_driver_usb_serial_jtag esp_event esp_hw_support esp_netif esp_psram esp_rom
                        esp_system esp_timer esp_wifi freertos heap log lwip nvs_flash platform soc spi_flash)
ot_fills(platform)      # the chip's side: the ESP32-S3's, on ESP-IDF (ADR-007)

# The start-up's own start of the scheduler, which ESP-IDF has started already (rtos_port_esp32s3.c); and ESP-IDF's
# panic handler, so the motors stop first (fault_handler_esp32s3.c)
target_link_libraries(${OT_MODULE_TARGET} INTERFACE "-Wl,--wrap=vTaskStartScheduler" "-Wl,--wrap=esp_panic_handler")
# The image's description of ours and the update's note (update_slots_esp32s3.c), roots of the link: an image whose
# code never reaches them (a test build that hangs at its start) lost the description, ESP-IDF placing its section
# with no KEEP, and put ESP-IDF's own RTC data where the note lies
target_link_libraries(${OT_MODULE_TARGET} INTERFACE "-Wl,-u,slots_desc" "-Wl,-u,update_slots_note")

# lwIP's own mDNS responder, the RP chips' too (chip_net_esp32s3.c), from ESP-IDF's copy of lwIP, which does not build
# it: its options the Pico's lwipopts.h gives it. ESP-IDF's lwIP keeps a client's data on each interface for it
# (sdkconfig: CONFIG_LWIP_NUM_NETIF_CLIENT_DATA)
set(OT_IDF_MDNS $ENV{IDF_PATH}/components/lwip/lwip/src/apps/mdns)
target_sources(${OT_MODULE_TARGET} PRIVATE ${OT_IDF_MDNS}/mdns.c ${OT_IDF_MDNS}/mdns_domain.c ${OT_IDF_MDNS}/mdns_out.c)
# At -Os, as the Pico builds lwIP (ADR-009): third-party code, not ours to step through; at our -O0 it ran in lwIP's
# task past its stack (ADR-007, gate 6)
set_source_files_properties(${OT_IDF_MDNS}/mdns.c ${OT_IDF_MDNS}/mdns_domain.c ${OT_IDF_MDNS}/mdns_out.c
                            PROPERTIES COMPILE_OPTIONS -Os)
target_compile_definitions(${OT_MODULE_TARGET} PRIVATE LWIP_MDNS_RESPONDER=1 MDNS_MAX_SERVICES=2
                           MDNS_RESP_USENETIF_EXTCALLBACK=1)
