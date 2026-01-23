# Command Recording and Submission

## Overview

This document describes the command recording system that allows efficient multi-threaded rendering. Commands are recorded into command lists that can be built in parallel and submitted to GPU queues.

---

## Command Architecture

```

                        Application Thread(s)                            
                                                                         
                        
   CommandList 1   CommandList 2   CommandList 3                  
   (Thread 1)      (Thread 2)      (Thread 3)                     
                        
                                                                     

                                            
                                            

                           Submit Queue                                  
  
    CommandList 1    CommandList 2    CommandList 3                 
  

                                    
                                    

                           GPU Queue                                     
           (Graphics / Compute / Transfer)                               

```

---

## Command List Interface

### ICommandList

```cpp
class ICommandList {
public:
    virtual ~ICommandList() = default;
    
    // === Lifecycle ===
    virtual void Begin() = 0;
    virtual void End() = 0;
    virtual void Reset() = 0;
    
    // === Render Pass ===
    virtual void BeginRenderPass(const RenderPassBeginInfo& info) = 0;
    virtual void EndRenderPass() = 0;
    virtual void NextSubpass() = 0;
    
    // === Pipeline Binding ===
    virtual void SetPipeline(PipelineHandle pipeline) = 0;
    
    // === Viewport and Scissor ===
    virtual void SetViewport(const Viewport& viewport) = 0;
    virtual void SetViewports(std::span<const Viewport> viewports) = 0;
    virtual void SetScissor(const Scissor& scissor) = 0;
    virtual void SetScissors(std::span<const Scissor> scissors) = 0;
    
    // === Vertex and Index Buffers ===
    virtual void SetVertexBuffer(u32 binding, BufferHandle buffer, u64 offset = 0) = 0;
    virtual void SetVertexBuffers(u32 firstBinding, std::span<const BufferHandle> buffers,
                                  std::span<const u64> offsets = {}) = 0;
    virtual void SetIndexBuffer(BufferHandle buffer, u64 offset = 0, 
                                EIndexType indexType = EIndexType::Uint32) = 0;
    
    // === Descriptor Binding ===
    virtual void SetDescriptorSet(u32 set, DescriptorSetHandle descriptorSet,
                                  std::span<const u32> dynamicOffsets = {}) = 0;
    virtual void PushConstants(EShaderStage stages, u32 offset, u32 size, const void* data) = 0;
    
    // === Draw Commands ===
    virtual void Draw(u32 vertexCount, u32 instanceCount = 1, 
                      u32 firstVertex = 0, u32 firstInstance = 0) = 0;
    virtual void DrawIndexed(u32 indexCount, u32 instanceCount = 1,
                             u32 firstIndex = 0, i32 vertexOffset = 0, 
                             u32 firstInstance = 0) = 0;
    virtual void DrawIndirect(BufferHandle buffer, u64 offset, u32 drawCount, 
                              u32 stride = sizeof(DrawIndirectCommand)) = 0;
    virtual void DrawIndexedIndirect(BufferHandle buffer, u64 offset, u32 drawCount,
                                     u32 stride = sizeof(DrawIndexedIndirectCommand)) = 0;
    
    // === Compute Commands ===
    virtual void Dispatch(u32 groupCountX, u32 groupCountY, u32 groupCountZ) = 0;
    virtual void DispatchIndirect(BufferHandle buffer, u64 offset) = 0;
    
    // === Copy Commands ===
    virtual void CopyBuffer(BufferHandle src, BufferHandle dst,
                            std::span<const BufferCopyRegion> regions) = 0;
    virtual void CopyBufferToTexture(BufferHandle src, TextureHandle dst,
                                     std::span<const BufferTextureCopyRegion> regions) = 0;
    virtual void CopyTextureToBuffer(TextureHandle src, BufferHandle dst,
                                     std::span<const BufferTextureCopyRegion> regions) = 0;
    virtual void CopyTexture(TextureHandle src, TextureHandle dst,
                             std::span<const TextureCopyRegion> regions) = 0;
    virtual void BlitTexture(TextureHandle src, TextureHandle dst,
                             const TextureBlitRegion& region, EFilter filter) = 0;
    
    // === Resource Barriers ===
    virtual void ResourceBarrier(const ResourceBarrier& barrier) = 0;
    virtual void ResourceBarriers(std::span<const ResourceBarrier> barriers) = 0;
    
    // === Clear Commands ===
    virtual void ClearColorAttachment(u32 attachmentIndex, const ClearColor& color,
                                      std::span<const ClearRect> rects = {}) = 0;
    virtual void ClearDepthStencilAttachment(f32 depth, u8 stencil,
                                             bool clearDepth, bool clearStencil,
                                             std::span<const ClearRect> rects = {}) = 0;
    
    // === Debug ===
    virtual void BeginDebugLabel(std::string_view label, const f32 color[4] = nullptr) = 0;
    virtual void EndDebugLabel() = 0;
    virtual void InsertDebugLabel(std::string_view label, const f32 color[4] = nullptr) = 0;
    
    // === Query ===
    [[nodiscard]] virtual EQueueType GetQueueType() const = 0;
    [[nodiscard]] virtual bool IsRecording() const = 0;
};
```

