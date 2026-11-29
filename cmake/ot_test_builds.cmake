# The test builds' switches, one list for the Pico SDK's build (the root CMakeLists.txt) and ESP-IDF's
# (ot_idf_project.cmake), each a CMake option or value that adds a definition every module compiles with. Sets
# OT_TEST_DEFINITIONS. No release build sets one.

set(OT_TEST_DEFINITIONS "")

# A test build that faults ten seconds after start-up: -DRC_TEST_FAULT=1 asserts, 2 makes a hard fault
set(RC_TEST_FAULT "" CACHE STRING "Test build only: 1 asserts, 2 hard-faults ten seconds after start-up")
if (RC_TEST_FAULT)
    list(APPEND OT_TEST_DEFINITIONS RC_TEST_FAULT=${RC_TEST_FAULT})
endif()

# Each of these a switch, its definition RC_TEST_<NAME>=1:
#   WIFI_FIRST_JOIN_FAILS: the start skips its Wi-Fi join, as if the router were down (ADR-004): it joins again later;
#   RADIO_FAILS: the radio does not start (ADR-006, gate 10): the unit goes on without the network;
#   AP_PROBE: a probe build (ADR-008, gate 1): the start's join skipped, so the unit starts as its own access point;
#     the station joins only on the console's `wifi join`, and the access point is kept up when it does; `wifi scan`
#     lists networks;
#   LAYOUT_CHANGE: the stored LED record has another size (ADR-008, gate 2): on trial its settings read as a layout
#     that changed, held as the defaults; kept, the update says it reset them;
#   NO_CONFIRM: an image on trial never confirms itself (ADR-004): the unit goes back to the other slot;
#   HANG_AT_START: the image hangs at its first line (ADR-004, review Q5): only the boot's own watchdog, the RP2040
#     bootloader's or the RP2350 ROM's, ends its trial;
#   NO_AND_FXI: no A&D FX-i make (ADR-006, gate 9): a unit whose stored make is the A&D's starts with no scale read
#     in its place, and refuses a charge and a calibration;
#   EEPROM_ABSENT, I2C_HELD_LOW, RECORD_DAMAGED, SAVE_CUT, SCALE_MAKE_UNKNOWN: the settings' storage when it fails
#     (ADR-017, gate 1): the EEPROM looked for where no chip answers; its bus's data line held low; the charge's record
#     read with a byte wrong; a save of the powders cut after three pages of its place by a restart; a stored make of
#     scale that no make has, written at the start;
#   LOADS_BLANK: a unit updated from v1.21 (ADR-014): the loads' slot and the spare slot blank at the start, as on
#     such a unit, on a bench unit that has run a version with loads
set(OT_TEST_SWITCHES
    WIFI_FIRST_JOIN_FAILS "the start's Wi-Fi join is skipped"
    RADIO_FAILS "the radio's start skipped, as if it had failed"
    AP_PROBE "the access point kept up through the station's join, wifi join and scan"
    LAYOUT_CHANGE "the LEDs' stored record a word longer"
    NO_CONFIRM "an image on trial never confirms itself"
    HANG_AT_START "the image hangs before it starts anything"
    NO_AND_FXI "the A&D FX-i's make left out"
    EEPROM_ABSENT "(ADR-017, gate 1)"
    I2C_HELD_LOW "(ADR-017, gate 1)"
    RECORD_DAMAGED "(ADR-017, gate 1)"
    SAVE_CUT "(ADR-017, gate 1)"
    SCALE_MAKE_UNKNOWN "(ADR-017, gate 1)"
    LOADS_BLANK "the loads' slot and the spare made blank at the start (ADR-014)"
)
while (OT_TEST_SWITCHES)
    list(POP_FRONT OT_TEST_SWITCHES test_name test_about)
    option(RC_TEST_${test_name} "Test build only: ${test_about}" OFF)
    if (RC_TEST_${test_name})
        list(APPEND OT_TEST_DEFINITIONS RC_TEST_${test_name}=1)
    endif()
endwhile()
