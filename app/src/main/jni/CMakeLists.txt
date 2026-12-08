cmake_minimum_required(VERSION 3.22.1)
project(radv_xclipse540_bridge C)

add_library(radv_linkerhook SHARED
    radv_linkerhook.c
)
target_compile_options(radv_linkerhook PRIVATE
    -O2 -Wall -Wextra -fvisibility=hidden -ffunction-sections -fdata-sections
)
target_link_options(radv_linkerhook PRIVATE
    -Wl,-z,global -Wl,--gc-sections -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384
)
target_link_libraries(radv_linkerhook PRIVATE
    log
)

add_library(radv_glxshim SHARED
    radv_elf_patch.c
    radv_nsbypass.c
    radv_glxshim.c
)
target_compile_options(radv_glxshim PRIVATE
    -O2 -Wall -Wextra -fvisibility=hidden -ffunction-sections -fdata-sections
)
target_link_options(radv_glxshim PRIVATE
    -Wl,--gc-sections -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384
)
target_link_libraries(radv_glxshim PRIVATE
    dl
    log
)
