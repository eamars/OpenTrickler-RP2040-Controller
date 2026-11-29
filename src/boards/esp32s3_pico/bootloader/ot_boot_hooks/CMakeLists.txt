# A component of ESP-IDF's bootloader, not of the firmware (ADR-007, gates 4 and 6), in its two hooks (boot_hooks.c):
# the motors' pins taken in the first, the boot's watchdog set to keep RTC memory in the second. The board's pin map is
# the firmware's own.
idf_component_register(SRCS boot_hooks.c
                       PRIV_INCLUDE_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../include
                       PRIV_REQUIRES esp_hal_wdt esp_hw_support esp_rom log soc)
