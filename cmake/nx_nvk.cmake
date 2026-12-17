# Statically linked Mesa NVK, built by the pinned shared driver workflow.
set(PHANTOMCRASH_NX_NVK_SDK "" CACHE PATH "Directory containing verified lib/libvulkan.a and lib/libnak_rs.a")
foreach(lib libvulkan.a libnak_rs.a)
    if(NOT EXISTS "${PHANTOMCRASH_NX_NVK_SDK}/lib/${lib}")
        message(FATAL_ERROR "Missing NVK SDK archive: ${lib}")
    endif()
endforeach()

FetchContent_Declare(nx_vulkan_headers
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG e3b1eec08173d6b825cd3ac88c885a63b621504a
    SOURCE_SUBDIR not-a-cmake-project)
FetchContent_MakeAvailable(nx_vulkan_headers)
add_library(vulkan_nouveau INTERFACE IMPORTED GLOBAL)
# The SDL3 Switch fork names its static driver vulkan_nouveau; map that target
# to the actual merged NVK archive. Keep Rust support and dependencies grouped.
set_property(TARGET vulkan_nouveau PROPERTY INTERFACE_LINK_LIBRARIES
    "-Wl,--start-group;${PHANTOMCRASH_NX_NVK_SDK}/lib/libvulkan.a;${PHANTOMCRASH_NX_NVK_SDK}/lib/libnak_rs.a;expat;zstd;z;nx;stdc++;m;-Wl,--end-group")
set_property(TARGET vulkan_nouveau PROPERTY INTERFACE_INCLUDE_DIRECTORIES
    "${nx_vulkan_headers_SOURCE_DIR}/include")
add_library(Vulkan::Vulkan ALIAS vulkan_nouveau)
