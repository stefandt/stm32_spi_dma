# CMake toolchain file for Arm GNU Toolchain (arm-none-eabi-gcc / g++) on Windows/Linux/macOS

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

# Prevent CMake from trying to link a host executable during compiler detection
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(TOOLCHAIN_PREFIX arm-none-eabi-)

# Common installation directories on Windows (in case toolchain is not in PATH)
file(GLOB ARM_TOOLCHAIN_HINTS
    "C:/Program Files (x86)/Arm GNU Toolchain*/*/bin"
    "C:/Program Files/Arm GNU Toolchain*/*/bin"
    "C:/Tools/arm-none-eabi*/bin"
)

find_program(CMAKE_C_COMPILER   NAMES ${TOOLCHAIN_PREFIX}gcc     HINTS ${ARM_TOOLCHAIN_HINTS} REQUIRED)
find_program(CMAKE_CXX_COMPILER NAMES ${TOOLCHAIN_PREFIX}g++     HINTS ${ARM_TOOLCHAIN_HINTS} REQUIRED)
find_program(CMAKE_ASM_COMPILER NAMES ${TOOLCHAIN_PREFIX}gcc     HINTS ${ARM_TOOLCHAIN_HINTS} REQUIRED)
find_program(CMAKE_OBJCOPY      NAMES ${TOOLCHAIN_PREFIX}objcopy HINTS ${ARM_TOOLCHAIN_HINTS} REQUIRED)
find_program(CMAKE_OBJDUMP      NAMES ${TOOLCHAIN_PREFIX}objdump HINTS ${ARM_TOOLCHAIN_HINTS} REQUIRED)
find_program(CMAKE_SIZE         NAMES ${TOOLCHAIN_PREFIX}size    HINTS ${ARM_TOOLCHAIN_HINTS} REQUIRED)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
