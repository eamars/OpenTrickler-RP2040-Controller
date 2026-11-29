# The Waveshare ESP32-S3-Pico in the controller's Pico socket, with the mini 12864 (ADR-007): the ESP32-S3R2, its quad
# PSRAM in the package, ESP-IDF's two slots. What a board carries is said here, as a Pico board's file says it; the
# ESP-IDF build reads it (cmake/ot_idf_project.cmake).

include(${SRC_DIRECTORY}/boards/common/base_modules.cmake)

# The base build, the chip's side of the platform the S3's
set(OT_BOARD_MODULES ${OT_BASE_MODULES})
list(REMOVE_ITEM OT_BOARD_MODULES platform/rp2)
list(APPEND OT_BOARD_MODULES platform/esp32s3)

# Its pin map (configuration.h), as the modules name it (board)
set(OT_BOARD_INCLUDE_DIR ${CMAKE_CURRENT_LIST_DIR}/include)
# ESP-IDF's settings for it, made into the build folder's sdkconfig: the PSRAM's kind, the flash, the console, and
# what the Pico's FreeRTOSConfig.h, lwipopts.h and mbedtls_config.h say for the Pico
set(OT_BOARD_SDKCONFIG_DEFAULTS ${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults)
# The components the S3's side of the platform brings in place of ESP-IDF's own (their README says why)
set(OT_BOARD_IDF_COMPONENT_DIRS ${SRC_DIRECTORY}/platform/esp32s3/components)
# ESP-IDF's bootloader's own components: the motors' pins taken in its first hook, and its watchdog's restart keeping
# RTC memory (ADR-007, gates 4 and 6)
set(OT_BOARD_BOOTLOADER_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/bootloader/ot_boot_hooks)

# Each module's optimisation: ours at -O0 (cmake/ot_idf_project.cmake), for debugging, as on the Pico, unless named
# here, as
#   set(OT_MODULE_OPTIONS_<module> -Os)
# None named today.
