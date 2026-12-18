# pc_sim (src/sim_main.cpp): the world alone, without SDL, Vulkan or sound. It steps the stage
# viewer's fight from packs the game has cooked, for the crossplay hash check, the rollback check and
# the step timings (docs/numbers.md "Determinism", docs/multiplayer.md "Measured"). Built beside the
# game; -DPHANTOMCRASH_SIM_ONLY=ON builds it alone with only gfxp and gsexp (a cross build: ARM64).
# -DPHANTOMCRASH_FIGHTER_SLOTS=N sizes the world for N fighters (6 is the game's).
#
# The world itself is phantomcrash_world (cmake/world.cmake), the game's own library; pc_sim adds
# its main, the command line, the save's world part and the pack readers.
set(phantomcrash_sim_root "${CMAKE_CURRENT_LIST_DIR}/..")
if(NOT DEFINED PHANTOMCRASH_COOKED_DIR)
    set(PHANTOMCRASH_COOKED_DIR "${phantomcrash_sim_root}/cooked" CACHE PATH "The cook's output, cooked/")
endif()
set(PHANTOMCRASH_SIM_SOURCES
    src/sim_main.cpp src/cli.cpp src/world/game_state.cpp
    src/cook/pack.cpp src/cook/pack_library.cpp src/cook/cook_plan.cpp src/cook/sexp_read.cpp
    src/cook/read_manifest.cpp src/cook/read_tables.cpp src/cook/read_fighters.cpp
    src/cook/read_motion.cpp src/cook/data_hash.cpp src/report/report_fight.cpp)
list(TRANSFORM PHANTOMCRASH_SIM_SOURCES PREPEND "${phantomcrash_sim_root}/")

# a world of other than 6 fighters is a library of its own (the game's stays at 6)
set(PHANTOMCRASH_FIGHTER_SLOTS "" CACHE STRING "Fighter slots in pc_sim's world (empty: the game's 6)")
set(phantomcrash_sim_world phantomcrash_world)
if(PHANTOMCRASH_FIGHTER_SLOTS)
    set(phantomcrash_sim_world phantomcrash_world_sim)
    phantomcrash_world_library(phantomcrash_world_sim ${PHANTOMCRASH_FIGHTER_SLOTS})
endif()

# LZ4 for a bug report's fight record (--replay FILE, src/report/report_fight.hpp)
if(NOT TARGET phantomcrash_lz4)
    add_library(phantomcrash_lz4 STATIC "${phantomcrash_sim_root}/third_party/lz4/lz4.c")
    target_include_directories(phantomcrash_lz4 SYSTEM PUBLIC
        "${phantomcrash_sim_root}/third_party/lz4")
endif()

add_executable(pc_sim ${PHANTOMCRASH_SIM_SOURCES})
target_link_libraries(pc_sim PRIVATE ${phantomcrash_sim_world} phantomcrash_lz4)
target_compile_definitions(pc_sim PRIVATE PHANTOMCRASH_DATA_DIR="${PHANTOMCRASH_DATA_DIR}"
    PHANTOMCRASH_COOKED_DIR="${PHANTOMCRASH_COOKED_DIR}")
if(NOT MSVC)
    target_compile_options(pc_sim PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(PHANTOMCRASH_NX_SIM)
    target_sources(pc_sim PRIVATE "${phantomcrash_sim_root}/nx/sim_entry.cpp")
    target_include_directories(pc_sim SYSTEM PRIVATE "$ENV{DEVKITPRO}/libnx/include")
    target_link_directories(pc_sim PRIVATE "$ENV{DEVKITPRO}/libnx/lib")
    target_link_libraries(pc_sim PRIVATE nx)
    set_target_properties(pc_sim PROPERTIES SUFFIX ".elf")
    add_custom_command(TARGET pc_sim POST_BUILD
        COMMAND nacptool --create PhantomCrash-NX-sim "DaemonArchangel / OpenPCrash" 0.2.0
                "${CMAKE_CURRENT_BINARY_DIR}/PhantomCrash-NX-sim.nacp"
        COMMAND elf2nro $<TARGET_FILE:pc_sim> "${CMAKE_CURRENT_BINARY_DIR}/PhantomCrash-NX-sim.nro"
                --nacp=${CMAKE_CURRENT_BINARY_DIR}/PhantomCrash-NX-sim.nacp
        VERBATIM)
endif()