---

## Render Pass

### Render Pass Configuration

```cpp
struct ColorAttachment {
    TextureHandle       texture;
    u32                 mipLevel = 0;
    u32                 arrayLayer = 0;
    ELoadOp             loadOp = ELoadOp::Clear;
    EStoreOp            storeOp = EStoreOp::Store;
    ClearColor          clearValue = { 0.0f, 0.0f, 0.0f, 1.0f };
    
    // For MSAA resolve
    TextureHandle       resolveTexture = {};
    u32                 resolveMipLevel = 0;
    u32                 resolveArrayLayer = 0;
};

struct DepthStencilAttachment {
    TextureHandle       texture;
    u32                 mipLevel = 0;
    u32                 arrayLayer = 0;
    ELoadOp             depthLoadOp = ELoadOp::Clear;
    EStoreOp            depthStoreOp = EStoreOp::Store;
    ELoadOp             stencilLoadOp = ELoadOp::DontCare;
    EStoreOp            stencilStoreOp = EStoreOp::DontCare;
    f32                 clearDepth = 1.0f;
    u8                  clearStencil = 0;
    bool                readOnlyDepth = false;
    bool                readOnlyStencil = false;
};

struct RenderPassBeginInfo {
    std::span<const ColorAttachment>    colorAttachments;
    const DepthStencilAttachment*       depthStencilAttachment = nullptr;
    u32                                 renderAreaX = 0;
    u32                                 renderAreaY = 0;
    u32                                 renderAreaWidth = 0;
    u32                                 renderAreaHeight = 0;
};

enum class ELoadOp : u8 {
    Load,       // Preserve existing contents
    Clear,      // Clear to specified value
    DontCare,   // Contents undefined (fastest)
};

enum class EStoreOp : u8 {
    Store,      // Write results to memory
    DontCare,   // Contents may be discarded (fastest for transient)
};
```

### Clear Values

```cpp
struct ClearColor {
    union {
        f32 float32[4];
        i32 int32[4];
        u32 uint32[4];
    };
    
    static ClearColor Float(f32 r, f32 g, f32 b, f32 a = 1.0f) {
        return ClearColor{ .float32 = { r, g, b, a } };
    }
    
    static ClearColor Black() { return Float(0.0f, 0.0f, 0.0f, 1.0f); }
    static ClearColor White() { return Float(1.0f, 1.0f, 1.0f, 1.0f); }
    static ClearColor Cornflower() { return Float(0.392f, 0.584f, 0.929f, 1.0f); }
};

struct ClearRect {
    i32     x, y;
    u32     width, height;
    u32     baseArrayLayer = 0;
    u32     layerCount = 1;
};
```

---

## Viewport and Scissor

