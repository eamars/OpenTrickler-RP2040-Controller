ot_module(SRCS chip_esp32s3.c rtos_port_esp32s3.c absent_esp32s3.c
          PRIV_REQUIRES board esp_driver_usb_serial_jtag esp_hw_support esp_psram esp_system esp_timer freertos heap
                        platform spi_flash)
ot_fills(platform)      # the chip's side: the ESP32-S3's, on ESP-IDF (ADR-007)

# The start-up's own start of the scheduler, which ESP-IDF has started already (rtos_port_esp32s3.c)
target_link_libraries(${OT_MODULE_TARGET} INTERFACE "-Wl,--wrap=vTaskStartScheduler")
