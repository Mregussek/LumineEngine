# Lumine Engine - Rendering Architecture

## Overview

This document describes the architecture for a cross-platform rendering engine supporting both **DirectX 12** and **Vulkan** graphics APIs. The design prioritizes:

- **Performance**: Minimal abstraction overhead, cache-friendly data layouts, zero-cost abstractions where possible
- **Flexibility**: Easy to extend with new backends or rendering features
- **Maintainability**: Clean separation of concerns, well-defined interfaces, SOLID principles
- **Portability**: Platform-agnostic core with platform-specific backends
- **Explicit Control**: Expose modern GPU capabilities without hiding complexity

---

## Design Philosophy

### Why Abstract DX12 and Vulkan?

Both APIs share similar concepts (explicit memory management, command buffers, pipeline state objects), making abstraction natural. Key benefits:

1. **Single Codebase**: Write rendering logic once, run on Windows (DX12) and cross-platform (Vulkan)
2. **Platform Optimization**: Each backend can implement platform-specific optimizations
3. **Future-Proofing**: Easy to add new backends (Metal, WebGPU) without changing application code
4. **Testing**: Validate correctness across multiple implementations

### Abstraction Strategy

```
┌─────────────────────────────────────────────────────────────────────────┐
│  Thin Abstraction Layer - NOT a "lowest common denominator" API         │
│  - Expose capabilities of modern GPUs                                   │
│  - Use compile-time polymorphism where possible (templates, CRTP)       │
│  - Runtime polymorphism only at backend selection boundaries            │
│  - Backend-specific extensions available when needed                    │
└─────────────────────────────────────────────────────────────────────────┘
```

---

## Architecture Principles

### 1. Render Hardware Interface (RHI)

The RHI is a thin abstraction layer that unifies DX12 and Vulkan behind common interfaces. It exposes GPU functionality without hiding the explicit nature of modern APIs.

**Key Characteristics:**
- No hidden state or magic
- Explicit resource transitions
- Manual synchronization primitives
- Direct mapping to GPU concepts

### 2. Handle-Based Resources

All GPU resources are referenced through opaque handles rather than raw pointers:

```cpp
// Handles are type-safe wrappers around indices
struct BufferHandle  { u32 index; u32 generation; };
struct TextureHandle { u32 index; u32 generation; };
struct PipelineHandle { u32 index; u32 generation; };
```

Benefits:
- Backend-agnostic resource management
- Deferred destruction with frame-safe deletion
- Efficient resource lookups via slot maps
- ABA problem prevention via generation counters
- Cache-friendly contiguous storage

### 3. Command-Based Rendering

Rendering commands are recorded into command lists that can be built on multiple threads:

```cpp
// Thread 1                          // Thread 2
auto cmd1 = device->AllocateCmd();   auto cmd2 = device->AllocateCmd();
cmd1->BeginRenderPass(...);          cmd2->BeginRenderPass(...);
cmd1->DrawIndexed(...);              cmd2->DrawIndexed(...);
cmd1->EndRenderPass();               cmd2->EndRenderPass();

// Main thread - submit in order
device->Submit({cmd1, cmd2});
```

### 4. Frame Graph (Render Graph)

A directed acyclic graph manages resource lifetimes, synchronization barriers, and pass ordering:

```cpp
RenderGraph graph;

auto gbufferPass = graph.AddPass("GBuffer", [](RenderGraphBuilder& builder) {
    builder.WriteTexture(albedo, EAccess::ColorAttachment);
    builder.WriteTexture(normal, EAccess::ColorAttachment);
    builder.WriteTexture(depth, EAccess::DepthAttachment);
});

auto lightingPass = graph.AddPass("Lighting", [](RenderGraphBuilder& builder) {
    builder.ReadTexture(albedo, EAccess::ShaderRead);
    builder.ReadTexture(normal, EAccess::ShaderRead);
    builder.ReadTexture(depth, EAccess::ShaderRead);
    builder.WriteTexture(hdrColor, EAccess::ColorAttachment);
});

graph.Compile();  // Automatically inserts barriers, handles aliasing
graph.Execute(commandList);
```

---

## High-Level Architecture

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         Application Layer                               │
│              (Game Logic, Scene Management, ECS, UI)                    │
└─────────────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────────────┐
│                          Renderer Layer                                 │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐    │
│  │ RenderGraph │  │ RenderPasses│  │  Materials  │  │   Meshes    │    │
│  │   System    │  │ (Deferred,  │  │   Shaders   │  │  Geometry   │    │
│  │             │  │  Forward)   │  │  Pipelines  │  │   System    │    │
│  └─────────────┘  └─────────────┘  └─────────────┘  └─────────────┘    │
└─────────────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────────────┐
│                  Render Hardware Interface (RHI)                        │
│  ┌──────────┐ ┌──────────┐ ┌──────────┐ ┌──────────┐ ┌──────────┐      │
│  │  Device  │ │ Commands │ │Resources │ │Pipelines │ │  Sync    │      │
│  │  Queues  │ │  Lists   │ │ Memory   │ │ Shaders  │ │ Barriers │      │
│  └──────────┘ └──────────┘ └──────────┘ └──────────┘ └──────────┘      │
│  ┌──────────┐ ┌──────────┐ ┌──────────┐                                │
│  │Descriptor│ │ Swapchain│ │ Upload   │                                │
│  │  Sets    │ │          │ │ Manager  │                                │
│  └──────────┘ └──────────┘ └──────────┘                                │
└─────────────────────────────────────────────────────────────────────────┘
                                    │
                    ┌───────────────┴───────────────┐
                    ▼                               ▼
