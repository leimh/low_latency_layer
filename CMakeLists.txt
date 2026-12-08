cmake_minimum_required(VERSION 3.22)
project(low_latency_layer
    VERSION 0.02
    LANGUAGES CXX
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# For the Vulkan dependencies below we only want their *sources* (headers + the
# generated safe-struct implementation), not to run their own CMake logic which
# assumes native build dependencies. Populate-only FetchContent is deprecated
# under CMP0169, so opt into OLD behaviour where the policy exists.
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

file(GLOB_RECURSE CXX_SOURCES src/*.cc)

set(LIBRARY_NAME VkLayer_KORTHOS_LowLatency)
add_library(${LIBRARY_NAME} SHARED
    ${CXX_SOURCES}
)

# --- Vulkan dependencies ------------------------------------------------------
# Prefer system-provided Vulkan-Headers + Vulkan-Utility-Libraries (the original
# behaviour for native builds). When they are unavailable - e.g. when
# cross-compiling for Windows, where the MinGW sysroots ship neither - fetch
# both pinned to the same Khronos SDK tag and compile the needed SafeStruct
# sources directly into the layer, so every architecture builds self-contained.
set(KHRONOS_SDK_TAG "vulkan-sdk-1.4.363.0")

set(LOW_LATENCY_USE_SYSTEM_VULKAN OFF)
if(NOT CMAKE_CROSSCOMPILING)
    find_package(Vulkan QUIET)
    find_package(VulkanUtilityLibraries QUIET)
    if(Vulkan_FOUND AND VulkanUtilityLibraries_FOUND AND TARGET Vulkan::SafeStruct)
        set(LOW_LATENCY_USE_SYSTEM_VULKAN ON)
    endif()
endif()

if(LOW_LATENCY_USE_SYSTEM_VULKAN)
    target_link_libraries(${LIBRARY_NAME}
        Vulkan::Vulkan
        Vulkan::SafeStruct
    )
else()
    message(STATUS "Vulkan headers / utility libraries not found on the system - fetching ${KHRONOS_SDK_TAG} via FetchContent")

    include(FetchContent)
    FetchContent_Declare(vulkan_headers
        URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/${KHRONOS_SDK_TAG}.tar.gz
    )
    FetchContent_Declare(vulkan_utility_libraries
        URL https://github.com/KhronosGroup/Vulkan-Utility-Libraries/archive/refs/tags/${KHRONOS_SDK_TAG}.tar.gz
    )
    FetchContent_Populate(vulkan_headers)
    FetchContent_Populate(vulkan_utility_libraries)

    # SYSTEM: keep our strict warning flags out of Khronos' own headers.
    target_include_directories(${LIBRARY_NAME} SYSTEM PRIVATE
        ${vulkan_headers_SOURCE_DIR}/include
        ${vulkan_utility_libraries_SOURCE_DIR}/include
    )
    # The dispatch-table initializers are static inline in the headers; only the
    # safe_Vk* implementation needs to be compiled (mirrors VUL's SafeStruct).
    target_sources(${LIBRARY_NAME} PRIVATE
        ${vulkan_utility_libraries_SOURCE_DIR}/src/vulkan/vk_safe_struct_core.cpp
        ${vulkan_utility_libraries_SOURCE_DIR}/src/vulkan/vk_safe_struct_ext.cpp
        ${vulkan_utility_libraries_SOURCE_DIR}/src/vulkan/vk_safe_struct_khr.cpp
        ${vulkan_utility_libraries_SOURCE_DIR}/src/vulkan/vk_safe_struct_utils.cpp
        ${vulkan_utility_libraries_SOURCE_DIR}/src/vulkan/vk_safe_struct_vendor.cpp
        ${vulkan_utility_libraries_SOURCE_DIR}/src/vulkan/vk_safe_struct_manual.cpp
    )
endif()

target_include_directories(${LIBRARY_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# --- Windows specifics ---------------------------------------------------------
if(WIN32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(LOW_LATENCY_ARCH_TAG "x64")
    else()
        set(LOW_LATENCY_ARCH_TAG "x86")
    endif()

    # low_latency_layer_x64.dll / low_latency_layer_x86.dll - no "lib" prefix.
    set_target_properties(${LIBRARY_NAME} PROPERTIES
        PREFIX ""
        SUFFIX ".dll"
        OUTPUT_NAME "low_latency_layer_${LOW_LATENCY_ARCH_TAG}"
    )

    # Export the layer entry points under clean, undecorated names. On i686 the
    # __stdcall (VKAPI_CALL) functions would otherwise be exported as _name@N,
    # which the Vulkan loader's GetProcAddress lookups cannot find.
    target_sources(${LIBRARY_NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/low_latency_layer_${LOW_LATENCY_ARCH_TAG}.def
    )

    # timeBeginPeriod() for high-resolution timer resolution.
    target_link_libraries(${LIBRARY_NAME} PRIVATE winmm)

    # Statically link the MinGW runtime so the layer needs no extra DLLs.
    target_link_options(${LIBRARY_NAME} PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()

include(GNUInstallDirs)

# Per-architecture manifest: distinct layer name + a library_path relative to
# the manifest's own directory (the loader resolves relative paths against it).
if(WIN32)
    set(LOW_LATENCY_JSON_FILENAME "low_latency_layer_${LOW_LATENCY_ARCH_TAG}.json")
    set(LOW_LATENCY_LAYER_JSON_NAME "VK_LAYER_KORTHOS_low_latency_${LOW_LATENCY_ARCH_TAG}")
    # Quoted CMake string: \\\\ -> \\ in the value, which is the JSON escape for
    # a single backslash, i.e. ".\low_latency_layer_x64.dll" at runtime.
    set(LOW_LATENCY_LIBRARY_PATH ".\\\\low_latency_layer_${LOW_LATENCY_ARCH_TAG}.dll")
else()
    set(LOW_LATENCY_JSON_FILENAME "low_latency_layer.json")
    set(LOW_LATENCY_LAYER_JSON_NAME "VK_LAYER_KORTHOS_low_latency")
    # Prefix an absolute directory to our layer's json so the loader knows where the shared library is.
    set(LOW_LATENCY_LIBRARY_PATH "${CMAKE_INSTALL_FULL_LIBDIR}/libVkLayer_KORTHOS_LowLatency.so")
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/low_latency_layer.json.in"
    "${CMAKE_CURRENT_BINARY_DIR}/${LOW_LATENCY_JSON_FILENAME}"
    @ONLY
)
install(TARGETS ${LIBRARY_NAME}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${LOW_LATENCY_JSON_FILENAME}"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/vulkan/implicit_layer.d/"
)

target_compile_options(${LIBRARY_NAME} PRIVATE
    # Inherited from Mesa.
    -g
    -O2
    -D_GLIBCXX_ASSERTIONS
    -D__STDC_CONSTANT_MACROS
    -D__STDC_FORMAT_MACROS
    -D__STDC_LIMIT_MACROS

    -Wall
    -Wextra
    -Wno-sign-conversion
    -Wno-missing-field-initializers

    -Wundef
    -Wconversion
    -Wdouble-promotion
)