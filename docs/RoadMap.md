# Roadmap

This is a plan, not a promise. The order of the tiers matters more than the dates, and anything that slips is noted in the [devlog](devlog/).

## Setup

* \[x] CMake and vcpkg toolchain
* \[x] Empty window

## Milestone 1: first triangle

* \[x] Instance, device and swapchain
* \[x] Frames in flight and command buffers
* \[x] Shader pipeline with runtime compilation
* \[x] Triangle on screen with zero validation errors

## Milestone 2: geometry and tools

* \[x] Vertex and index buffers with staging uploads
* \[x] Depth buffering
* \[x] Free camera
* \[x] ImGui debug UI
* \[x] GPU memory with VMA

## Milestone 3: assets

* \[x] Textures with stb\_image
* \[x] glTF static meshes with fastgltf
* \[x] Descriptor indexing (bindless textures)
* \[x] CPU and GPU profiling zones with Tracy

## Foundation

* \[x] Physically based shading (metallic-roughness)
* \[x] Material system
* \[x] Image-based lighting
* \[x] Shadow maps for directional lights
* \[x] HDR, tone mapping and bloom
* \[x] MSAA
* \[x] Data-oriented scene graph and transform hierarchy

## Core

* \[ ] Indirect rendering, CPU frustum culling and LODs
* \[ ] Skeletal animation baseline
* \[ ] SSAO
* \[ ] Cascaded shadow maps
* \[ ] Asynchronous asset loading and a job system
* \[ ] Texture compression (BC7 or KTX2) with mipmaps
* \[ ] Profiling pass with Nsight or Radeon GPU Profiler and RenderDoc
* \[ ] Benchmarks and architecture notes

## Stretchs

* \[ ] Animation blending and morph targets
* \[ ] GPU-driven culling with Hi-Z and multi-draw indirect
* \[ ] Clustered forward lighting
* \[ ] Render graph with automatic barriers
* \[ ] Temporal anti-aliasing
* \[ ] Custom work-stealing job scheduler
* \[ ] Ray queries for shadows or ambient occlusion
* \[ ] Advance PBR extensions like clearcoat, sheen, iridescence, volume and transmission etc.

