# Best Practices and Performance Guidelines

## Overview

This document consolidates performance guidelines, common patterns, and anti-patterns for building high-performance rendering with the Lumine RHI abstraction.

---

## Frame Structure

### Optimal Frame Flow

```cpp
void RenderFrame() {
    // 1. Wait for previous frame N-2 to complete (triple buffering)
    m_FramePacer.BeginFrame();
    
    // 2. Update per-frame data (parallel with GPU work)
    UpdateTransforms();
    UpdateLights();
    CullVisibleObjects();
    
    // 3. Upload dynamic data
    m_StagingRing.BeginFrame();
    UploadDynamicBuffers();
    
    // 4. Build render graph
    m_RenderGraph.BeginFrame();
    SetupRenderPasses();
    m_RenderGraph.Compile();
    
    // 5. Record commands (can be parallel)
    auto* cmdList = m_CommandAllocator.GetCommandList();
    cmdList->Begin();
    m_RenderGraph.Execute(cmdList);
    cmdList->End();
    
    // 6. Submit and present
    m_FramePacer.EndFrame(m_GraphicsQueue, cmdList);
}
```

### Frame Pipelining

```

                        Triple Buffering Timeline                        
                                                                          
  Frame N-2   
  GPU                
              
                                                                          
  Frame N-1   
  GPU                    
              
                                                                          
  Frame N     
  CPU                                  
  GPU                                        
              
                                                                          
  Time 

```

---

## Resource Management

### Buffer Upload Strategies

```cpp
// Pattern 1: Ring buffer for small, frequent updates
class PerFrameUploadBuffer {
    BufferHandle    m_Buffer;
    u64             m_FrameOffset[3];
    u64             m_FrameSize;
    void*           m_MappedPtr;
    
    void* Allocate(u64 size, u64 alignment = 256) {
        u64& offset = m_FrameOffset[m_FrameIndex];
        offset = AlignUp(offset, alignment);
        
        void* ptr = static_cast<u8*>(m_MappedPtr) + offset;
        offset += size;
        return ptr;
    }
};

// Pattern 2: Staging buffer with copy for large uploads
void UploadLargeTexture(ICommandList* cmd, TextureHandle dst, 
                         const void* data, u64 size) {
    // Allocate staging buffer
    auto staging = m_StagingPool.Allocate(size);
    std::memcpy(staging.cpuPtr, data, size);
    
    // Barrier: undefined -> copy dst
    cmd->Barrier({}, {}, {{
        .texture = dst,
        .oldState = EResourceState::Undefined,
        .newState = EResourceState::CopyDst,
    }});
    
    // Copy
    cmd->CopyBufferToTexture(staging.buffer, staging.offset, dst, {});
    
    // Barrier: copy dst -> shader read
    cmd->Barrier({}, {}, {{
        .texture = dst,
        .oldState = EResourceState::CopyDst,
        .newState = EResourceState::ShaderRead,
    }});
}
```

### Memory Budgeting

```cpp
struct MemoryBudget {
    u64 gpuLocalBudget;         // Fast VRAM
    u64 uploadBudget;           // CPU-visible, write-combined
    u64 readbackBudget;         // CPU-visible, cached
    
    static MemoryBudget DefaultFor4GB() {
        return {
            .gpuLocalBudget = 3ULL * 1024 * 1024 * 1024,  // 3 GB
            .uploadBudget = 256 * 1024 * 1024,             // 256 MB
            .readbackBudget = 64 * 1024 * 1024,            // 64 MB
        };
    }
};

// Monitor usage
void CheckMemoryPressure(IDevice* device) {
    auto usage = device->GetMemoryUsage();
    
    if (usage.gpuLocal > m_Budget.gpuLocalBudget * 0.9) {
        LUMINE_WARN("GPU memory pressure: {}% used", 
            usage.gpuLocal * 100 / m_Budget.gpuLocalBudget);
        TriggerResourceEviction();
    }
}
```

---

## Draw Call Optimization

### Batching Strategies

