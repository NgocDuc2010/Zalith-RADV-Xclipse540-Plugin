cmake_minimum_required(VERSION 3.22.1)
project(radv_xclipse540_bridge C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(RADV_COMMON_CFLAGS
    -O2 -Wall -Wextra -Werror=implicit-function-declaration -Werror=return-type
    -fvisibility=hidden -ffunction-sections -fdata-sections -fno-plt
)
set(RADV_COMMON_LDFLAGS
    -Wl,--gc-sections -Wl,--as-needed
    -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384
)

add_library(radv_linkerhook SHARED
    radv_linkerhook.c
)
target_compile_options(radv_linkerhook PRIVATE ${RADV_COMMON_CFLAGS})
target_link_options(radv_linkerhook PRIVATE -Wl,-z,global ${RADV_COMMON_LDFLAGS})
target_link_libraries(radv_linkerhook PRIVATE
    log
)

add_library(radv_glxshim SHARED
    radv_elf_patch.c
    radv_nsbypass.c
    radv_env.c
    radv_glxshim.c
)
target_compile_options(radv_glxshim PRIVATE ${RADV_COMMON_CFLAGS})
target_link_options(radv_glxshim PRIVATE ${RADV_COMMON_LDFLAGS})
target_link_libraries(radv_glxshim PRIVATE
    dl
    log
)
