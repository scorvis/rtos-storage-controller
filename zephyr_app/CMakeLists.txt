cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(storage_controller)

target_sources(app PRIVATE
    src/main.c
    ../src/ram_backend.c
    ../src/recovery.c
)

target_include_directories(app PRIVATE ../include)

# Recovery reserves blocks 30–33.
target_compile_definitions(app PRIVATE STORAGE_BLOCK_COUNT=40)