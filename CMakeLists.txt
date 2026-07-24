cmake_minimum_required(VERSION 3.22)

#
# UF2 Bootloader for MH32F103ACCT6
# CMake-based build system
#

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# Set the project name
set(CMAKE_PROJECT_NAME uf2-dfu)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: ${CMAKE_BUILD_TYPE}")

# Get UF2 version from git
execute_process(
    COMMAND git describe --dirty --always --tags
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE UF2_VERSION_BASE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT UF2_VERSION_BASE)
    set(UF2_VERSION_BASE "unknown")
endif()
message("UF2 Version: ${UF2_VERSION_BASE}")

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Define the build type
if("${CMAKE_BUILD_TYPE}" STREQUAL "Debug")
    set(ENABLE_SEGGER_RTT_DBG TRUE)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE USE_RTT_DBG)
    message(STATUS "Segger RTT View : ENABLED")
elseif("${CMAKE_BUILD_TYPE}" STREQUAL "Release")
    set(ENABLE_SEGGER_RTT_DBG FALSE)    
endif()

# Set target-specific variables
if("${TARGET}" STREQUAL "MH32F103ACCT6")
    set(TARGET_COMMON_DIR "${CMAKE_SOURCE_DIR}/src/mh32f103")
    set(TARGET_SPEC_DIR "${CMAKE_SOURCE_DIR}/src/mh32f103")
    set(LDSCRIPT "${CMAKE_SOURCE_DIR}/src/mh32f103/mh32f103_bootloader.ld")
else()
    message(FATAL_ERROR "Unknown target: ${TARGET}")
endif()

# Add libopencm3 subdirectory
add_subdirectory(cmake/libopencm3)

# MH32F103ACCT6 standard peripheral library (minimal source set).
set(MH32F10X_LIB_DIR "${CMAKE_SOURCE_DIR}/src/MH32F10xLib")
add_library(mh32f10x_vendor STATIC
    "${MH32F10X_LIB_DIR}/src/mh32f10x_rcc.c"
    "${MH32F10X_LIB_DIR}/src/mh32f10x_gpio.c"
    "${MH32F10X_LIB_DIR}/src/mh32f10x_flash.c"
    "${MH32F10X_LIB_DIR}/src/mh32f10x_pwr.c"
    "${MH32F10X_LIB_DIR}/src/mh32f10x_bkp.c"
)
target_include_directories(mh32f10x_vendor PUBLIC
    "${CMAKE_SOURCE_DIR}/src/mh32f103/cmsis"
    "${CMAKE_SOURCE_DIR}/src/mh32f103"
    "${MH32F10X_LIB_DIR}/inc"
)
target_compile_definitions(mh32f10x_vendor PUBLIC
    USE_STDPERIPH_DRIVER
    HSE_VALUE=8000000UL
)
target_compile_options(mh32f10x_vendor PRIVATE
    -Wno-parentheses
    -Wno-unused-parameter
)

# Add segger rtt subdirectory
if(ENABLE_SEGGER_RTT_DBG)
    add_subdirectory(cmake/segger)
    target_link_libraries(${CMAKE_PROJECT_NAME} segger_rtt)
endif()

# Source files from src directory
file(GLOB SRC_FILES
    "${CMAKE_SOURCE_DIR}/src/*.c"
)

# Source files from target common directory
file(GLOB TARGET_COMMON_SRC
    "${TARGET_COMMON_DIR}/*.c"
)

# Source files from target specific directory
file(GLOB TARGET_SPEC_SRC
    "${TARGET_SPEC_DIR}/*.c"
)

if("${TARGET_COMMON_DIR}" STREQUAL "${TARGET_SPEC_DIR}")
    set(TARGET_SPEC_SRC "")
endif()


# Add all sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    ${SRC_FILES}
    ${TARGET_COMMON_SRC}
    ${TARGET_SPEC_SRC}
)

# Add include directories
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${TARGET_COMMON_DIR}"
    "${TARGET_SPEC_DIR}"
    "./Configs/Segger"
)

# Add compile definitions
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    STM32F1
    "UF2_VERSION=\"${UF2_VERSION_BASE}\""
    ${TARGET_DEFS}
)

# Link directories
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    "${CMAKE_SOURCE_DIR}/libopencm3/lib"
    "${CMAKE_SOURCE_DIR}/libopencm3/lib/stm32/f1"
)

# Link libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    mh32f10x_vendor
    libopencm3
    ${TOOLCHAIN_LINK_LIBRARIES}
)

# Set linker script
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES
    LINK_FLAGS "-T\"${LDSCRIPT}\""
)

# Post-build commands to generate .bin and .hex files
add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME}
    POST_BUILD COMMAND
    ${CMAKE_OBJCOPY} -O binary
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin
    POST_BUILD COMMAND
    ${CMAKE_OBJCOPY} -O ihex
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
    ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex
    POST_BUILD COMMAND
    ${CMAKE_SIZE} ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.elf
)
