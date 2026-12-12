# 3D Rendering Engine

A real-time 3D renderer written from scratch in C++20 and Vulkan 1.3/1.4 (`vulkan\\\\\\\\\\\\\\\_raii.hpp`). I am building it to learn graphics and engine programming properly, and to document the process in public.

<p align="center">
  <img src="Results/First%20Triangle.png" alt="First Triangle Rendered in Vulkan 1.3" width="45%" />
  \\\&nbsp;\\\&nbsp;
  <img src="Results/Rectangle%20rendered%20using%20vertex%20input%20data.png" alt="Rectangle Rendered Using Vertex \\\\\\\\\\\\\\\& Index Buffers" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Camera%20and%20UI.png" alt="Camera and UI" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Cube%20depth%20Testing.png" alt="Cube Depth Testing" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/ImGui%20Debugging%20%20Textures.png" alt="Dear ImGui Depth Texture Debugging" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Tracy%20CPU%20profiling.png" alt="Tracy CPU Profiling" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Tracy%20GPU%20profiling.png" alt="Tracy GPU Profiling" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Damaged%20Helmet%20model%20loading%20with%20textures.png" alt="Damaged Helmet Model Loading with Textures" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Duck%20model%20loading%20with%20textures.png" alt="Duck Model Loading with Textures" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Descriptor%20Indexing%20Chess%20Game.png" alt="Descriptor Indexing Bindless Textures - ABeautifulGame.glb" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Infinite%20grid.png" alt="Infinite Grid with Scene UBO" width="45%" />
  \&nbsp;\&nbsp;
  <img src="Results/Skybox%20environment%20rendering.png" alt="Infinite Grid with Scene UBO" width="45%" />
</p>
<p align="center"><i>To see more rendered results and progress screenshots, check out the <a href="Results/">Results</a> folder.</i></p>

## Status

**Last Updated:** December 11, 2026

**Milestone 1, 2 \& 3 Complete | Milestone 4 In Progress:** The engine initializes Vulkan 1.3 Dynamic Rendering, Synchronization2, and Vulkan 1.2 Descriptor Indexing on the discrete GPU. It loads binary `.glb` / `.gltf` scenes with `fastgltf`, resolves recursive parent-child node hierarchies into instanced `RenderItem` draws, uploads unified vertex/index buffers and color-space-aware (`sRGB` / `UNORM`) embedded textures via Vulkan Memory Allocator (VMA), renders multi-material scenes via a `SceneUBO` (`binding = 1`), `MaterialData` SSBO (`binding = 2`), and 128-slot bindless texture array (`binding = 0`) with reserved fallback textures, and profiles CPU/GPU timelines with Tracy alongside a live Dear ImGui depth buffer preview.

|Area|State|
|-|-|
|Build system (CMake and vcpkg)|Done|
|Window creation \& Vulkan Surface|Done|
|Instance, Physical \& Logical Device, Swapchain|Done|
|First triangle with Dynamic Rendering \& Sync2|Done|
|Shutdown cleanup \& `Vulkan/` facade refactor|Done|
|Custom Vertex \& Index Buffers (Unified VMA Buffers)|Done|
|Input, Free Camera, Depth Buffering \& Dear ImGui|Done|
|GPU Memory Allocation with VMA|Done|
|Textures with `stb\\\\\\\\\\\\\\\_image` (`sRGB`/`UNORM` \& 1×1 Fallbacks)|Done|
|glTF Static Meshes (`fastgltf`, Recursive Transforms \& Instancing)|Done|
|Descriptor Indexing (128-Slot Bindless Texture Array)|Done|
|CPU \& GPU Profiling Zones with Tracy|Done|
|Per-Frame `SceneUBO` \& 68-Byte Push Constant Pipeline|Done|
|SSBO-Backed PBR Material System (`MaterialData` at `binding = 2`)|Done|
|Foundation Tier: Cook-Torrance PBR, IBL, Shadows \& HDR|In Progress|

Progress notes and debugging logs are in the [devlog](docs/devlog/) and [benchmarks](docs/Benchmarks.md). The full plan is in the [roadmap](docs/RoadMap.md).

## Architecture

Low-level Vulkan systems (`Instance`, `ValidationLayers`, `Window`, `Device`, `Pipeline`, and `CommandPool`) live in the `Vulkan/` backend module orchestrated by `vlk.h` / `vlk.cpp`, while asset ingestion (`Mesh`, `Texture`, `Buffers`, `Vertex`), `Renderer/PBR/` (`Material`), `Camera`, `Input`, and `UI` live in the `Renderer/` layer.

