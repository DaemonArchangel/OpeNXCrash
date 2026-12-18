# Native SDL3 host, linked with the existing pack library and audio engine.
# Do not use the desktop Vulkan loader or fetch the desktop window stack here.
if(NOT NINTENDO_SWITCH)
    message(FATAL_ERROR "Use the devkitPro Switch.cmake toolchain for PHANTOMCRASH_NX_HOST")
endif()
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
if(PHANTOMCRASH_NX_NVK)
    include(cmake/nx_nvk.cmake)
    set(SDL_VULKAN ON CACHE BOOL "" FORCE)
    set(SDL_RENDER_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
else()
    set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGL ON CACHE BOOL "" FORCE)
    set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
endif()
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_RENDER_GPU OFF CACHE BOOL "" FORCE)
set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL3)
if(PHANTOMCRASH_NX_RUNTIME)
    include(cmake/nx_runtime.cmake)
endif()
if(PHANTOMCRASH_NX_APP)
    # Reuse the validated dependencies; the root declares the existing application target.
    return()
endif()

add_executable(nx_host nx/host_main.cpp
    src/cook/pack.cpp src/cook/pack_library.cpp src/cook/cook_plan.cpp
    src/cook/sexp_read.cpp src/cook/read_manifest.cpp
    src/audio/audio_banks.cpp src/audio/audio_device.cpp src/audio/audio_follow.cpp
    src/audio/audio_mix.cpp src/audio/audio_commands.cpp src/audio/audio_sounds.cpp
    src/audio/audio_streams.cpp src/audio/reverb.cpp src/audio/wav.cpp)
target_include_directories(nx_host PRIVATE src)
target_compile_definitions(nx_host PRIVATE __SWITCH__)
target_compile_options(nx_host PRIVATE -ffunction-sections -fdata-sections -Wall -Wextra)
target_link_options(nx_host PRIVATE -Wl,--gc-sections)
target_link_libraries(nx_host PRIVATE SDL3::SDL3 gsexp::gsexp gfxp::gfxp nx)
if(PHANTOMCRASH_NX_NVK)
    target_compile_definitions(nx_host PRIVATE PHANTOMCRASH_NX_NVK=1)
    target_sources(nx_host PRIVATE nx/nvk_elf_compat.c)
    include(cmake/renderer.cmake)
    set(nx_host_name PhantomCrash-NX-nvk)
    set(nx_host_title "PhantomCrash-NX NVK Host")
    set(nx_host_version 0.4.1)
    if(PHANTOMCRASH_NX_RUNTIME)
        target_compile_definitions(nx_host PRIVATE PHANTOMCRASH_NX_RUNTIME=1)
        target_link_libraries(nx_host PRIVATE gubsy::engine)
        set(nx_host_name PhantomCrash-NX-runtime)
        set(nx_host_title "PhantomCrash-NX Runtime Host")
        set(nx_host_version 0.4.2)
    endif()
    add_custom_command(TARGET nx_host POST_BUILD
        COMMAND nacptool --create "${nx_host_title}" "DaemonArchangel" "${nx_host_version}"
            "${CMAKE_CURRENT_BINARY_DIR}/${nx_host_name}.nacp"
        COMMAND elf2nro $<TARGET_FILE:nx_host> "${CMAKE_CURRENT_BINARY_DIR}/${nx_host_name}.nro"
            --nacp=${CMAKE_CURRENT_BINARY_DIR}/${nx_host_name}.nacp
            --romfsdir=${CMAKE_CURRENT_BINARY_DIR}/romfs
        VERBATIM)
else()
add_custom_command(TARGET nx_host POST_BUILD
    COMMAND nacptool --create "PhantomCrash-NX Host" "DaemonArchangel" 0.4.0
        "${CMAKE_CURRENT_BINARY_DIR}/PhantomCrash-NX-host.nacp"
    COMMAND elf2nro $<TARGET_FILE:nx_host> "${CMAKE_CURRENT_BINARY_DIR}/PhantomCrash-NX-host.nro"
        --nacp=${CMAKE_CURRENT_BINARY_DIR}/PhantomCrash-NX-host.nacp
    VERBATIM)
endif()
