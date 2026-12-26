# 3D Rendering Engine

A real-time 3D renderer written from scratch in C++20 and Vulkan 1.3/1.4 (`vulkan_raii.hpp`). I am building it to learn graphics and engine programming properly, and to document the process in public.

## RESULTS

<p align="center">
  <img src="Results/Cube%20depth%20Testing.png" alt="Cube Depth Testing" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Tracy%20GPU%20profiling.png" alt="Tracy GPU Profiling" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/IBL%20of%20Chess%20board%20with%20shanghai%20environment.png" alt="Infinite Grid with Scene UBO" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Metallic%20Roughness%20PBR%20helmet.png" alt="Metallic Roughness PBR Helmet" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Shadow%20Map.png" alt="Shadow map of chess board from top down perspetive" width="45%" />
  &nbsp;&nbsp;
  <img src="Results/Scene Hierarchy Panel.png" alt="Scene Hierarchy Panel" width="45%" />
</p>
<p align="center"><i>To see more rendered results and progress screenshots, check out the <a href="Results/">Results</a> folder.</i></p>

## Status

**Last Updated:** December 20, 2026

**Milestones 1, 2, 3 & 4 (Foundation Tier) Complete:** The engine initializes Vulkan 1.3 Dynamic Rendering, Synchronization2, and Vulkan 1.2 Descriptor Indexing on the discrete GPU. It loads binary `.glb` / `.gltf` scenes with `fastgltf`, flattens node hierarchies in BFS order into a data-oriented Structure-of-Arrays (SoA) `SceneGraph`, updates world transforms from a single source of truth before both the directional shadow pass and main PBR pass, and uploads unified vertex/index buffers and color-space-aware (`sRGB` / `UNORM`) embedded textures via Vulkan Memory Allocator (VMA). Multi-material scenes are shaded with Cook-Torrance Metallic-Roughness PBR, split-sum Image-Based Lighting (HDR equirectangular-to-cubemap conversion, skybox rendering, diffuse irradiance cubemap, GGX prefiltered specular mip chain, and 2D BRDF integration LUT), full-screen `4x` MSAA, 5-mip Bloom, and ACES Tone Mapping. It also includes an interactive Dear ImGui Scene Hierarchy tree + live TRS inspector, a `4x` MSAA `DebugLineRenderer` overlay for pivot axes and AABBs, and CPU/GPU profiling zones with Tracy.

| Area | State | 
| ----- | ----- | 
| Build system (CMake and vcpkg) | Done | 
| Window creation & Vulkan Surface | Done | 
| Instance, Physical & Logical Device, Swapchain | Done | 
| First triangle with Dynamic Rendering & Sync2 | Done | 
| Shutdown cleanup & `Vulkan/` facade refactor | Done | 
| Custom Vertex & Index Buffers (Unified VMA Buffers) | Done | 
| Input, Free Camera, Depth Buffering & Dear ImGui | Done | 
| GPU Memory Allocation with VMA | Done | 
| Textures with `stb_image` (`sRGB`/`UNORM` & 1×1 Fallbacks) | Done | 
| glTF Static Meshes (`fastgltf`, Recursive Transforms & Instancing) | Done | 
| Descriptor Indexing (Bindless Texture Array) | Done | 
| CPU & GPU Profiling Zones with Tracy | Done | 
| Per-Frame `SceneUBO` & 68-Byte Push Constant Pipeline | Done | 
| SSBO-Backed PBR Material System (`MaterialData` at `binding = 2`) | Done | 
| Cook-Torrance Metallic-Roughness PBR Shading | Done | 
| Image-Based Lighting (Cubemap, Skybox, Irradiance, Prefilter & BRDF LUT) | Done | 
| Directional Shadow Maps (Synced with `SceneGraph` World Matrices) | Done | 
| Full-Screen `4x` MSAA, 5-Mip Bloom & ACES Tone Mapping | Done | 
| Data-Oriented SoA `SceneGraph` & Transform Hierarchy | Done | 
| ImGui Scene Hierarchy Panel, TRS Inspector & `DebugLineRenderer` Overlay | Done | 
| **Core Tier (Milestone 5):** Indirect Rendering, Frustum Culling, LODs, Skeletal Anim, SSAO, CSM & Asset Streaming | **Next** | 

