ot_module(SRCS chip_esp32s3.c rtos_port_esp32s3.c chip_gpio_esp32s3.c chip_i2c_esp32s3.c chip_spi_esp32s3.c
               chip_leds_esp32s3.c chip_serial_esp32s3.c step_pulses_esp32s3.c fault_handler_esp32s3.c
               chip_servo_esp32s3.c
               absent_esp32s3.c
          PRIV_REQUIRES board esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_driver_pcnt esp_driver_rmt esp_driver_spi esp_hal_pcnt
                        esp_driver_uart esp_driver_usb_serial_jtag esp_hw_support esp_psram esp_rom esp_system
                        esp_timer freertos heap log platform soc spi_flash)
ot_fills(platform)      # the chip's side: the ESP32-S3's, on ESP-IDF (ADR-007)

# The start-up's own start of the scheduler, which ESP-IDF has started already (rtos_port_esp32s3.c); and ESP-IDF's
# panic handler, so the motors stop first (fault_handler_esp32s3.c)
target_link_libraries(${OT_MODULE_TARGET} INTERFACE "-Wl,--wrap=vTaskStartScheduler" "-Wl,--wrap=esp_panic_handler")
