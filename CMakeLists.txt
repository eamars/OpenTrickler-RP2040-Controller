cmake_minimum_required(VERSION 3.25)

# An ESP-IDF build (ADR-007, gate 2): idf.py runs this file with ESP_PLATFORM set, and the project is ESP-IDF's, from
# the same modules (cmake/ot_idf_project.cmake). What follows is the Pico SDK's
if (ESP_PLATFORM)
    include(${CMAKE_CURRENT_LIST_DIR}/cmake/ot_idf_project.cmake)
    project(app)
    # One chip's side of the platform and one view in a build, none missing (ADR-006, gate 9: "one of")
    ot_check_places(platform view)
    # The full install (ADR-007, gate 6, U4): one file, written at 0 from the ROM's loader with the flash erased: the
    # bootloader, the partition table, the slots' data and the image in slot A, where ESP-IDF's flash_args puts them
    idf_component_get_property(esptool_py_cmd esptool_py ESPTOOLPY_CMD)
    add_custom_target(full_install ALL
        COMMAND ${esptool_py_cmd} merge-bin -o full_install.bin @flash_args
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        DEPENDS gen_project_binary bootloader
        COMMENT "The full install: full_install.bin"
        VERBATIM)
    return()
endif()

# Set project data
set(PROJECT_NAME "OpenTricklerController")
set(TARGET_NAME "app")

message("CMAKE_SOURCE_DIR: ${CMAKE_SOURCE_DIR}")

# Set env variable 'PICO_SDK_PATH' to the local Pico SDK
# Comment out the set() if you have a global copy of the
# SDK set and $PICO_SDK_PATH defined in your $PATH
set(ENV{PICO_SDK_PATH} "${CMAKE_SOURCE_DIR}/library/pico-sdk")
set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})

# The console (ADR-001): stdio over RTT, read through a debug probe. Never on UART0, the scale's port. Chosen here
# for every target, not on the image alone (pico_enable_stdio_rtt() and the like): the SDK's libraries give a target
# the headers of the console it chose, and a module is a target of its own (ADR-006)
set(PICO_STDIO_RTT 1)
set(PICO_STDIO_UART 0)
set(PICO_STDIO_USB 0)

# Include the Pico SDK
include(${PICO_SDK_PATH}/pico_sdk_init.cmake)

# Name the project
project(${PROJECT_NAME}
        LANGUAGES C CXX ASM
        DESCRIPTION "Firmware for OpenTrickler Controller"
)

# Initialise the Pico SDK
pico_sdk_init()

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Set flags and directory variables
set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -O0 -DDEBUG")
set(SRC_DIRECTORY "${CMAKE_SOURCE_DIR}/src")
set(FREERTOS_SRC_DIRECTORY "${CMAKE_SOURCE_DIR}/library/FreeRTOS-Kernel")
set(LVGL_DIRECTORY "${CMAKE_SOURCE_DIR}/library/lvgl")
set(SCRIPTS_DIRECTORY "${CMAKE_SOURCE_DIR}/scripts")
set(PICO_BOARD_HEADER_DIRS "${CMAKE_SOURCE_DIR}/src/boards/common")

# Append compiler flags
SET(CMAKE_C_FLAGS  "${CMAKE_C_FLAGS} -fdata-sections -ffunction-sections -Wall")
SET(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -fdata-sections -ffunction-sections -Wall")
# SET(CMAKE_EXE_LINKER_FLAGS  "${CMAKE_EXE_LINKER_FLAGS} -Wl,--gc-sections")


# Python makes the version, the pages and the fonts
find_package(Python COMPONENTS Interpreter REQUIRED)

# The image
add_executable("${TARGET_NAME}")

# Our own code is modules (ADR-006): src/<layer>/<module>/, each built on its own by its CMakeLists.txt, which names
# what it needs. The board says which modules its build carries, links the third-party code into the image and
# gives it to the modules by name
include(${CMAKE_SOURCE_DIR}/cmake/ot_module.cmake)
if (NOT EXISTS ${SRC_DIRECTORY}/boards/${PICO_BOARD}/board.cmake)
    message(FATAL_ERROR "No board ${PICO_BOARD}: give -DPICO_BOARD=pico_w or pico2_w (src/boards/<board>/board.cmake)")
endif()
include(${SRC_DIRECTORY}/boards/${PICO_BOARD}/board.cmake)
# What a build carries (ADR-008, gate 2; ADR-005's feature table): a part is in the build or out of it, never built a
# second way, and the unit reports each by name (the index's `features`), made from the board's list (ADR-006, gate 9)
ot_board_resolve("${TARGET_NAME}")
# The board's name, by its folder: what an update's image must say it is built for (ADR-007, gate 2)
target_compile_definitions("${TARGET_NAME}" PRIVATE OT_BOARD_NAME="${PICO_BOARD}")
ot_image_settings("${TARGET_NAME}")
foreach(module IN LISTS OT_BOARD_MODULES)
    add_subdirectory(${SRC_DIRECTORY}/${module})
endforeach()
# One chip's side of the platform and one view in a build, none missing (ADR-006, gate 9: "one of")
ot_check_places(platform view)
ot_link_modules("${TARGET_NAME}")

target_link_options("${TARGET_NAME}" PUBLIC -Wl,--gc-sections -Wl,--print-memory-usage)

# The console (ADR-001) is chosen above, before the SDK starts: stdio over RTT
target_compile_definitions("${TARGET_NAME}" PRIVATE
    # A failed assert() enters the USB loader in place of a breakpoint; that resets PIO, so the steps stop
    PICO_ENTER_USB_BOOT_ON_EXIT=1
    # RTT buffers: out large enough for a snap's lines, in for a whole command line (SEGGER's are 1 KB and 16 B)
    BUFFER_SIZE_UP=2048
    BUFFER_SIZE_DOWN=256
)

# The test builds' switches, shared with the ESP-IDF build (cmake/ot_test_builds.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/ot_test_builds.cmake)
if (OT_TEST_DEFINITIONS)
    target_compile_definitions("${TARGET_NAME}" PRIVATE ${OT_TEST_DEFINITIONS})
endif()
# set( CMAKE_VERBOSE_MAKEFILE on )

# The flash layout and the image's metadata block (ADR-004)
include(${SRC_DIRECTORY}/boards/common/flash_layout.cmake)

# Generate extra outputs
pico_add_extra_outputs("${TARGET_NAME}")
