# 3D Rendering Engine

A real-time 3D renderer written from scratch in C++20 and Vulkan 1.3/1.4 (`vulkan_raii.hpp`). I am building it to learn graphics and engine programming properly, and to document the process in public.

<p align="center">
  <img src="Results/Cube%20depth%20Testing.png" alt="Cube Depth Testing" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Tracy%20GPU%20profiling.png" alt="Tracy GPU Profiling" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Damaged%20Helmet%20model%20loading%20with%20textures.png" alt="Damaged Helmet Model Loading with Textures" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Duck%20model%20loading%20with%20textures.png" alt="Duck Model Loading with Textures" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Infinite%20grid.png" alt="Infinite Grid with Scene UBO" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Skybox%20environment%20rendering.png" alt="Infinite Grid with Scene UBO" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/IBL%20of%20Chess%20board%20with%20shanghai%20environment.png" alt="Infinite Grid with Scene UBO" width="45%" />
  </p>
<p align="center"><i>To see more rendered results and progress screenshots, check out the <a href="Results/">Results</a> folder.</i></p>

## Status

**Last Updated:** December 13, 2026

**Milestone 1, 2 & 3 Complete | Milestone 4 (Cook-Torrance PBR & Split-Sum IBL) Complete:** The engine initializes Vulkan 1.3 Dynamic Rendering, Synchronization2, and Vulkan 1.2 Descriptor Indexing on the discrete GPU. It loads binary `.glb` / `.gltf` scenes with `fastgltf`, resolves recursive parent-child node hierarchies into instanced `RenderItem` draws, uploads unified vertex/index buffers and color-space-aware (`sRGB` / `UNORM`) embedded textures via Vulkan Memory Allocator (VMA), shades multi-material scenes with Cook-Torrance Metallic-Roughness PBR and split-sum Image-Based Lighting (HDR equirectangular-to-cubemap conversion, skybox rendering, diffuse irradiance cubemap, GGX prefiltered specular mip chain, and 2D BRDF integration LUT) via `SceneUBO` (`binding = 1`), `MaterialData` SSBO (`binding = 2`), bindless texture array (`binding = 0`) with reserved fallback textures, and IBL maps (`bindings = 3..5`), and profiles CPU/GPU timelines with Tracy alongside a live Dear ImGui depth buffer preview.

|Area|State|
|-|-|
|Build system (CMake and vcpkg)|Done|
|Window creation & Vulkan Surface|Done|
|Instance, Physical & Logical Device, Swapchain|Done|
|First triangle with Dynamic Rendering & Sync2|Done|
|Shutdown cleanup & `Vulkan/` facade refactor|Done|
|Custom Vertex & Index Buffers (Unified VMA Buffers)|Done|
|Input, Free Camera, Depth Buffering & Dear ImGui|Done|
|GPU Memory Allocation with VMA|Done|
|Textures with `stb_image` (`sRGB`/`UNORM` & 1×1 Fallbacks)|Done|
|glTF Static Meshes (`fastgltf`, Recursive Transforms & Instancing)|Done|
|Descriptor Indexing (Bindless Texture Array)|Done|
|CPU & GPU Profiling Zones with Tracy|Done|
|Per-Frame `SceneUBO` & 68-Byte Push Constant Pipeline|Done|
|SSBO-Backed PBR Material System (`MaterialData` at `binding = 2`)|Done|
|Cook-Torrance Metallic-Roughness PBR Shading|Done|
|Image-Based Lighting (Cubemap, Skybox, Irradiance, Prefilter & BRDF LUT)|Done|
|Foundation Tier: Shadows, HDR Tone Mapping & MSAA|In Progress|

Progress notes and debugging logs are in the [devlog](docs/devlog/) and [benchmarks](docs/Benchmarks.md). The full plan is in the [roadmap](docs/RoadMap.md).

## Architecture

Low-level Vulkan systems (`Instance`, `ValidationLayers`, `Window`, `Device`, `Pipeline`, and `CommandPool`) live in the `Vulkan/` backend module orchestrated by `vlk.h` / `vlk.cpp`, while asset ingestion (`Mesh`, `Texture`, `Buffers`, `Vertex`), `Renderer/PBR/` (`Material`, `IBL`), `Camera`, `Input`, and `UI` live in the `Renderer/` layer.

<p align="center">
  <!-- Replace this URL with your updated architecture diagram once uploaded -->
  <img src="https://github.com/user-attachments/assets/44cdb0b9-90d5-4729-9620-7d6e79f978ab" alt="VKRENDERER Architecture Diagram" width="700" />
</p>

## Goals

- Learn modern Vulkan (dynamic rendering, synchronization2, descriptor indexing) by writing my own rendering backend instead of relying on a pre-built engine.
- Measure performance and report it with hardware, scene, and frame times.
- Explain design decisions in the devlog, including the mistakes.

## Planned features

**Foundation (In Progress):** SSBO-backed material system *(Done)*, physically based shading (metallic-roughness) *(Done)*, image-based lighting (IBL) *(Done)*, data-oriented scene graph and transform hierarchy, directional shadow maps, HDR with tone mapping and bloom, and MSAA.

**Core:** indirect rendering with CPU frustum culling and LODs, skeletal animation baseline, SSAO, cascaded shadow maps, asynchronous asset loading and a job system, texture compression (BC7/KTX2) with mipmaps.

**Stretch:** animation blending and morph targets, GPU-driven culling with Hi-Z and multi-draw indirect, clustered forward lighting, render graph with automatic barriers, temporal anti-aliasing, custom work-stealing job scheduler, and ray queries.

## Dependencies

Installed automatically by vcpkg from `vcpkg.json`:

|Library|Used for|
|-|-|
|GLFW|Window, input, and Vulkan surface|
|VulkanMemoryAllocator|GPU buffer and image memory allocation|
|GLM|Vector and matrix math|
|spdlog|Structured logging|
|stb (`stb_image`)|File and in-memory `.glb` texture decoding|
|fastgltf|Binary `.glb` and JSON `.gltf` scene parsing|
|Dear ImGui|Real-time debug UI and depth buffer preview|
|Tracy|CPU and GPU (`TracyVkContext`) profiling zones|

Shaders are compiled at build time with `glslc` (`--target-env=vulkan1.3 -g`), which ships with the Vulkan SDK.

**Planned additions:** `meshoptimizer`, `Taskflow`, `KTX-Software`. A move from GLSL to Slang is planned for the PBR stage.

## Building

Windows 10 or 11 (x64) only for now.

**Requirements**

- Visual Studio 2022 / 2026 with the "Desktop development with C++" workload
- CMake 3.21 or newer
- Vulkan SDK 1.3 or newer (sets the `VULKAN_SDK` environment variable)
- Git, and vcpkg with the `VCPKG_ROOT` environment variable set
- A GPU and driver with Vulkan 1.3+ support (including Vulkan 1.2 Descriptor Indexing)

**One-time vcpkg setup**

```powershell
git clone [https://github.com/microsoft/vcpkg.git](https://github.com/microsoft/vcpkg.git) D:\dev\vcpkg
D:\dev\vcpkg\bootstrap-vcpkg.bat -disableMetrics
setx VCPKG_ROOT "D:\dev\vcpkg"