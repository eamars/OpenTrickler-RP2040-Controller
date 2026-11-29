# A component of ESP-IDF's bootloader, not of the firmware (ADR-007, gate 4): the motors' pins taken in its first hook
# (motor_pins.c). The board's pin map is the firmware's own.
idf_component_register(SRCS motor_pins.c
                       PRIV_INCLUDE_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../include
                       PRIV_REQUIRES esp_rom log soc)