Progress notes and debugging logs are in the [devlog](docs/devlog/) and [benchmarks](docs/Benchmarks.md). The full plan is in the [roadmap](docs/RoadMap.md).

## Architecture

Low-level Vulkan systems (`Instance`, `ValidationLayers`, `Window`, `Device`, `Pipeline`, and `CommandPool`) live in the `Vulkan/` backend module orchestrated by `vlk.h` / `vlk.cpp`, while asset ingestion (`Mesh`, `Texture`, `Buffers`, `Vertex`), scene management (`SceneGraph`, `SceneHierarchy`), `Renderer/PBR/` (`Material`, `IBL`, `ShadowMap`, `DebugLineRenderer`), `Camera`, `Input`, and `UI` live in the `Renderer/` layer.

Below is a diagram of the engine's architecture and data flow up to milestone 3.

<img src="docs/media/Architecture Diagram.png" alt="Architecture Diagram"/>

## Goals

* Learn modern Vulkan (dynamic rendering, synchronization2, descriptor indexing) by writing my own rendering backend instead of relying on a pre-built engine.

* Measure performance and report it with hardware, scene, and frame times.

* Explain design decisions in the devlog, including the mistakes.

## Planned Features & Next Targets

**Foundation (Completed — Milestone 4):** SSBO-backed material system, PBR (metallic-roughness), split-sum IBL, directional shadow maps, HDR with ACES tone mapping and 5-mip bloom, `4x` MSAA, and data-oriented SoA `SceneGraph` with ImGui hierarchy/TRS inspector and `DebugLineRenderer`.

**Core (Next — Milestone 5):** Indirect rendering with CPU frustum culling and LODs, skeletal animation baseline, SSAO, cascaded shadow maps, asynchronous asset loading with a job system, and texture compression (BC7/KTX2).

**Stretch:** Animation blending and morph targets, GPU-driven culling with Hi-Z, clustered forward lighting, render graph with automatic barriers, TAA, custom work-stealing job scheduler, and ray queries.

For the full breakdown and checklist, see [roadmap.md](docs/roadmap.md).

## Dependencies

Installed automatically by vcpkg from `vcpkg.json`:

| Library | Used for | 
| ----- | ----- | 
| GLFW | Window, input, and Vulkan surface | 
| VulkanMemoryAllocator | GPU buffer and image memory allocation | 
| GLM | Vector and matrix math | 
| spdlog | Structured logging | 
| stb (`stb_image`) | File and in-memory `.glb` texture decoding | 
| fastgltf | Binary `.glb` and JSON `.gltf` scene parsing | 
| Dear ImGui | Real-time debug UI, Scene Hierarchy tree, and TRS inspector | 
| Tracy | CPU and GPU (`TracyVkContext`) profiling zones | 

Shaders are compiled at build time with `glslc` (`--target-env=vulkan1.3 -g`), which ships with the Vulkan SDK.

**Planned additions:** `meshoptimizer`, `Taskflow`, `KTX-Software`. A move from GLSL to Slang is planned for the PBR stage.

## Building

Windows 10 or 11 (x64) only for now.

**Requirements**

* Visual Studio 2022 / 2026 with the "Desktop development with C++" workload

* CMake 3.21 or newer

* Vulkan SDK 1.3 or newer (sets the `VULKAN_SDK` environment variable)

* Git, and vcpkg with the `VCPKG_ROOT` environment variable set

* A GPU and driver with Vulkan 1.3+ support (including Vulkan 1.2 Descriptor Indexing)

**One-time vcpkg setup**

```
git clone https://github.com/microsoft/vcpkg.git D:\dev\vcpkg
D:\dev\vcpkg\bootstrap-vcpkg.bat -disableMetrics
setx VCPKG_ROOT "D:\dev\vcpkg"

```