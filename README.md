# Vulkan Triangle Grid

A small resizable desktop Vulkan application that renders sixteen triangles in a 4-column by 4-row grid. At startup, enter a sample count (1, 2, 4, 8, 16, or 32) and `frag_x` / `frag_y` integer values in the console. Every triangle interpolates red, green, and blue from its three vertices and shows its computed `a2c_x` value near the apex. These inputs are passed to the fragment shader as push constants; `frag_x` and `frag_y` are not used by the shader yet. Each triangle also has four sample-mask variations based on even/odd framebuffer coordinates. For counts above 1, the multisampled color attachment is resolved into the swapchain image.

## Requirements

- CMake 3.21 or newer
- A C++17 compiler
- The [Vulkan SDK](https://www.lunarg.com/vulkan-sdk/) with `glslc`
- A desktop GPU/driver that supports the selected Vulkan color-attachment sample count
- Internet access on the first CMake configure, to fetch GLFW 3.4

## Build and run with Visual Studio 2022

Install the **Desktop development with C++** workload and the Vulkan SDK, then open this repository folder in Visual Studio 2022. Select the `Visual Studio 2022 (x64)` configure preset, wait for CMake configuration to finish, and build the `vulkan_triangle_grid` startup item. The generated executable is at `build\vs2022\Release\vulkan_triangle_grid.exe`.

The same preset can be used from a Developer PowerShell:

```powershell
cmake --preset vs2022-x64
cmake --build --preset vs2022-release
.\build\vs2022\Release\vulkan_triangle_grid.exe
```

## Other CMake generators

From the repository root:

```sh
cmake -S . -B build
cmake --build build --config Release
```

Run the executable (for a single-configuration generator):

```powershell
.\build\vulkan_triangle_grid.exe
```

On Linux, run `./build/vulkan_triangle_grid`.

The application prints an error and exits if the selected sample count is invalid or unsupported by a compatible Vulkan device.
