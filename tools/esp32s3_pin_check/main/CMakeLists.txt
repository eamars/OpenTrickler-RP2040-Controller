idf_component_register(SRCS "pin_check.c"
                       PRIV_REQUIRES esp_driver_gpio esp_psram spi_flash esp_hw_support esp_timer heap)
