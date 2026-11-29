# The firmware's modules under ESP-IDF (ADR-007, gate 2): the same build file in each module's folder, its one call
#
#   ot_module(SRCS ... INCLUDE_DIRS ... PRIV_INCLUDE_DIRS ... REQUIRES ... PRIV_REQUIRES ...)
#
# passed on to idf_component_register, whose arguments ADR-006 made it take. The Pico SDK's branch is ot_module.cmake,
# the PC's tests/host/CMakeLists.txt.
#
# ESP-IDF reads each component's build file twice: first in a script of its own that gathers what each requires
# (tools/cmake/scripts/component_get_requirements.cmake), where only its own calls exist, then as the build. So each
# module is a component through a wrapper the project writes into its build folder (ot_idf_project.cmake), which
# includes this file and then the module's own build file, in both passes. ot_module is a macro: the first pass's
# idf_component_register returns from the module's file at once, as it would from a component's own.
#
# What differs from a component written for ESP-IDF, each said where it is done:
#   - a module's paths are its own folder's, not the wrapper's: made absolute;
#   - three names a module may require are ours, not components: what the build makes (version, features) and the
#     board's pin map (board). They are taken out of the requirements and linked as the targets the project makes;
#   - FreeRTOS's headers by their bare names (<FreeRTOS.h>), as the Pico SDK's port gives them, where ESP-IDF gives
#     them as <freertos/FreeRTOS.h>: the kernel's own folder added to a module that requires freertos;
#   - every module linked whole, as on the Pico: a file linked only for its place would be dropped with no error;
#   - our code at the board's level (-O0 unless its board names one, as on the Pico), its warnings not made errors
#     (ESP-IDF makes -Wall's errors; the Pico's build prints them).

set(OT_IDF_OWN_NAMES version features board)

macro(ot_module)
    cmake_parse_arguments(_ot "" "" "SRCS;INCLUDE_DIRS;PRIV_INCLUDE_DIRS;REQUIRES;PRIV_REQUIRES" ${ARGN})
    if (_ot_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "ot_module: not an argument of idf_component_register: ${_ot_UNPARSED_ARGUMENTS}")
    endif()
    if ("rp2_sdk" IN_LIST _ot_REQUIRES OR "rp2_sdk" IN_LIST _ot_PRIV_REQUIRES)
        message(FATAL_ERROR "ot_module: ${CMAKE_CURRENT_LIST_DIR} requires the Pico SDK (rp2_sdk), which no ESP-IDF "
                            "build has")
    endif()

    # Paths as the module's own folder has them
    set(_ot_srcs "")
    foreach(_ot_item IN LISTS _ot_SRCS)
        list(APPEND _ot_srcs "${CMAKE_CURRENT_LIST_DIR}/${_ot_item}")
    endforeach()
    set(_ot_includes "")
    foreach(_ot_item IN LISTS _ot_INCLUDE_DIRS)
        list(APPEND _ot_includes "${CMAKE_CURRENT_LIST_DIR}/${_ot_item}")
    endforeach()
    set(_ot_priv_includes "")
    foreach(_ot_item IN LISTS _ot_PRIV_INCLUDE_DIRS)
        list(APPEND _ot_priv_includes "${CMAKE_CURRENT_LIST_DIR}/${_ot_item}")
    endforeach()

    # Our own names out of the requirements, kept to be linked after the call
    set(_ot_own_public "")
    set(_ot_own_private "")
    foreach(_ot_name IN LISTS OT_IDF_OWN_NAMES)
        if (_ot_name IN_LIST _ot_REQUIRES)
            list(REMOVE_ITEM _ot_REQUIRES ${_ot_name})
            list(APPEND _ot_own_public ot::${_ot_name})
        endif()
        if (_ot_name IN_LIST _ot_PRIV_REQUIRES)
            list(REMOVE_ITEM _ot_PRIV_REQUIRES ${_ot_name})
            list(APPEND _ot_own_private ot::${_ot_name})
        endif()
    endforeach()

    idf_component_register(SRCS ${_ot_srcs}
                           INCLUDE_DIRS ${_ot_includes}
                           PRIV_INCLUDE_DIRS ${_ot_priv_includes}
                           REQUIRES ${_ot_REQUIRES}
                           PRIV_REQUIRES ${_ot_PRIV_REQUIRES}
                           WHOLE_ARCHIVE)

    # The build's pass only from here: the first pass returned in the call above
    get_filename_component(_ot_name "${CMAKE_CURRENT_LIST_DIR}" NAME)
    if (_ot_srcs)
        set(_ot_public PUBLIC)
        set(_ot_private PRIVATE)
    else()
        set(_ot_public INTERFACE)
        set(_ot_private INTERFACE)
    endif()
    if (_ot_own_public)
        target_link_libraries(${COMPONENT_LIB} ${_ot_public} ${_ot_own_public})
    endif()
    if (_ot_own_private)
        target_link_libraries(${COMPONENT_LIB} ${_ot_private} ${_ot_own_private})
    endif()
    if ("freertos" IN_LIST _ot_REQUIRES)
        target_include_directories(${COMPONENT_LIB} ${_ot_public} "${OT_IDF_FREERTOS_BARE}")
    elseif ("freertos" IN_LIST _ot_PRIV_REQUIRES)
        target_include_directories(${COMPONENT_LIB} ${_ot_private} "${OT_IDF_FREERTOS_BARE}")
    endif()
    if (_ot_srcs)
        if (DEFINED OT_MODULE_OPTIONS_${_ot_name})
            target_compile_options(${COMPONENT_LIB} PRIVATE ${OT_MODULE_OPTIONS_${_ot_name}} -Wno-error)
        else()
            target_compile_options(${COMPONENT_LIB} PRIVATE ${OT_IDF_MODULE_LEVEL} -Wno-error)
        endif()
    endif()
    # The module's target, for what its build file says of it after the call
    set(OT_MODULE_TARGET ${COMPONENT_LIB})
endmacro()

# A place only one module of a build can fill (ADR-006, gate 9), as ot_module.cmake has it
function(ot_fills place)
    get_filename_component(name "${CMAKE_CURRENT_LIST_DIR}" NAME)
    set_property(GLOBAL APPEND PROPERTY OT_PLACE_${place} ${name})
endfunction()
