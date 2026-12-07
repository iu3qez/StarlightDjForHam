cmake_minimum_required(VERSION 3.20)

# Two builds from one project:
#   target: cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
#   host:   cmake -S . -B build-host -DSTARLIGHT_HOST_TESTS=ON
option(STARLIGHT_HOST_TESTS "Build firmware/lib and the Unity tests with the native compiler" OFF)

project(starlight C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
# compile_commands.json for clangd and other editor tooling.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(FW_DIR    ${CMAKE_CURRENT_SOURCE_DIR}/firmware)
set(THIRD_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

# Hardware-independent modules (KTD3). Built into both the target and the host tests.
file(GLOB FW_LIB_SOURCES CONFIGURE_DEPENDS ${FW_DIR}/lib/*.c)

# ---------------------------------------------------------------------------
# Generated firmware control table (KTD10, U2)
#
# profiles.toml is the single description of the layout (KD3, R13). The C
# header consumed by the firmware is generated from it at build time by
# tools/profiles/generate.py, run through uv, so the header can never go
# stale against profiles.toml. Both builds need it: firmware/lib/app.c
# includes it (KTD14, U11).
# ---------------------------------------------------------------------------

find_program(UV_EXECUTABLE NAMES uv)
if(NOT UV_EXECUTABLE)
    message(FATAL_ERROR
        "uv not found on PATH. Install it (https://docs.astral.sh/uv/): the "
        "build generates firmware/gen/control_table.h from "
        "profiles.toml by running tools/profiles/generate.py through uv."
    )
endif()

set(GENERATED_HEADER_DIR ${CMAKE_BINARY_DIR}/gen)
set(GENERATED_CONTROL_TABLE_HEADER ${GENERATED_HEADER_DIR}/control_table.h)

# The layout and function list the header is generated from. The defaults are
# the operating layout. tools/profiles/identify/ holds a layout that gives every
# button bit and free ADC rank its own number, for identifying the controls.
set(STARLIGHT_PROFILE ${CMAKE_SOURCE_DIR}/profiles.toml CACHE FILEPATH
    "layout file the control table is generated from")
set(STARLIGHT_FUNCTIONS ${CMAKE_SOURCE_DIR}/docs/functions.md CACHE FILEPATH
    "function list the layout's coverage is checked against")

add_custom_command(
    OUTPUT ${GENERATED_CONTROL_TABLE_HEADER}
    COMMAND ${UV_EXECUTABLE} run ${CMAKE_SOURCE_DIR}/tools/profiles/generate.py
            header --profile ${STARLIGHT_PROFILE} --functions ${STARLIGHT_FUNCTIONS}
            --out ${GENERATED_CONTROL_TABLE_HEADER}
    DEPENDS
        ${STARLIGHT_PROFILE}
        ${CMAKE_SOURCE_DIR}/tools/profiles/generate.py
        ${STARLIGHT_FUNCTIONS}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Generating control_table.h from profiles.toml"
    VERBATIM
)
add_custom_target(generate_control_table DEPENDS ${GENERATED_CONTROL_TABLE_HEADER})

if(STARLIGHT_HOST_TESTS)
    enable_testing()
    add_subdirectory(tests)
    return()
endif()

# ---------------------------------------------------------------------------
# Target build for the STM32F401
# ---------------------------------------------------------------------------

if(NOT CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "The target build needs -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake. "
                        "For the host tests use -DSTARLIGHT_HOST_TESTS=ON.")
endif()

# MinSizeRel (-Os) when no build type is given, so a plain configure builds
# the optimised image (U11). The host tests returned above and are unaffected.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE MinSizeRel CACHE STRING "Build type" FORCE)
endif()

enable_language(ASM)

set(CMSIS_DEVICE_DIR ${THIRD_DIR}/cmsis-device-f4)
set(LINKER_SCRIPT    ${FW_DIR}/linker/stm32f401xc.ld)

file(GLOB FW_SRC_SOURCES CONFIGURE_DEPENDS ${FW_DIR}/src/*.c)

# TinyUSB 0.21.0 device stack: core, MIDI class and the DWC2 port for the
# STM32F401 OTG_FS core (U4), the device subset of src/tinyusb.mk. 0.21.0 has
# no usbd_control.c: control transfers are in usbd.c. Configuration in
# firmware/include/tusb_config.h.
set(TINYUSB_DIR ${THIRD_DIR}/tinyusb/src)
set(TINYUSB_SOURCES
    ${TINYUSB_DIR}/tusb.c
    ${TINYUSB_DIR}/common/tusb_fifo.c
    ${TINYUSB_DIR}/device/usbd.c
    ${TINYUSB_DIR}/class/midi/midi_device.c
    ${TINYUSB_DIR}/portable/synopsys/dwc2/dcd_dwc2.c
    ${TINYUSB_DIR}/portable/synopsys/dwc2/dwc2_common.c
)
set(TINYUSB_INCLUDE_DIRS ${TINYUSB_DIR})

add_executable(starlight
    ${FW_SRC_SOURCES}
    ${FW_LIB_SOURCES}
    ${TINYUSB_SOURCES}
    ${CMSIS_DEVICE_DIR}/Source/Templates/gcc/startup_stm32f401xc.s
    ${CMSIS_DEVICE_DIR}/Source/Templates/system_stm32f4xx.c
)

set_target_properties(starlight PROPERTIES SUFFIX ".elf")

add_dependencies(starlight generate_control_table)

target_compile_definitions(starlight PRIVATE
    STM32F401xC
    USE_FULL_LL_DRIVER
)

target_include_directories(starlight PRIVATE
    ${FW_DIR}/include
    ${FW_DIR}/lib
    ${THIRD_DIR}/cmsis-core/Core/Include
    ${CMSIS_DEVICE_DIR}/Include
    ${THIRD_DIR}/stm32f4xx-hal-driver/Inc
    ${TINYUSB_INCLUDE_DIRS}
    ${GENERATED_HEADER_DIR}
)

target_link_options(starlight PRIVATE
    -T${LINKER_SCRIPT}
    -Wl,-Map=${CMAKE_BINARY_DIR}/starlight.map
    -Wl,--print-memory-usage
)
set_property(TARGET starlight APPEND PROPERTY LINK_DEPENDS ${LINKER_SCRIPT})

# Raw image for DFU at 0x08000000, then the section sizes. DFU recovery is
# BOOT0 in hardware (docs/hardware.md), so every image is flashable.
add_custom_command(TARGET starlight POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:starlight> ${CMAKE_BINARY_DIR}/starlight.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:starlight>
    COMMENT "Writing the raw flash image"
)

# ---------------------------------------------------------------------------
# LED probe build (firmware/probe/): the operating drivers with probe_main.c
# instead of main.c. Drives the SPI1 expander chain with output words set from
# tools/led_probe.py. Tooling for identifying the button LEDs, not an
# operating image. Writes starlight_probe.bin.
# ---------------------------------------------------------------------------

set(FW_PROBE_SOURCES ${FW_SRC_SOURCES})
list(REMOVE_ITEM FW_PROBE_SOURCES ${FW_DIR}/src/main.c)

add_executable(starlight_probe
    ${FW_PROBE_SOURCES}
    ${FW_DIR}/probe/probe_main.c
    ${FW_DIR}/probe/probe_proto.c
    ${FW_LIB_SOURCES}
    ${TINYUSB_SOURCES}
    ${CMSIS_DEVICE_DIR}/Source/Templates/gcc/startup_stm32f401xc.s
    ${CMSIS_DEVICE_DIR}/Source/Templates/system_stm32f4xx.c
)
set_target_properties(starlight_probe PROPERTIES SUFFIX ".elf")
add_dependencies(starlight_probe generate_control_table)
target_compile_definitions(starlight_probe PRIVATE STM32F401xC USE_FULL_LL_DRIVER)
get_target_property(STARLIGHT_INCLUDES starlight INCLUDE_DIRECTORIES)
target_include_directories(starlight_probe PRIVATE ${STARLIGHT_INCLUDES} ${FW_DIR}/src ${FW_DIR}/probe)
target_link_options(starlight_probe PRIVATE
    -T${LINKER_SCRIPT}
    -Wl,-Map=${CMAKE_BINARY_DIR}/starlight_probe.map
    -Wl,--print-memory-usage
)
set_property(TARGET starlight_probe APPEND PROPERTY LINK_DEPENDS ${LINKER_SCRIPT})
add_custom_command(TARGET starlight_probe POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:starlight_probe> ${CMAKE_BINARY_DIR}/starlight_probe.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:starlight_probe>
    COMMENT "Writing the LED probe flash image"
)

# ---------------------------------------------------------------------------
# Jog touch test build (firmware/touch/): the operating drivers with
# touch_main.c instead of main.c, and without jog_exti.c, whose EXTI9_5 and
# EXTI15_10 handlers it replaces, and without touch_sense.c, the operating
# build's touch driver (PB9 on TIM4 there, on EXTI9 here). Reproduces the stock touch measurement on
# PC14/PB9/PB14 and shows the result on the RGB base. Tooling for checking the
# touch circuit, not an operating image. Writes starlight_touch.bin.
# ---------------------------------------------------------------------------

set(FW_TOUCH_SOURCES ${FW_SRC_SOURCES})
list(REMOVE_ITEM FW_TOUCH_SOURCES ${FW_DIR}/src/main.c ${FW_DIR}/src/jog_exti.c
    ${FW_DIR}/src/touch_sense.c)

add_executable(starlight_touch
    ${FW_TOUCH_SOURCES}
    ${FW_DIR}/touch/touch_main.c
    ${FW_LIB_SOURCES}
    ${TINYUSB_SOURCES}
    ${CMSIS_DEVICE_DIR}/Source/Templates/gcc/startup_stm32f401xc.s
    ${CMSIS_DEVICE_DIR}/Source/Templates/system_stm32f4xx.c
)
set_target_properties(starlight_touch PROPERTIES SUFFIX ".elf")
add_dependencies(starlight_touch generate_control_table)
target_compile_definitions(starlight_touch PRIVATE STM32F401xC USE_FULL_LL_DRIVER)
target_include_directories(starlight_touch PRIVATE ${STARLIGHT_INCLUDES} ${FW_DIR}/src)
target_link_options(starlight_touch PRIVATE
    -T${LINKER_SCRIPT}
    -Wl,-Map=${CMAKE_BINARY_DIR}/starlight_touch.map
    -Wl,--print-memory-usage
)
set_property(TARGET starlight_touch APPEND PROPERTY LINK_DEPENDS ${LINKER_SCRIPT})
add_custom_command(TARGET starlight_touch POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:starlight_touch> ${CMAKE_BINARY_DIR}/starlight_touch.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:starlight_touch>
    COMMENT "Writing the touch test flash image"
)
