cmake_minimum_required(VERSION 3.19)
project(mmu_check C ASM)
add_executable(mmu main.c window.S)
add_custom_command(TARGET mmu POST_BUILD COMMAND ${CMAKE_OBJCOPY} -R .stack -O binary $<TARGET_FILE:mmu> ${CMAKE_CURRENT_BINARY_DIR}/raw.bin)