<p align="center">
  <!-- Replace this URL with your updated architecture diagram once uploaded -->
  <img src="https://github.com/user-attachments/assets/44cdb0b9-90d5-4729-9620-7d6e79f978ab" alt="VKRENDERER Architecture Diagram" width="700" />
</p>

## Goals

* Learn modern Vulkan (dynamic rendering, synchronization2, descriptor indexing) by writing my own rendering backend instead of relying on a pre-built engine.
* Measure performance and report it with hardware, scene, and frame times.
* Explain design decisions in the devlog, including the mistakes.

## Planned features

**Foundation (In Progress):** SSBO-backed material system *(Done)*, physically based shading (metallic-roughness), image-based lighting (IBL), data-oriented scene graph and transform hierarchy, directional shadow maps, HDR with tone mapping and bloom, and MSAA.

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
|stb (`stb\\\\\\\\\\\\\\\_image`)|File and in-memory `.glb` texture decoding|
|fastgltf|Binary `.glb` and JSON `.gltf` scene parsing|
|Dear ImGui|Real-time debug UI and depth buffer preview|
|Tracy|CPU and GPU (`TracyVkContext`) profiling zones|

Shaders are compiled at build time with `glslc` (`--target-env=vulkan1.3 -g`), which ships with the Vulkan SDK.

**Planned additions:** `meshoptimizer`, `Taskflow`, `KTX-Software`. A move from GLSL to Slang is planned for the PBR stage.

## Building

Windows 10 or 11 (x64) only for now.

**Requirements**

* Visual Studio 2022 / 2026 with the "Desktop development with C++" workload
* CMake 3.21 or newer
* Vulkan SDK 1.3 or newer (sets the `VULKAN\\\\\\\\\\\\\\\_SDK` environment variable)
* Git, and vcpkg with the `VCPKG\\\\\\\\\\\\\\\_ROOT` environment variable set
* A GPU and driver with Vulkan 1.3+ support (including Vulkan 1.2 Descriptor Indexing)

**One-time vcpkg setup**

```powershell
git clone https://github.com/microsoft/vcpkg.git D:\\\\\\\\\\\\\\\\dev\\\\\\\\\\\\\\\\vcpkg
D:\\\\\\\\\\\\\\\\dev\\\\\\\\\\\\\\\\vcpkg\\\\\\\\\\\\\\\\bootstrap-vcpkg.bat -disableMetrics
setx VCPKG\\\\\\\\\\\\\\\_ROOT "D:\\\\\\\\\\\\\\\\dev\\\\\\\\\\\\\\\\vcpkg"
```

Reopen the terminal after `setx`.

**Build and run**

```powershell
git clone https://github.com/ArvindKumar29/3DRenderingEngine.git
cd RenderingEngine
cmake --preset default
cmake --build --preset debug
.\\\\\\\\\\\\\\\\build\\\\\\\\\\\\\\\\bin\\\\\\\\\\\\\\\\Debug\\\\\\\\\\\\\\\\app.exe
```

The first configure takes several minutes while vcpkg builds the dependencies.

## Project structure

```txt
RenderingEngine/
  cmake/               Build helper scripts (automatic SPIR-V shader compilation)
  src/engine/          Core engine library (Vulkan/ backend, Renderer/ \\\\\\\\\\\\\\\& Renderer/PBR/ systems, Shaders/)
  src/app/             Executable entry point (main.cpp)
  shaders/             Compiled SPIR-V binaries (.vert.spv, .frag.spv)
  assets/              glTF/GLB models and textures
  Results/             Rendered output screenshots
  docs/                Devlogs, architecture diagrams (docs/media/), benchmarks, and roadmap
```

## Benchmarks

Test machine: NVIDIA GeForce RTX 3050 Laptop GPU, Windows 11.

* **Milestone 3 (`ABeautifulGame.glb`):** \~285 FPS with 128-slot bindless textures, recursive node transforms, and live ImGui depth buffer preview.

Full results are published in [docs/Benchmarks.md](docs/Benchmarks.md) as they are measured.

## References and credits

I use these as references while writing my own code. Where an approach follows a reference closely, the devlog says so.

* *3D Graphics Rendering Cookbook* by Sergey Kosarevsky and Viktor Latypov
* *Game Engine Architecture* by Jason Gregory
* [vkguide.dev](https://vkguide.dev)
* Test scenes from the [Khronos glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets); each asset keeps its own license

## License

MIT. See `LICENSE`.

## Author

Arvind Kumar: [Portfolio](https://arvind-kumar-portfolio.bolt.host), [LinkedIn](https://linkedin.com/in/arvind-kumar-59b609178), [GitHub](https://github.com/ArvindKumar29)

