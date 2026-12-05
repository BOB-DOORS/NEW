cmake_minimum_required(VERSION 3.22.1)
project(vulkanrenderer LANGUAGES CXX)

set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_WEB OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_SHARED OFF CACHE BOOL "" FORCE)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../../third_party/luau" "${CMAKE_CURRENT_BINARY_DIR}/luau" EXCLUDE_FROM_ALL)

add_library(vulkanrenderer SHARED VulkanRenderer.cpp LuauRuntime.cpp)
find_library(android-lib android REQUIRED)
find_library(log-lib log REQUIRED)
find_library(vulkan-lib vulkan REQUIRED)

target_compile_features(vulkanrenderer PRIVATE cxx_std_20)
target_compile_definitions(vulkanrenderer PRIVATE VK_USE_PLATFORM_ANDROID_KHR)
target_compile_options(vulkanrenderer PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(vulkanrenderer PRIVATE
    ${android-lib}
    ${log-lib}
    ${vulkan-lib}
    Luau.VM
    Luau.Compiler
)
