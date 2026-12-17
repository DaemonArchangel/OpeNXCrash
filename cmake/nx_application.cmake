# Native entry and NRO packaging for the existing application. Only shaders enter the ROMFS;
# the user's data, packs and other resources remain on the SD card.
if(NOT NINTENDO_SWITCH)
    message(FATAL_ERROR "Use the devkitPro Switch.cmake toolchain")
endif()
target_sources(phantomcrash PRIVATE nx/application_entry.cpp nx/nvk_elf_compat.c)
set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS main=nx_application_main)
target_link_libraries(phantomcrash PRIVATE nx)
target_compile_options(phantomcrash PRIVATE -ffunction-sections -fdata-sections)
target_link_options(phantomcrash PRIVATE -Wl,--gc-sections)
add_custom_command(TARGET phantomcrash POST_BUILD
    COMMAND nacptool --create "OpeNXCrash Application" "DaemonArchangel" 0.5.2
        "${CMAKE_CURRENT_BINARY_DIR}/OpeNXCrash-application.nacp"
    COMMAND elf2nro $<TARGET_FILE:phantomcrash> "${CMAKE_CURRENT_BINARY_DIR}/OpeNXCrash-application.nro"
        --nacp=${CMAKE_CURRENT_BINARY_DIR}/OpeNXCrash-application.nacp
        --romfsdir=${CMAKE_CURRENT_BINARY_DIR}/romfs
    VERBATIM)