```cpp
// Pattern 1: Instance ID for material indexing
struct InstanceData {
    float4x4    worldMatrix;
    u32         materialIndex;
    u32         objectId;
    float2      _padding;
};

// Single draw call for many objects
void DrawBatch(ICommandList* cmd, const Batch& batch) {
    cmd->SetVertexBuffer(0, batch.vertexBuffer);
    cmd->SetVertexBuffer(1, batch.instanceBuffer);
    cmd->SetIndexBuffer(batch.indexBuffer, EIndexType::U32);
    
    // One draw for all instances
    cmd->DrawIndexedInstanced(
        batch.indexCount,
        batch.instanceCount,
        batch.indexOffset,
        batch.vertexOffset,
        batch.firstInstance
    );
}

// Pattern 2: Indirect drawing for GPU-driven
struct IndirectDrawCommand {
    u32 indexCount;
    u32 instanceCount;
    u32 firstIndex;
    i32 vertexOffset;
    u32 firstInstance;
};

void DrawIndirect(ICommandList* cmd, BufferHandle indirectBuffer, 
                  u32 drawCount) {
    cmd->DrawIndexedIndirect(indirectBuffer, 0, drawCount, 
                              sizeof(IndirectDrawCommand));
}
```

### State Change Minimization

```cpp
// Sort draw calls to minimize state changes
struct DrawKey {
    u64 pipelineId : 16;
    u64 materialId : 16;
    u64 meshId : 16;
    u64 depth : 16;        // For front-to-back sorting
    
    bool operator<(const DrawKey& other) const {
        return *reinterpret_cast<const u64*>(this) < 
               *reinterpret_cast<const u64*>(&other);
    }
};

void SortAndRenderDrawCalls(ICommandList* cmd, 
                             std::vector<DrawCall>& draws) {
    // Sort by state
    std::sort(draws.begin(), draws.end(), 
        [](const auto& a, const auto& b) { return a.key < b.key; });
    
    PipelineHandle currentPipeline;
    
    for (const auto& draw : draws) {
        if (draw.pipeline != currentPipeline) {
            cmd->SetPipeline(draw.pipeline);
            currentPipeline = draw.pipeline;
        }
        
        // Push constants are cheap
        cmd->PushConstants(EShaderStage::Vertex | EShaderStage::Pixel,
            0, sizeof(draw.pushData), &draw.pushData);
        
        cmd->DrawIndexed(draw.indexCount, 1, draw.indexOffset, 0, 0);
    }
}
```

---

## Barrier Optimization

### Barrier Batching

```cpp
// BAD: Individual barriers
for (const auto& texture : textures) {
    cmd->Barrier({}, {}, {{ texture, oldState, newState }});
}

// GOOD: Batched barriers
std::vector<TextureBarrier> barriers;
for (const auto& texture : textures) {
    barriers.push_back({ texture, oldState, newState });
}
cmd->Barrier({}, {}, barriers);
```

### Split Barriers

```cpp
// For async work: split barrier for overlap
void AsyncTextureLoad(ICommandList* uploadCmd, ICommandList* graphicsCmd,
                      TextureHandle texture) {
    // On upload queue: signal barrier start
    uploadCmd->Barrier({}, {}, {{
        .texture = texture,
        .oldState = EResourceState::CopyDst,
        .newState = EResourceState::ShaderRead,
        .flags = EBarrierFlags::BeginOnly,  // Start transition
    }});
    
    // Queue sync happens here...
    
    // On graphics queue: complete barrier
    graphicsCmd->Barrier({}, {}, {{
        .texture = texture,
        .oldState = EResourceState::CopyDst,
        .newState = EResourceState::ShaderRead,
        .flags = EBarrierFlags::EndOnly,    // Complete transition
    }});
}
```

---

## Pipeline Optimization

### Pipeline Caching

