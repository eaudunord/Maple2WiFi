cmake_minimum_required(VERSION 3.19)
project(shared_hook C ASM)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(OUTPUT driver.h patch_frames.h
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/generate.py
    DEPENDS generate.py probe.c ../maple.c ../link.ld VERBATIM)
option(M2W_TRIAL "Build the manual compatibility test disc" OFF)
set(loader loader.c)
if(M2W_TRIAL)
    set(loader trial.c)
endif()
option(M2W_STREAM "Fetch the driver from the Pico after copying the executable" OFF)
option(M2W_CHUCHU "Stream ChuChu gameplay and DreamKey on each entry" OFF)
if(M2W_CHUCHU)
    set(M2W_STREAM ON)
    set(extra cycle_meta.h)
    set(flag --cycle)
    add_custom_command(OUTPUT cycle_meta.h cycle_frames.h
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cycle.py
        DEPENDS cycle.py carrier.h cycle.ld cycle.c cycle.h dma_pull.h pull.h probe.c ../maple.c ../runtime/dreamkey.h VERBATIM)
endif()
option(M2W_MOUNTED "Use the game already mounted by openMenu" OFF)
option(M2W_CATALOG "Paired patch and whitelist loader" OFF)
if(M2W_CATALOG)
    if(NOT M2W_CHUCHU OR NOT M2W_PAIR_DIR)
        message(FATAL_ERROR "Set M2W_CHUCHU=ON and M2W_PAIR_DIR for the paired build")
    endif()
    set(flag --catalog)
    add_custom_command(OUTPUT catalog.h private_update.h
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../../patch_service.py
                ${CMAKE_CURRENT_BINARY_DIR} "${M2W_PAIR_DIR}"
        DEPENDS cycle_meta.h driver.h ../../patch_service.py ../../whitelist.json VERBATIM)
    list(APPEND extra catalog.h)
endif()
if(M2W_STREAM)
    add_custom_command(OUTPUT stub.h
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/stub.py ${flag}
        DEPENDS ${extra} driver.h stub.py postcopy.c dma_pull.h pull.h install.h ../resident/handoff.s VERBATIM)
    add_executable(shared trial.c stub.h driver.h)
    target_compile_definitions(shared PRIVATE M2W_STREAM=1)
    if(M2W_CATALOG)
        target_compile_definitions(shared PRIVATE M2W_CATALOG=1)
        if(M2W_MOUNTED)
            target_compile_definitions(shared PRIVATE M2W_MOUNTED=1)
        endif()
    elseif(M2W_CHUCHU)
        target_compile_definitions(shared PRIVATE M2W_CHUCHU=1)
    endif()
else()
    add_executable(shared ${loader} ../resident/handoff.s driver.h)
endif()
target_include_directories(shared PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
set(M2W_DIAGNOSTIC_DIR "" CACHE PATH "Private ut/ and ps/ resident builds")
if(M2W_DIAGNOSTIC_DIR)
    if(NOT M2W_CATALOG)
        message(FATAL_ERROR "Diagnostic residents require catalog mode")
    endif()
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
    target_sources(shared PRIVATE diagnostic.h ../resident/handoff.s)
    target_compile_definitions(shared PRIVATE M2W_DIAGNOSTIC=1)
endif()
add_custom_command(TARGET shared POST_BUILD COMMAND ${CMAKE_OBJCOPY} -R .stack -O binary $<TARGET_FILE:shared> ${CMAKE_CURRENT_BINARY_DIR}/M2W.BIN)