```cpp
struct Viewport {
    f32     x = 0.0f;
    f32     y = 0.0f;
    f32     width = 0.0f;
    f32     height = 0.0f;
    f32     minDepth = 0.0f;
    f32     maxDepth = 1.0f;
    
    static Viewport FromSize(u32 w, u32 h) {
        return Viewport{ 0.0f, 0.0f, static_cast<f32>(w), static_cast<f32>(h) };
    }
};

struct Scissor {
    i32     x = 0;
    i32     y = 0;
    u32     width = 0;
    u32     height = 0;
    
    static Scissor FromSize(u32 w, u32 h) {
        return Scissor{ 0, 0, w, h };
    }
};
```

---

## Draw Commands

### Direct Drawing

```cpp
// Non-indexed draw
cmd->Draw(
    vertexCount,    // Number of vertices
    instanceCount,  // Number of instances
    firstVertex,    // Offset to first vertex
    firstInstance   // Offset to first instance
);

// Indexed draw
cmd->DrawIndexed(
    indexCount,     // Number of indices
    instanceCount,  // Number of instances
    firstIndex,     // Offset into index buffer
    vertexOffset,   // Added to each index
    firstInstance   // Offset to first instance
);
```

### Indirect Drawing

```cpp
struct DrawIndirectCommand {
    u32     vertexCount;
    u32     instanceCount;
    u32     firstVertex;
    u32     firstInstance;
};

struct DrawIndexedIndirectCommand {
    u32     indexCount;
    u32     instanceCount;
    u32     firstIndex;
    i32     vertexOffset;
    u32     firstInstance;
};

// GPU-driven rendering
cmd->DrawIndirect(
    indirectBuffer,     // Buffer containing DrawIndirectCommand(s)
    offset,             // Byte offset into buffer
    drawCount,          // Number of draws
    stride              // Bytes between commands
);

// With count buffer (variable draw count)
cmd->DrawIndirectCount(
    indirectBuffer,
    indirectOffset,
    countBuffer,        // Buffer containing draw count
    countOffset,
    maxDrawCount,
    stride
);
```

---

## Copy Operations

### Buffer Copies

```cpp
struct BufferCopyRegion {
    u64     srcOffset = 0;
    u64     dstOffset = 0;
    u64     size = 0;
};

// Copy entire buffer
cmd->CopyBuffer(srcBuffer, dstBuffer, {{
    .srcOffset = 0,
    .dstOffset = 0,
    .size = bufferSize
}});
```

### Buffer-Texture Copies

```cpp
struct BufferTextureCopyRegion {
    u64     bufferOffset = 0;
    u32     bufferRowLength = 0;    // 0 = tightly packed
    u32     bufferImageHeight = 0;  // 0 = tightly packed
    
    u32     textureOffsetX = 0;
    u32     textureOffsetY = 0;
    u32     textureOffsetZ = 0;
    u32     textureWidth = 0;
    u32     textureHeight = 0;
    u32     textureDepth = 1;
    u32     textureMipLevel = 0;
    u32     textureArrayLayer = 0;
    u32     textureArrayLayerCount = 1;
    ETextureAspect aspect = ETextureAspect::Color;
};

// Upload texture from staging buffer
cmd->CopyBufferToTexture(stagingBuffer, texture, {{
    .bufferOffset = 0,
    .textureWidth = width,
    .textureHeight = height,
    .textureMipLevel = 0,
}});
```

### Texture Copies

```cpp
struct TextureCopyRegion {
    u32     srcOffsetX = 0, srcOffsetY = 0, srcOffsetZ = 0;
    u32     srcMipLevel = 0;
    u32     srcArrayLayer = 0;
    
    u32     dstOffsetX = 0, dstOffsetY = 0, dstOffsetZ = 0;
    u32     dstMipLevel = 0;
    u32     dstArrayLayer = 0;
    
    u32     width = 0, height = 0, depth = 1;
    u32     arrayLayerCount = 1;
};

struct TextureBlitRegion {
    i32     srcOffsets[2][3];   // Min/max corners
    u32     srcMipLevel = 0;
    u32     srcArrayLayer = 0;
    
    i32     dstOffsets[2][3];   // Min/max corners
    u32     dstMipLevel = 0;
    u32     dstArrayLayer = 0;
    
    u32     arrayLayerCount = 1;
    ETextureAspect aspect = ETextureAspect::Color;
};
```