```cpp
class PipelineCache {
public:
    [[nodiscard]] PipelineHandle GetOrCreate(
        const GraphicsPipelineCreateInfo& info) {
        
        u64 hash = HashPipelineInfo(info);
        
        {
            std::shared_lock lock(m_Mutex);
            auto it = m_Cache.find(hash);
            if (it != m_Cache.end()) {
                return it->second;
            }
        }
        
        // Create new pipeline
        auto pipeline = m_Device->CreateGraphicsPipeline(info).value();
        
        {
            std::unique_lock lock(m_Mutex);
            m_Cache[hash] = pipeline;
        }
        
        return pipeline;
    }
    
    void SaveToFile(const std::filesystem::path& path) {
        // Serialize pipeline cache for faster startup
        auto cacheBlob = m_Device->GetPipelineCacheBlob();
        WriteBinaryFile(path, cacheBlob);
    }
    
    void LoadFromFile(const std::filesystem::path& path) {
        if (std::filesystem::exists(path)) {
            auto blob = ReadBinaryFile(path);
            m_Device->SetPipelineCacheBlob(blob);
        }
    }

private:
    IDevice*                                m_Device = nullptr;
    std::shared_mutex                       m_Mutex;
    std::unordered_map<u64, PipelineHandle> m_Cache;
};
```

### Async Pipeline Compilation

```cpp
void PrecompilePipelines(ThreadPool& threadPool) {
    std::vector<std::future<void>> futures;
    
    for (const auto& variant : m_PipelineVariants) {
        futures.push_back(threadPool.Submit([this, &variant] {
            // Pipeline creation is thread-safe
            auto pipeline = m_Device->CreateGraphicsPipeline(variant);
            
            std::lock_guard lock(m_Mutex);
            m_CompiledPipelines[variant.hash] = pipeline.value();
        }));
    }
    
    // Wait for all to complete
    for (auto& f : futures) f.get();
}
```

---

## Shader Optimization

### Occupancy Considerations

```hlsl
// Consider register pressure and occupancy
// Use half precision where possible

// BAD: Full precision everywhere
float4 ProcessVertex(float4 position, float4 normal, float4 tangent) {
    float4 worldPos = mul(g_WorldMatrix, position);
    float4 worldNormal = mul(g_NormalMatrix, normal);
    // ...
}

// GOOD: Mixed precision
min16float4 ProcessVertex(float4 position, min16float4 normal, 
                          min16float4 tangent) {
    float4 worldPos = mul(g_WorldMatrix, position);  // Keep position full
    min16float4 worldNormal = (min16float4)mul(g_NormalMatrix, normal);
    // ...
}
```

### Wave Intrinsics

```hlsl
// Use wave operations for reduction
float WaveSum(float value) {
    return WaveActiveSum(value);
}

// Ballot for divergent conditions
bool AnyPixelNeedsAlpha() {
    bool needsAlpha = material.hasAlpha;
    return WaveActiveAnyTrue(needsAlpha);
}

// Optimized prefix sum
uint CompactBuffer(uint inputIndex, bool valid) {
    uint mask = WaveActiveBallot(valid).x;
    uint compactIndex = WavePrefixCountBits(mask);
    
    if (valid) {
        g_OutputBuffer[compactIndex] = g_InputBuffer[inputIndex];
    }
    
    return WaveActiveCountBits(mask);
}
```

---

## Common Anti-Patterns

### Resource Creation

```cpp
//  BAD: Creating resources per-frame
void RenderFrame() {
    auto tempBuffer = device->CreateBuffer({...});  // Creates new buffer!
    // ...
    device->DestroyBuffer(tempBuffer);  // Wasteful!
}

//  GOOD: Pooled resources
void RenderFrame() {
    auto tempBuffer = m_TransientPool.GetBuffer(size);
    // ... use buffer ...
    // Automatically returned to pool at frame end
}
```

### Synchronization

```cpp
//  BAD: GPU stall per operation
for (const auto& upload : uploads) {
    cmd->CopyBuffer(src, dst);
    queue->Submit(cmd);
    device->WaitIdle();  // Stalls GPU!
}

//  GOOD: Batch and pipeline
cmd->Begin();
for (const auto& upload : uploads) {
    cmd->CopyBuffer(src, dst);
}
cmd->End();
queue->Submit(cmd, fence, fenceValue);
// Continue CPU work, wait only when needed
`

### Barrier Overuse

```cpp
//  BAD: Barrier after every draw
for (const auto& draw : draws) {
    cmd->Draw(...);
    cmd->Barrier(...);  // Unnecessary!
}

//  GOOD: Let render graph handle barriers
graph.AddPass("Opaque", ERenderGraphPassType::Graphics,
    [&](RenderGraphPassBuilder& b) { /* setup */ },
    [&](ICommandList* cmd, auto&) {
        for (const auto& draw : draws) {
            cmd->Draw(...);  // No manual barriers
        }
    });
```

