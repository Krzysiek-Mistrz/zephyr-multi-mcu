# embedkit lies next 2 projects/ in west topdir, override w/ -DEMBEDKIT_DIR=...
set(EMBEDKIT_DIR ${CMAKE_CURRENT_LIST_DIR}/../embedkit CACHE PATH "path 2 embedkit")

if(CONFIG_EMBEDKIT)
  zephyr_include_directories(include ${EMBEDKIT_DIR}/lib ${EMBEDKIT_DIR}/transport)

  zephyr_library_named(practice)
  zephyr_library_sources(
    ${EMBEDKIT_DIR}/lib/bits.c
    ${EMBEDKIT_DIR}/lib/ringbuf.c
    ${EMBEDKIT_DIR}/lib/fsm.c
    ${EMBEDKIT_DIR}/lib/debounce.c
    ${EMBEDKIT_DIR}/lib/frame_parser.c
    ${EMBEDKIT_DIR}/transport/transport.c
    ${EMBEDKIT_DIR}/transport/transport_mem.c
  )
  zephyr_library_sources_ifdef(CONFIG_PRACTICE_PROTO common/proto.c common/link.c)
  zephyr_library_sources_ifdef(CONFIG_PRACTICE_TRANSPORT_UART common/transport_uart.c)
  zephyr_library_sources_ifdef(CONFIG_PRACTICE_BUTTON drivers/ek_button/ek_button.c)
endif()
