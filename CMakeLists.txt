cmake_minimum_required(VERSION 3.21)
project(VulkanTriangleGrid LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Vulkan REQUIRED)
find_program(VULKAN_GLSLC NAMES glslc
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
    REQUIRED
)

include(FetchContent)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(glfw)

set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUTPUT_DIR}")
foreach(SHADER triangle.vert triangle.frag)
    add_custom_command(
        OUTPUT "${SHADER_OUTPUT_DIR}/${SHADER}.spv"
        COMMAND "${VULKAN_GLSLC}" --target-env=vulkan1.0
                "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}"
                -o "${SHADER_OUTPUT_DIR}/${SHADER}.spv"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}"
        VERBATIM
    )
    list(APPEND SHADER_BINARIES "${SHADER_OUTPUT_DIR}/${SHADER}.spv")
endforeach()
add_custom_target(compile_shaders DEPENDS ${SHADER_BINARIES})

add_executable(vulkan_triangle_grid src/main.cpp)
add_dependencies(vulkan_triangle_grid compile_shaders)
target_link_libraries(vulkan_triangle_grid PRIVATE Vulkan::Vulkan glfw)
target_compile_definitions(vulkan_triangle_grid PRIVATE SHADER_DIR="${SHADER_OUTPUT_DIR}")