---

## Performance Checklist

### Frame Time Budget (60 FPS = 16.67ms)

| Category | Target | Notes |
|----------|--------|-------|
| CPU Game Logic | 4ms | Update, physics, AI |
| CPU Render Prep | 2ms | Culling, sorting, commands |
| GPU Shadow | 2ms | Cascaded shadow maps |
| GPU GBuffer | 2ms | Geometry pass |
| GPU Lighting | 3ms | Deferred + shadows |
| GPU Post-Process | 2ms | Bloom, tonemap, AA |
| Present | 1ms | Sync, present |

### Memory Targets

| Resource Type | Budget | Notes |
|---------------|--------|-------|
| Textures | 2 GB | Streaming priority |
| Meshes | 512 MB | LOD selection |
| Buffers | 256 MB | Uniforms, instances |
| Render Targets | 512 MB | Resolution dependent |
| Upload Heap | 256 MB | Per-frame ring |

### Draw Call Targets

| Platform | Max Draws | Instancing |
|----------|-----------|------------|
| PC High | 5000 | Heavy |
| PC Low | 2000 | Heavy |
| Console | 3000 | Heavy |
| Mobile | 500 | Required |

---

## Debugging and Profiling

### GPU Profiling

```cpp
// Use debug labels and timing queries
void ProfiledPass(ICommandList* cmd, const char* name) {
    cmd->BeginDebugLabel(name);
    cmd->BeginTimingQuery(m_TimingQueryPool, m_QueryIndex);
    
    // Render work...
    
    cmd->EndTimingQuery(m_TimingQueryPool, m_QueryIndex);
    cmd->EndDebugLabel();
}

// Read timing results (2 frames later)
void DisplayTimings() {
    auto results = device->GetTimingQueryResults(m_TimingQueryPool);
    for (const auto& [name, time] : results) {
        ImGui::Text("%s: %.2f ms", name.c_str(), time * 1000.0);
    }
}
```

### Validation Layers

```cpp
// Enable in debug builds
DeviceCreateInfo CreateDebugDevice() {
    return {
        .enableValidation = true,
        .enableGpuValidation = true,  // Slower but catches more
        .enableSynchronizationValidation = true,
        .breakOnError = true,
        .messageCallback = [](ESeverity s, const char* msg) {
            if (s >= ESeverity::Error) {
                LUMINE_ERROR("GPU: {}", msg);
                __debugbreak();
            }
        },
    };
}
```

---

## Summary: Golden Rules

1. **Batch everything** - Draw calls, barriers, descriptor updates
2. **Pipeline early** - Triple buffer, async compute, parallel recording
3. **Minimize state changes** - Sort by pipeline, material, mesh
4. **Use bindless** - Eliminate descriptor set switching
5. **Trust the render graph** - Automatic barriers and resource lifetime
6. **Profile continuously** - GPU timing, frame analysis
7. **Cache aggressively** - Pipelines, shaders, descriptors
8. **Pool resources** - Transient allocators, ring buffers
9. **Avoid CPU-GPU sync** - Never WaitIdle in hot paths
10. **Know your platform** - Memory, bandwidth, feature limits

---

## Additional Resources

- [01-rhi-core.md](01-rhi-core.md) - Core types and device
- [02-resources.md](02-resources.md) - Buffer and texture management
- [03-commands.md](03-commands.md) - Command recording
- [04-pipelines.md](04-pipelines.md) - Pipeline state objects
- [05-synchronization.md](05-synchronization.md) - Fences and barriers
- [06-memory.md](06-memory.md) - Memory allocation
- [07-descriptors.md](07-descriptors.md) - Descriptor binding
- [08-render-graph.md](08-render-graph.md) - Frame graph system
- [09-threading.md](09-threading.md) - Multi-threaded recording
- [10-swapchain.md](10-swapchain.md) - Presentation
- [11-shader-system.md](11-shader-system.md) - Shader compilation

---

*This architecture documentation provides a foundation for building a production-quality rendering engine supporting both DirectX 12 and Vulkan backends.*