---

## Resource Barriers

### Barrier Types

```cpp
enum class EBarrierType : u8 {
    Transition,     // State transition
    UAV,            // UAV read-after-write
    Aliasing,       // Memory aliasing
};

struct BufferBarrier {
    BufferHandle    buffer;
    EResourceState  stateBefore;
    EResourceState  stateAfter;
    EQueueType      srcQueue = EQueueType::Graphics;  // For queue ownership
    EQueueType      dstQueue = EQueueType::Graphics;
};

struct TextureBarrier {
    TextureHandle   texture;
    EResourceState  stateBefore;
    EResourceState  stateAfter;
    u32             baseMipLevel = 0;
    u32             mipLevelCount = ~0u;
    u32             baseArrayLayer = 0;
    u32             arrayLayerCount = ~0u;
    ETextureAspect  aspect = ETextureAspect::Color;
    EQueueType      srcQueue = EQueueType::Graphics;
    EQueueType      dstQueue = EQueueType::Graphics;
};

struct MemoryBarrier {
    EResourceState  stateBefore;
    EResourceState  stateAfter;
};

struct ResourceBarrier {
    EBarrierType                        type = EBarrierType::Transition;
    std::variant<BufferBarrier, 
                 TextureBarrier, 
                 MemoryBarrier>         barrier;
};
```

### Barrier Usage

```cpp
// Transition texture for shader read
cmd->ResourceBarrier({
    .type = EBarrierType::Transition,
    .barrier = TextureBarrier{
        .texture = albedoTexture,
        .stateBefore = EResourceState::CopyDst,
        .stateAfter = EResourceState::ShaderRead,
    }
});

// Batch multiple barriers
cmd->ResourceBarriers({
    { .type = EBarrierType::Transition,
      .barrier = TextureBarrier{ gbufferAlbedo, EResourceState::RenderTarget, EResourceState::ShaderRead }},
    { .type = EBarrierType::Transition,
      .barrier = TextureBarrier{ gbufferNormal, EResourceState::RenderTarget, EResourceState::ShaderRead }},
    { .type = EBarrierType::Transition,
      .barrier = TextureBarrier{ gbufferDepth, EResourceState::DepthWrite, EResourceState::DepthRead }},
});

// UAV barrier (ensure previous writes complete before next dispatch)
cmd->ResourceBarrier({
    .type = EBarrierType::UAV,
    .barrier = BufferBarrier{ computeBuffer, EResourceState::ShaderWrite, EResourceState::ShaderWrite }
});
```

---

## Command Allocator Pool

### Efficient Command List Allocation

```cpp
class CommandAllocatorPool {
public:
    void Initialize(IDevice* device, EQueueType queueType, u32 poolSize) {
        m_Device = device;
        m_QueueType = queueType;
        
        // Pre-allocate command allocators per frame
        for (u32 frame = 0; frame < FrameCount; frame++) {
            for (u32 i = 0; i < poolSize; i++) {
                m_Allocators[frame].push_back(CreateAllocator());
            }
        }
    }
    
    [[nodiscard]] ICommandList* Allocate(u32 frameIndex) {
        std::lock_guard lock(m_Mutex);
        
        auto& pool = m_Allocators[frameIndex];
        auto& used = m_UsedAllocators[frameIndex];
        
        if (pool.empty()) {
            pool.push_back(CreateAllocator());
        }
        
        auto* allocator = pool.back();
        pool.pop_back();
        used.push_back(allocator);
        
        ICommandList* cmd = allocator->GetCommandList();
        cmd->Reset();
        return cmd;
    }
    
    void ResetFrame(u32 frameIndex) {
        std::lock_guard lock(m_Mutex);
        
        // Return used allocators to pool
        auto& pool = m_Allocators[frameIndex];
        auto& used = m_UsedAllocators[frameIndex];
        
        for (auto* allocator : used) {
            allocator->Reset();  // Reset for reuse
            pool.push_back(allocator);
        }
        used.clear();
    }

private:
    static constexpr u32 FrameCount = 3;
    
    IDevice*                                m_Device = nullptr;
    EQueueType                              m_QueueType;
    std::mutex                              m_Mutex;
    std::array<std::vector<CommandAllocator*>, FrameCount>  m_Allocators;
    std::array<std::vector<CommandAllocator*>, FrameCount>  m_UsedAllocators;
};
```

