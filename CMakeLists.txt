cmake_minimum_required(VERSION 3.22)
project(low_latency_layer
    VERSION 0.02
    LANGUAGES CXX
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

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
set(KHRONOS_SDK_TAG "vulkan-sdk-1.4.363.0")

set(LOW_LATENCY_USE_SYSTEM_VULKAN OFF)
if(NOT CMAKE_CROSSCOMPILING AND NOT WIN32)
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
    message(STATUS "Fetching Khronos Vulkan-Headers + Vulkan-Utility-Libraries (${KHRONOS_SDK_TAG})")

    include(FetchContent)
    FetchContent_Declare(vulkan_headers
        URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/${KHRONOS_SDK_TAG}.tar.gz
    )
    FetchContent_Declare(vulkan_utility_libraries
        URL https://github.com/KhronosGroup/Vulkan-Utility-Libraries/archive/refs/tags/${KHRONOS_SDK_TAG}.tar.gz
    )
    FetchContent_Populate(vulkan_headers)
    FetchContent_Populate(vulkan_utility_libraries)

    target_include_directories(${LIBRARY_NAME} SYSTEM PRIVATE
        ${vulkan_headers_SOURCE_DIR}/include
        ${vulkan_utility_libraries_SOURCE_DIR}/include
    )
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

    set_target_properties(${LIBRARY_NAME} PROPERTIES
        PREFIX ""
        SUFFIX ".dll"
        OUTPUT_NAME "low_latency_layer_${LOW_LATENCY_ARCH_TAG}"
    )

    target_sources(${LIBRARY_NAME} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/low_latency_layer_${LOW_LATENCY_ARCH_TAG}.def
    )

    target_compile_definitions(${LIBRARY_NAME} PRIVATE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )

    target_link_libraries(${LIBRARY_NAME} PRIVATE winmm)

    if(MINGW)
        target_link_options(${LIBRARY_NAME} PRIVATE
            -static
            -static-libgcc
            -static-libstdc++
        )
    endif()
endif()

include(GNUInstallDirs)

if(WIN32)
    set(LOW_LATENCY_JSON_FILENAME "low_latency_layer_${LOW_LATENCY_ARCH_TAG}.json")
    set(LOW_LATENCY_LAYER_JSON_NAME "VK_LAYER_KORTHOS_low_latency_${LOW_LATENCY_ARCH_TAG}")
    set(LOW_LATENCY_LIBRARY_PATH ".\\\\low_latency_layer_${LOW_LATENCY_ARCH_TAG}.dll")
else()
    set(LOW_LATENCY_JSON_FILENAME "low_latency_layer.json")
    set(LOW_LATENCY_LAYER_JSON_NAME "VK_LAYER_KORTHOS_low_latency")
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

if(MSVC)
    target_compile_options(${LIBRARY_NAME} PRIVATE
        /W3
        /permissive-
        /Zc:__cplusplus
        /D__STDC_CONSTANT_MACROS
        /D__STDC_FORMAT_MACROS
        /D__STDC_LIMIT_MACROS
    )
else()
    target_compile_options(${LIBRARY_NAME} PRIVATE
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
endif()
