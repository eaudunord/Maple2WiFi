cmake_minimum_required(VERSION 3.16)
set(PICO_BOARD pico2_w)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)
project(maple_net C CXX ASM)
# Ordinary builds use only profiles supplied at runtime.
set(PICO_MBEDTLS_CONFIG_FILE "vpn_tls.h")
pico_sdk_init()
add_executable(maple_net main.c vendor/dc-picolink/ovpn.c)
set(M2W_PROFILE_HEADER "" CACHE FILEPATH "Optional operator-approved VPN profile header")
if(M2W_PROFILE_HEADER)
    if(NOT EXISTS "${M2W_PROFILE_HEADER}")
        message(FATAL_ERROR "Missing VPN profile header")
    endif()
    target_compile_definitions(maple_net PRIVATE M2W_PROFILE_HEADER="${M2W_PROFILE_HEADER}")
    target_compile_options(maple_net PRIVATE -flto -Oz)
    # Preserve SDK entry points referenced through linker aliases.
    target_link_options(maple_net PRIVATE -flto -flto-partition=1to1 -Oz
        "LINKER:-u,__assert_func,-u,__wrap_printf,-u,__wrap_puts,-u,__wrap_snprintf,-u,__wrap_sprintf,-u,__wrap_vsnprintf,-u,__wrap_vprintf,-u,__wrap_putchar")
    add_custom_command(OUTPUT setup_packed.h
        COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/pack_setup.py" setup_packed.h
        DEPENDS pack_setup.py setup_ui.h stock_page.h setup_extra.h setup_trust.h)
    target_sources(maple_net PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/setup_packed.h")
    target_include_directories(maple_net PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
endif()
set(M2W_PATCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/catalog" CACHE PATH "Maple patch frames")
target_include_directories(maple_net PRIVATE . vendor/dc-picolink "${M2W_PATCH_DIR}")
target_compile_definitions(maple_net PRIVATE
    CYW43_HOST_NAME="maple2wifi" MAPLE_DIRECT=1 MAPLE_DCNOW=1
    M2W_PATCH_SERVER=1 M2W_CYCLE=1 M2W_UPDATE=1 M2W_SD=1 M2W_SD_CONFIG=1
    M2W_SPLIT=1 M2W_SWITCH_ACTIVE_HIGH=0 M2W_OTA=1 M2W_DUAL_BOOT=1
    M2W_BBA=1 M2W_TIMING=1 M2W_USB_ETH=1 M2W_VPN=1
    PICO_STACK_SIZE=24576 PICO_CORE1_STACK_SIZE=4096
    PICO_CRT0_IMAGE_TYPE_TBYB=1 PICO_CRT0_VERSION_MAJOR=1 PICO_CRT0_VERSION_MINOR=0)
set(M2W_MIN_LOADER 0 CACHE STRING "Minimum bootable stage 2 release")
set(M2W_RELEASE "" CACHE STRING "Override compiled firmware release")
target_compile_definitions(maple_net PRIVATE M2W_MIN_LOADER=${M2W_MIN_LOADER})
if(M2W_RELEASE)
    target_compile_definitions(maple_net PRIVATE M2W_FEED_RELEASE=${M2W_RELEASE})
endif()
option(M2W_FEED_BOOTSTRAP "Build a test client for the initial GitHub upgrade" OFF)
if(M2W_FEED_BOOTSTRAP)
    set_property(SOURCE main.c APPEND PROPERTY COMPILE_DEFINITIONS M2W_FEED_RELEASE=1)
endif()
target_link_libraries(maple_net hardware_spi pico_sha256 pico_rand pico_flash hardware_flash
    tinyusb_host pico_mbedtls pico_bootrom pico_lwip_sntp pico_lwip_mbedtls pico_lwip_ppp)

# Configure the SDK copy of FatFs for writable settings and short filenames.
set(fat "${PICO_SDK_PATH}/lib/tinyusb/lib/fatfs/source")
set(sd "${CMAKE_CURRENT_BINARY_DIR}/fatfs")
file(MAKE_DIRECTORY "${sd}")
foreach(f ff.c ff.h diskio.h)
    configure_file("${fat}/${f}" "${sd}/${f}" COPYONLY)
endforeach()
file(READ "${fat}/ffconf.h" conf)
foreach(k FS_READONLY USE_LFN FS_RPATH)
    string(REGEX REPLACE "#define FF_${k}[ \t]+[0-9]+" "#define FF_${k} 0" conf "${conf}")
endforeach()
file(WRITE "${sd}/ffconf.h" "${conf}")
target_sources(maple_net PRIVATE "${sd}/ff.c")
target_include_directories(maple_net PRIVATE "${sd}")

# Reserve the TLS stack below the core 1 Maple stack.
pico_set_linker_script_var(maple_net RAM_LENGTH 0x7a000)
pico_set_linker_script_var(maple_net SCRATCH_Y_ORIGIN 0x2007a000)
pico_set_linker_script_var(maple_net SCRATCH_Y_LENGTH 0x6000)
target_link_options(maple_net PRIVATE "LINKER:--wrap=auth_check_passwd"
    "LINKER:--wrap=sifvjcomp"
    "LINKER:--wrap=vj_compress_tcp"
    "LINKER:--wrap=vj_uncompress_uncomp"
    "LINKER:--wrap=vj_uncompress_tcp")
# The SDK VJ codec overlays cached byte arrays with IP/TCP headers.
set_property(SOURCE "${PICO_LWIP_PATH}/src/netif/ppp/vj.c" APPEND PROPERTY
    COMPILE_OPTIONS -fno-strict-aliasing)
pico_generate_pio_header(maple_net ${CMAKE_CURRENT_LIST_DIR}/maple.pio)
target_link_libraries(maple_net pico_stdlib pico_multicore hardware_i2c hardware_pio pico_cyw43_arch_lwip_poll)
set_target_properties(maple_net PROPERTIES LINKER_LANGUAGE C)
pico_add_extra_outputs(maple_net)
