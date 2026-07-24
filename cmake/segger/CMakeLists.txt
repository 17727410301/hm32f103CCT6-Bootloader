set(SEGGER_RTT_PATH ${CMAKE_SOURCE_DIR}/3rd-party/Segger/RTT)

set(LIBRARY_NAME segger_rtt)

set(segger_rtt_src
    "${SEGGER_RTT_PATH}/RTT/SEGGER_RTT.c"
    "${SEGGER_RTT_PATH}/RTT/SEGGER_RTT_printf.c"
    "${SEGGER_RTT_PATH}/RTT/SEGGER_RTT_ASM_ARMv7M.S"
    "${SEGGER_RTT_PATH}/Syscalls/SEGGER_RTT_Syscalls_GCC.c"
)
add_library(${LIBRARY_NAME} OBJECT 
    ${segger_rtt_src}
)
target_compile_options(${LIBRARY_NAME} PRIVATE
    -Wno-redundant-decls
)
target_include_directories(${LIBRARY_NAME} PUBLIC
    ${SEGGER_RTT_PATH}/RTT

    ${CMAKE_SOURCE_DIR}/Configs/Segger/
)
target_link_libraries(${LIBRARY_NAME} PUBLIC
)

set_property(TARGET ${LIBRARY_NAME} PROPERTY C_STANDARD 11)
