cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(imx8_rpmsg)

target_sources(app PRIVATE src/main.c src/rpmsg_platform.c src/transport_rpmsg.c)
