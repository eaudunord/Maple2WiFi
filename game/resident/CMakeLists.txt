cmake_minimum_required(VERSION 3.19)
project(m2w_loader C ASM)
add_executable(loader loader.c handoff.s)
add_custom_command(TARGET loader POST_BUILD COMMAND ${CMAKE_OBJCOPY} -R .stack -O binary $<TARGET_FILE:loader> ${CMAKE_CURRENT_BINARY_DIR}/M2W.BIN)
