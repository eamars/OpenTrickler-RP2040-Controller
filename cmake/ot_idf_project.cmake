# The ESP-IDF build of the tree (ADR-007, gate 2). The root CMakeLists.txt includes this file in place of the Pico SDK's
# build when idf.py runs it (ESP_PLATFORM), then calls project() itself, so one tree and one top file serve both:
#
#   idf.py -B build_esp32s3 build          (the board: -DOT_BOARD=<board>, esp32s3_pico by default)
#
# The board says what it carries (src/boards/<board>/board.cmake), as a Pico board does. Each module of its list is a
# component through a wrapper written here into the build folder (cmake/ot_module_idf.cmake says why), named for the
# module's folder as ESP-IDF names a component. The sdkconfig is the build folder's, made from the board's defaults.

set(OT_BOARD "esp32s3_pico" CACHE STRING "The ESP32 board: src/boards/<board>/board.cmake")
set(SRC_DIRECTORY "${CMAKE_SOURCE_DIR}/src")
set(SCRIPTS_DIRECTORY "${CMAKE_SOURCE_DIR}/scripts")
set(LVGL_DIRECTORY "${CMAKE_SOURCE_DIR}/library/lvgl")
# The Python idf.py runs, for the build's own scripts (the version, the portal, the fonts)
set(Python_EXECUTABLE "${PYTHON}")
# The build's type, which the version names (gen_version.py): a Debug build, as the bench's Pico builds are. ESP-IDF
# sets none, its optimisation being its sdkconfig's
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

if (NOT EXISTS "${SRC_DIRECTORY}/boards/${OT_BOARD}/board.cmake")
    message(FATAL_ERROR "No board ${OT_BOARD}: give -DOT_BOARD=<board> (src/boards/<board>/board.cmake)")
endif()

include("${CMAKE_SOURCE_DIR}/cmake/ot_module.cmake")
include("${CMAKE_SOURCE_DIR}/cmake/ot_test_builds.cmake")
include("${SRC_DIRECTORY}/boards/${OT_BOARD}/board.cmake")
ot_board_resolve("")