---

## Submission

### Queue Submission

```cpp
// Simple submission
queue->Submit(cmdList);

// Advanced submission with synchronization
QueueSubmitInfo submitInfo{};
submitInfo.commandLists = { cmd1, cmd2 };
submitInfo.waitFences = { previousFrameFence };
submitInfo.waitValues = { previousFrameValue };
submitInfo.signalFence = currentFrameFence;
submitInfo.signalValue = currentFrameValue;

queue->Submit(submitInfo);
```

### Frame Submission Pattern

```cpp
void Renderer::RenderFrame() {
    // Wait for frame N-2 to complete (triple buffering)
    m_Device->WaitForFence(m_FrameFence, m_FrameFenceValues[m_FrameIndex]);
    
    m_Device->BeginFrame();
    
    // Record commands (potentially multi-threaded)
    auto* cmd = m_Device->AllocateCommandList(EQueueType::Graphics);
    cmd->Begin();
    
    // ... record rendering commands ...
    
    cmd->End();
    
    // Submit with synchronization
    QueueSubmitInfo submit{};
    submit.commandLists = { cmd };
    submit.waitFences = { m_ImageAcquiredSemaphore };  // Wait for swapchain
    submit.signalFence = m_FrameFence;
    submit.signalValue = ++m_CurrentFenceValue;
    
    m_GraphicsQueue->Submit(submit);
    m_FrameFenceValues[m_FrameIndex] = m_CurrentFenceValue;
    
    // Present
    m_GraphicsQueue->Present(m_Swapchain);
    
    m_Device->EndFrame();
    m_FrameIndex = (m_FrameIndex + 1) % FrameCount;
}
```

---

## Debug Labels

### GPU Profiling Integration

```cpp
// Hierarchical debug labels
cmd->BeginDebugLabel("Shadow Pass", { 0.5f, 0.5f, 0.0f, 1.0f });

for (const auto& light : lights) {
    cmd->BeginDebugLabel(std::format("Light {}", light.id).c_str());
    // ... render shadow map ...
    cmd->EndDebugLabel();
}

cmd->EndDebugLabel();

// Single marker
cmd->InsertDebugLabel("Start Culling");
```

### RAII Debug Scope

```cpp
class DebugScope {
public:
    DebugScope(ICommandList* cmd, std::string_view label, 
               std::array<f32, 4> color = {1.0f, 1.0f, 1.0f, 1.0f})
        : m_Cmd(cmd) {
        m_Cmd->BeginDebugLabel(label, color.data());
    }
    
    ~DebugScope() {
        m_Cmd->EndDebugLabel();
    }
    
    DebugScope(const DebugScope&) = delete;
    DebugScope& operator=(const DebugScope&) = delete;
    
private:
    ICommandList* m_Cmd;
};

#define DEBUG_SCOPE(cmd, label) DebugScope _debugScope##__LINE__(cmd, label)

// Usage
void RenderGBuffer(ICommandList* cmd) {
    DEBUG_SCOPE(cmd, "GBuffer Pass");
    // ...
}
```

---

## Backend Implementation

### DirectX 12

