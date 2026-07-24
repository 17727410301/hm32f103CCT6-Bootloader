cmake_minimum_required(VERSION 3.22)

# libopencm3 is a pre-built library, we just need to define it as an interface library
set(LIBOPENCM3_DIR "${CMAKE_SOURCE_DIR}/libopencm3")

# Create interface library for libopencm3
add_library(libopencm3 INTERFACE)

# Set include directories
target_include_directories(libopencm3
    INTERFACE
    ${LIBOPENCM3_DIR}/include
)

# Set compile definitions
target_compile_definitions(libopencm3
    INTERFACE
    STM32F1
)

# Find the pre-built library
find_library(LIBOPENCM3_LIB opencm3_stm32f1 PATHS ${LIBOPENCM3_DIR}/lib NO_DEFAULT_PATH)

if(NOT LIBOPENCM3_LIB)
    message(STATUS "libopencm3 library not found, will be built")
    # Build libopencm3 if not already built
    add_custom_target(libopencm3_build
        COMMAND make OPENCM3_DIR=${LIBOPENCM3_DIR} lib/stm32/f1
        WORKING_DIRECTORY ${LIBOPENCM3_DIR}
    )
    add_dependencies(libopencm3 libopencm3_build)
    set(LIBOPENCM3_LIB ${LIBOPENCM3_DIR}/lib/libopencm3_stm32f1.a)
endif()

target_link_libraries(libopencm3 INTERFACE ${LIBOPENCM3_LIB})