# Each module of the board's list as a component, through its wrapper, and LVGL as ours: its sources, our lv_conf.h,
# at -Os, as base.cmake builds it for the Pico
set(OT_IDF_COMPONENTS_DIR "${CMAKE_BINARY_DIR}/ot_components")
file(REMOVE_RECURSE "${OT_IDF_COMPONENTS_DIR}")
set(OT_IDF_COMPONENT_NAMES "")
foreach(module IN LISTS OT_BOARD_MODULES)
    get_filename_component(name "${module}" NAME)
    file(WRITE "${OT_IDF_COMPONENTS_DIR}/${name}/CMakeLists.txt"
"# Made by cmake/ot_idf_project.cmake: src/${module} as an ESP-IDF component (ADR-007, gate 2)
set(OT_FEATURES_CARRIED \"${OT_FEATURES_CARRIED}\")
include(\"${CMAKE_SOURCE_DIR}/cmake/ot_module_idf.cmake\")
include(\"${SRC_DIRECTORY}/${module}/CMakeLists.txt\")
")
    list(APPEND OT_IDF_COMPONENT_NAMES ${name})
endforeach()
file(WRITE "${OT_IDF_COMPONENTS_DIR}/lvgl/CMakeLists.txt"
"# Made by cmake/ot_idf_project.cmake: LVGL as base.cmake builds it for the Pico, configured by the view's lv_conf.h
file(GLOB_RECURSE lvgl_sources \"${LVGL_DIRECTORY}/src/*.c\")
idf_component_register(SRCS \${lvgl_sources}
                       INCLUDE_DIRS \"${LVGL_DIRECTORY}/include\" \"${LVGL_DIRECTORY}\"
                                    \"${SRC_DIRECTORY}/ui/view_12864/lv_conf\")
target_compile_definitions(\${COMPONENT_LIB} PUBLIC LV_CONF_INCLUDE_SIMPLE)
target_compile_options(\${COMPONENT_LIB} PRIVATE -Os -Wno-error)
")
list(APPEND OT_IDF_COMPONENT_NAMES lvgl)

set(EXTRA_COMPONENT_DIRS "${OT_IDF_COMPONENTS_DIR}" ${OT_BOARD_IDF_COMPONENT_DIRS})
set(COMPONENTS ${OT_IDF_COMPONENT_NAMES})
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
set(SDKCONFIG_DEFAULTS "${OT_BOARD_SDKCONFIG_DEFAULTS}")

# The version, as gen_version.py gives the Pico's (git describe): the image's own description carries it
execute_process(
    COMMAND "${Python_EXECUTABLE}" "${SCRIPTS_DIRECTORY}/gen_version.py" --version-string
    OUTPUT_VARIABLE PROJECT_VER
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)
message(STATUS "Version: ${PROJECT_VER}")
# The block version an update compares, as the Pico's metadata block carries it (src/boards/common/flash_layout.cmake):
# the image's own description of ours carries it (src/platform/esp32s3/update_slots_esp32s3.c). A test build may give
# its own (RC_TEST_BLOCK_VERSION, first;second)
execute_process(
    COMMAND "${Python_EXECUTABLE}" "${SCRIPTS_DIRECTORY}/gen_version.py" --block-version
    OUTPUT_VARIABLE OT_BLOCK_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)
if (RC_TEST_BLOCK_VERSION)
    set(OT_BLOCK_VERSION "${RC_TEST_BLOCK_VERSION}")
endif()
if (OT_BLOCK_VERSION)
    list(GET OT_BLOCK_VERSION 0 OT_BLOCK_VERSION_FIRST)
    list(GET OT_BLOCK_VERSION 1 OT_BLOCK_VERSION_SECOND)
    math(EXPR OT_BLOCK_VERSION_WORD "(${OT_BLOCK_VERSION_FIRST} << 16) | ${OT_BLOCK_VERSION_SECOND}" OUTPUT_FORMAT HEXADECIMAL)
    message(STATUS "Block version: ${OT_BLOCK_VERSION_FIRST}.${OT_BLOCK_VERSION_SECOND} (${OT_BLOCK_VERSION_WORD})")
else()
    message(WARNING "git gives no version: the image's block version is 0, and every update is refused")
endif()

include("$ENV{IDF_PATH}/tools/cmake/project.cmake")

# What every module compiles with, as the Pico's image gives its modules: the parts this build carries, its board's
# name, the test builds' switches
# The board's components of ESP-IDF's bootloader, built into it (board.cmake)
foreach(dir IN LISTS OT_BOARD_BOOTLOADER_COMPONENT_DIRS)
    idf_build_set_property(BOOTLOADER_EXTRA_COMPONENT_DIRS "${dir}" APPEND)
endforeach()
idf_build_set_property(COMPILE_DEFINITIONS "OT_BOARD_NAME=\"${OT_BOARD}\"" APPEND)
if (OT_BLOCK_VERSION_WORD)
    idf_build_set_property(COMPILE_DEFINITIONS "OT_BLOCK_VERSION=${OT_BLOCK_VERSION_WORD}u" APPEND)
endif()
foreach(definition IN LISTS OT_FEATURE_DEFINITIONS OT_TEST_DEFINITIONS)
    idf_build_set_property(COMPILE_DEFINITIONS "${definition}" APPEND)
endforeach()
# FreeRTOS's headers by their bare names (cmake/ot_module_idf.cmake), and our code's level: -O0, for debugging, as on
# the Pico, unless the board names a module's own (OT_MODULE_OPTIONS_<module>)
set(OT_IDF_FREERTOS_BARE "$ENV{IDF_PATH}/components/freertos/FreeRTOS-Kernel/include/freertos")
set(OT_IDF_MODULE_LEVEL -O0)

# The board's pin map, as a module names it (board)
add_library(ot_board INTERFACE)
add_library(ot::board ALIAS ot_board)
target_include_directories(ot_board INTERFACE "${OT_BOARD_INCLUDE_DIR}")

# project() is the root CMakeLists.txt's own call: ESP-IDF takes the project's folder from the file that makes it
