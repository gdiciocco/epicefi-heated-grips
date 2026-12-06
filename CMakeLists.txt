cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(epicefi_heated_grips)

target_sources(app PRIVATE src/main.c src/grip_control.c)
target_include_directories(app PRIVATE include)
