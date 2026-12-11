cmake_minimum_required(VERSION 3.20)
project(node_tool C)

set(EMBEDKIT_DIR ${CMAKE_CURRENT_LIST_DIR}/../../embedkit CACHE PATH "path 2 embedkit")
set(CMAKE_C_STANDARD 11)

add_executable(node_tool
  node_tool.c
  ../common/proto.c
  ${EMBEDKIT_DIR}/lib/bits.c
  ${EMBEDKIT_DIR}/lib/frame_parser.c
  ${EMBEDKIT_DIR}/transport/transport.c
  ${EMBEDKIT_DIR}/transport/transport_tty.c
)
target_include_directories(node_tool PRIVATE ../include ${EMBEDKIT_DIR}/lib ${EMBEDKIT_DIR}/transport)
target_compile_options(node_tool PRIVATE -Wall -Wextra)
