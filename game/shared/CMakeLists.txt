cmake_minimum_required(VERSION 3.19)
project(shared_hook C ASM)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Use the same catalog metadata as the bundled firmware. The per-game
# packages are fetched from the adapter after openMenu selects a disc.
foreach(name driver.h cycle_meta.h)
    configure_file(catalog/${name} ${CMAKE_CURRENT_BINARY_DIR}/${name} COPYONLY)
endforeach()
configure_file(../../firmware/catalog/catalog.h ${CMAKE_CURRENT_BINARY_DIR}/catalog.h COPYONLY)
add_custom_command(OUTPUT stub.h
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub.py --catalog
    DEPENDS catalog.h cycle_meta.h driver.h stub.py postcopy.c dma_pull.h pull.h install.h ../resident/handoff.s VERBATIM)
add_executable(shared trial.c stub.h ../resident/handoff.s)
target_compile_definitions(shared PRIVATE M2W_STREAM=1 M2W_CATALOG=1 M2W_MOUNTED=1 M2W_DIAGNOSTIC=1)
option(M2W_BOOT_DISC "Prompt for a retail GD-ROM after booting from CD-R" OFF)
if(M2W_BOOT_DISC)
    target_compile_definitions(shared PRIVATE M2W_BOOT_DISC=1)
endif()
target_include_directories(shared PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
set(M2W_DIAGNOSTIC_DIR "" CACHE PATH "Private ut/ and ps/ resident builds")
if(M2W_DIAGNOSTIC_DIR)
    if(EXISTS "${M2W_DIAGNOSTIC_DIR}/ut_lan/port.json")
        set(lan_files "${M2W_DIAGNOSTIC_DIR}/ut_lan/port.bin" "${M2W_DIAGNOSTIC_DIR}/ut_lan/port.json")
    endif()
    add_custom_command(OUTPUT diagnostic.h
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../runtime/diagnostic.py
            "${M2W_DIAGNOSTIC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/diagnostic.h"
        DEPENDS ../runtime/diagnostic.py ${lan_files}
            "${M2W_DIAGNOSTIC_DIR}/ut/port.bin" "${M2W_DIAGNOSTIC_DIR}/ut/port.json"
            "${M2W_DIAGNOSTIC_DIR}/ps/port.bin" "${M2W_DIAGNOSTIC_DIR}/ps/port.json"
        VERBATIM)
    target_sources(shared PRIVATE diagnostic.h)
    target_compile_definitions(shared PRIVATE M2W_EMBED_RESIDENTS=1)
endif()
add_custom_command(TARGET shared POST_BUILD COMMAND ${CMAKE_OBJCOPY} -R .stack -O binary $<TARGET_FILE:shared> ${CMAKE_CURRENT_BINARY_DIR}/M2W.BIN)