┌───────────────────────────────────┐ ┌───────────────────────────────────┐
│       DirectX 12 Backend          │ │         Vulkan Backend            │
│  ┌─────────────────────────────┐  │ │  ┌─────────────────────────────┐  │
│  │ DeviceDX12                  │  │ │  │ DeviceVk                    │  │
│  │ CommandListDX12             │  │ │  │ CommandBufferVk             │  │
│  │ ResourcesDX12               │  │ │  │ ResourcesVk                 │  │
│  │ PipelineStateDX12           │  │ │  │ PipelineStateVk             │  │
│  │ DescriptorHeapDX12          │  │ │  │ DescriptorSetVk             │  │
│  │ D3D12MA (Memory Allocator)  │  │ │  │ VMA (Memory Allocator)      │  │
│  └─────────────────────────────┘  │ │  └─────────────────────────────┘  │
└───────────────────────────────────┘ └───────────────────────────────────┘
                    │                               │
                    ▼                               ▼
            ┌───────────────┐               ┌───────────────┐
            │   D3D12 API   │               │  Vulkan API   │
            │   DXGI        │               │  VK_KHR_*     │
            └───────────────┘               └───────────────┘
```

---

## Document Index

| Document | Description |
|----------|-------------|
| [01-rhi-core.md](01-rhi-core.md) | RHI Core Types, Device, Queues, and Initialization |
| [02-resources.md](02-resources.md) | GPU Resource Management (Buffers, Textures, Views) |
| [03-commands.md](03-commands.md) | Command Recording, Submission, and Execution |
| [04-pipelines.md](04-pipelines.md) | Pipeline State Objects, Shaders, and Layouts |
| [05-synchronization.md](05-synchronization.md) | Fences, Semaphores, Barriers, and Frame Pacing |
| [06-memory.md](06-memory.md) | GPU Memory Allocation Strategies |
| [07-descriptors.md](07-descriptors.md) | Descriptor/Binding Model and Bindless Resources |
| [08-render-graph.md](08-render-graph.md) | Frame Graph System and Automatic Barriers |
| [09-threading.md](09-threading.md) | Multi-threaded Command Recording |
| [10-swapchain.md](10-swapchain.md) | Swapchain Management and Presentation |
| [11-shader-system.md](11-shader-system.md) | Shader Compilation and Reflection |
| [12-best-practices.md](12-best-practices.md) | Performance Guidelines and Common Patterns |

---

## Quick Reference: API Mapping

| RHI Concept | DirectX 12 | Vulkan |
|-------------|------------|--------|
| Device | `ID3D12Device` | `VkDevice` |
| Physical Device | `IDXGIAdapter` | `VkPhysicalDevice` |
| Queue | `ID3D12CommandQueue` | `VkQueue` |
| Command Allocator | `ID3D12CommandAllocator` | `VkCommandPool` |
| Command List | `ID3D12GraphicsCommandList` | `VkCommandBuffer` |
| Fence | `ID3D12Fence` | `VkFence` + `VkSemaphore` |
| Buffer | `ID3D12Resource` | `VkBuffer` |
| Texture | `ID3D12Resource` | `VkImage` |
| Texture View | `D3D12_CPU_DESCRIPTOR_HANDLE` | `VkImageView` |
| Render Target | `D3D12_CPU_DESCRIPTOR_HANDLE` (RTV) | `VkImageView` + `VkFramebuffer` |
| Depth Stencil | `D3D12_CPU_DESCRIPTOR_HANDLE` (DSV) | `VkImageView` |
| Sampler | `D3D12_CPU_DESCRIPTOR_HANDLE` | `VkSampler` |
| Pipeline State | `ID3D12PipelineState` | `VkPipeline` |
| Root Signature | `ID3D12RootSignature` | `VkPipelineLayout` |
| Descriptor Set | Descriptor Table | `VkDescriptorSet` |
| Shader | DXIL Bytecode | SPIR-V Bytecode |
| Swapchain | `IDXGISwapChain` | `VkSwapchainKHR` |

---

## Format Mapping

| RHI Format | DirectX 12 | Vulkan |
|------------|------------|--------|
| `RGBA8_UNORM` | `DXGI_FORMAT_R8G8B8A8_UNORM` | `VK_FORMAT_R8G8B8A8_UNORM` |
| `RGBA8_SRGB` | `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` | `VK_FORMAT_R8G8B8A8_SRGB` |
| `RGBA16_FLOAT` | `DXGI_FORMAT_R16G16B16A16_FLOAT` | `VK_FORMAT_R16G16B16A16_SFLOAT` |
| `RGBA32_FLOAT` | `DXGI_FORMAT_R32G32B32A32_FLOAT` | `VK_FORMAT_R32G32B32A32_SFLOAT` |
| `D32_FLOAT` | `DXGI_FORMAT_D32_FLOAT` | `VK_FORMAT_D32_SFLOAT` |
| `D24_UNORM_S8_UINT` | `DXGI_FORMAT_D24_UNORM_S8_UINT` | `VK_FORMAT_D24_UNORM_S8_UINT` |
| `BC7_UNORM` | `DXGI_FORMAT_BC7_UNORM` | `VK_FORMAT_BC7_UNORM_BLOCK` |

---
