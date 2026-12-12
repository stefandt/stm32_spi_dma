cmake_minimum_required(VERSION 3.22)

# Automatically apply bare-metal ARM toolchain if not passed via -DCMAKE_TOOLCHAIN_FILE
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi-gcc.cmake" CACHE FILEPATH "")
endif()

project(stm32f4_spi_dma_cpp
    VERSION 0.1.0
    LANGUAGES C CXX ASM
)

# Generate compile_commands.json for clangd in VS Code
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Target MCU configuration (STM32F405RGT6: Cortex-M4F, 1024 KB Flash, 128 KB SRAM + 64 KB CCM)
set(MCU_DEVICE "STM32F405xx")
set(LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/linker/STM32F405RGTx_FLASH.ld")

set(CPU_FLAGS
    -mcpu=cortex-m4
    -mthumb
    -mfpu=fpv4-sp-d16
    -mfloat-abi=hard
)

set(COMMON_COMPILE_FLAGS
    ${CPU_FLAGS}
    -Wall
    -Wextra
    -Wpedantic
    -ffunction-sections
    -fdata-sections
    -fno-common
)

add_executable(${PROJECT_NAME}.elf
    startup/startup_stm32f405xx.s
    third_party/cmsis/Device/ST/STM32F4xx/Source/system_stm32f4xx.cpp
    src/syscalls.cpp
    src/imu_spi_dma.cpp
    src/main.cpp
)

target_compile_definitions(${PROJECT_NAME}.elf PRIVATE
    ${MCU_DEVICE}
    HSE_VALUE=8000000U
)

target_include_directories(${PROJECT_NAME}.elf PRIVATE
    src
    third_party/cmsis/Include
    third_party/cmsis/Device/ST/STM32F4xx/Include
)

target_compile_options(${PROJECT_NAME}.elf PRIVATE
    $<$<COMPILE_LANGUAGE:C>:${COMMON_COMPILE_FLAGS} -std=c11>
    $<$<COMPILE_LANGUAGE:CXX>:${COMMON_COMPILE_FLAGS} -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit>
    $<$<COMPILE_LANGUAGE:ASM>:${CPU_FLAGS} -x assembler-with-cpp>
    $<$<CONFIG:Debug>:-Og -g3>
    $<$<CONFIG:Release>:-O2 -g1>
)

target_link_options(${PROJECT_NAME}.elf PRIVATE
    ${CPU_FLAGS}
    -T${LINKER_SCRIPT}
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.map,--cref
    -Wl,--gc-sections
    -Wl,--print-memory-usage
    -specs=nano.specs
    -specs=nosys.specs
)

# Generate .hex and .bin images after linking
add_custom_command(TARGET ${PROJECT_NAME}.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${PROJECT_NAME}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}.elf> ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} --format=berkeley $<TARGET_FILE:${PROJECT_NAME}.elf>
    COMMENT "Generating HEX/BIN firmware images and printing section sizes"
)