```cpp
namespace dx12 {

class CommandListDX12 final : public ICommandList {
public:
    void Initialize(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type);
    
    void Begin() override {
        m_Allocator->Reset();
        m_CommandList->Reset(m_Allocator.Get(), nullptr);
        m_IsRecording = true;
    }
    
    void End() override {
        m_CommandList->Close();
        m_IsRecording = false;
    }
    
    void BeginRenderPass(const RenderPassBeginInfo& info) override {
        // Convert to D3D12 render pass or manual barriers + OMSetRenderTargets
        std::vector<D3D12_RENDER_PASS_RENDER_TARGET_DESC> rtDescs;
        // ... setup descriptors ...
        
        m_CommandList->BeginRenderPass(
            static_cast<UINT>(rtDescs.size()),
            rtDescs.data(),
            dsDesc ? &*dsDesc : nullptr,
            D3D12_RENDER_PASS_FLAG_NONE
        );
    }
    
    void DrawIndexed(u32 indexCount, u32 instanceCount,
                     u32 firstIndex, i32 vertexOffset, 
                     u32 firstInstance) override {
        m_CommandList->DrawIndexedInstanced(
            indexCount, instanceCount, 
            firstIndex, vertexOffset, firstInstance
        );
    }

private:
    ComPtr<ID3D12GraphicsCommandList7>  m_CommandList;
    ComPtr<ID3D12CommandAllocator>      m_Allocator;
    bool                                m_IsRecording = false;
};

} // namespace dx12
```

### Vulkan

```cpp
namespace vk {

class CommandListVk final : public ICommandList {
public:
    void Initialize(VkDevice device, VkCommandPool pool);
    
    void Begin() override {
        vkResetCommandBuffer(m_CommandBuffer, 0);
        
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        
        vkBeginCommandBuffer(m_CommandBuffer, &beginInfo);
        m_IsRecording = true;
    }
    
    void End() override {
        vkEndCommandBuffer(m_CommandBuffer);
        m_IsRecording = false;
    }
    
    void BeginRenderPass(const RenderPassBeginInfo& info) override {
        // Dynamic rendering (VK_KHR_dynamic_rendering)
        VkRenderingInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        renderingInfo.renderArea = { 
            { static_cast<i32>(info.renderAreaX), static_cast<i32>(info.renderAreaY) },
            { info.renderAreaWidth, info.renderAreaHeight }
        };
        renderingInfo.layerCount = 1;
        // ... setup color/depth attachments ...
        
        vkCmdBeginRendering(m_CommandBuffer, &renderingInfo);
    }
    
    void DrawIndexed(u32 indexCount, u32 instanceCount,
                     u32 firstIndex, i32 vertexOffset, 
                     u32 firstInstance) override {
        vkCmdDrawIndexed(m_CommandBuffer,
            indexCount, instanceCount,
            firstIndex, vertexOffset, firstInstance
        );
    }

private:
    VkCommandBuffer     m_CommandBuffer = VK_NULL_HANDLE;
    VkCommandPool       m_Pool = VK_NULL_HANDLE;
    bool                m_IsRecording = false;
};

} // namespace vk
```

---

## Best Practices

### Do's

1. **Record commands in parallel** - Use worker threads for independent command lists
2. **Batch barriers** - Combine multiple transitions into single barrier call
3. **Use debug labels** - Essential for GPU profiling and debugging
4. **Reset allocators per frame** - Avoid memory growth
5. **Minimize state changes** - Sort draw calls by pipeline, then by resources

### Don'ts

1. **Don't submit too frequently** - Batch multiple command lists per submit
2. **Don't record on main thread only** - Parallelize for complex scenes
3. **Don't forget barriers** - GPU corruption is hard to debug
4. **Don't mix queue types** - Use appropriate queue for operation type
5. **Don't create command lists per-frame** - Pool and reuse

---

## Next Steps

Continue to [04-pipelines.md](04-pipelines.md) to learn about pipeline state objects and shaders.
