# Pinned static SDL3 add-ons and Gubsy, sharing the very same native SDL3 target.
# No desktop dynamic codec libraries or secondary renderer.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SDL3_DIR "${sdl3_BINARY_DIR}" CACHE PATH "" FORCE)
set(SDLIMAGE_VENDORED OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TESTS OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_BACKEND_STB ON CACHE BOOL "" FORCE)
set(SDLIMAGE_PNG ON CACHE BOOL "" FORCE)
set(SDLIMAGE_PNG_SAVE ON CACHE BOOL "" FORCE)
foreach(format AVIF JPG JXL WEBP TIF QOI BMP GIF LBM PCX PNM SVG TGA XCF XPM XV)
    set(SDLIMAGE_${format} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(SDL3_image
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_image.git
    GIT_TAG 4a762bdfb7b43dae7a8a818567847881e49bdab4
    GIT_SUBMODULES "")
FetchContent_MakeAvailable(SDL3_image)

# Use the pinned vendored FreeType, no external dynamic font dependencies.
set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3_ttf
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
    GIT_TAG a1ce3670aec736ecbf0936c43f2f0cc53aa61e5b
    GIT_SUBMODULES external/freetype)
FetchContent_MakeAvailable(SDL3_ttf)

set(SDLMIXER_VENDORED OFF CACHE BOOL "" FORCE)
set(SDLMIXER_TESTS OFF CACHE BOOL "" FORCE)
set(SDLMIXER_EXAMPLES OFF CACHE BOOL "" FORCE)
foreach(format FLAC GME MOD MP3 MIDI OPUS WAVPACK VORBIS_VORBISFILE VORBIS_TREMOR)
    set(SDLMIXER_${format} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDLMIXER_VORBIS_STB ON CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3_mixer
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_mixer.git
    GIT_TAG cedfeef30e93db35eee6b25759117da63f8e5a4f
    GIT_SUBMODULES "")
FetchContent_MakeAvailable(SDL3_mixer)

set(GUB_STRICT OFF CACHE BOOL "" FORCE)
set(GUB_WARN_AS_ERROR OFF CACHE BOOL "" FORCE)
set(GUB_BUILD_SAMPLE OFF CACHE BOOL "" FORCE)
set(GUB_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(GUB_RUNTIME_PROJECT_SOURCE_DIR "." CACHE STRING "" FORCE)
if(PHANTOMCRASH_USE_LOCAL_DEPS)
    add_subdirectory("${PHANTOMCRASH_GUBSY_DIR}" gubsy)
else()
    FetchContent_Declare(gubsy
        GIT_REPOSITORY https://github.com/wegfawefgawefg/gubsy.git
        GIT_TAG ${PHANTOMCRASH_GUBSY_REV}
        PATCH_COMMAND "${CMAKE_COMMAND}" "-DPATCH=${phantomcrash_patches}/gubsy-windows.patch" ${phantomcrash_apply}
        COMMAND "${CMAKE_COMMAND}" "-DPATCH=${phantomcrash_patches}/gubsy-nx.patch" ${phantomcrash_apply})
    FetchContent_MakeAvailable(gubsy)
endif()
