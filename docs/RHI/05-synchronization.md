# GPU Synchronization

## Overview

This document describes the synchronization primitives and patterns for coordinating CPU-GPU and GPU-GPU work. Modern graphics APIs require explicit synchronization, making this a critical aspect of rendering engine design.

---

## Synchronization Concepts

```

                     Synchronization Types                               

                                                                         
               
       Fences             Semaphores            Barriers          
    (CPU  GPU)           (GPU  GPU)         (In-command)        
                                                                  
   Frame sync           Queue sync           Resource state       
   Resource ready       Swapchain            Memory hazards       
               
                                                                         

```

---

## Fences (Timeline Semaphores)

### Fence Interface

```cpp
struct FenceTag {};
using FenceHandle = Handle<FenceTag>;

// Timeline fence - monotonically increasing value
class IFence {
public:
    virtual ~IFence() = default;
    
    // Get current completed value
    [[nodiscard]] virtual u64 GetCompletedValue() const = 0;
    
    // CPU wait for fence to reach value
    virtual void Wait(u64 value, u64 timeoutNs = UINT64_MAX) = 0;
    
    // CPU signal (rarely used - for CPU-to-GPU sync)
    virtual void Signal(u64 value) = 0;
};

// IDevice fence methods
class IDevice {
    // Create timeline fence
    [[nodiscard]] virtual Expected<FenceHandle> CreateFence(u64 initialValue = 0) = 0;
    virtual void DestroyFence(FenceHandle handle) = 0;
    
    // CPU operations
    virtual void WaitForFence(FenceHandle handle, u64 value) = 0;
    [[nodiscard]] virtual u64 GetFenceValue(FenceHandle handle) const = 0;
    
    // Wait for multiple fences
    virtual void WaitForFences(std::span<const FenceHandle> handles,
                               std::span<const u64> values,
                               bool waitAll = true) = 0;
};

// IQueue fence operations
class IQueue {
    // GPU signal after command execution
    virtual void SignalFence(FenceHandle fence, u64 value) = 0;
    
    // GPU wait before command execution
    virtual void WaitFence(FenceHandle fence, u64 value) = 0;
};
```

### Frame Synchronization

```cpp
class FrameSync {
public:
    static constexpr u32 MaxFramesInFlight = 3;
    
    void Initialize(IDevice* device) {
        m_Device = device;
        m_FrameFence = device->CreateFence(0).value();
        m_FrameValues.fill(0);
    }
    
    void BeginFrame() {
        // Wait for frame N-2 to complete (triple buffering)
        u64 waitValue = m_FrameValues[m_FrameIndex];
        if (waitValue > 0) {
            m_Device->WaitForFence(m_FrameFence, waitValue);
        }
    }
    
    void EndFrame(IQueue* queue) {
        // Signal completion of this frame
        m_CurrentFenceValue++;
        queue->SignalFence(m_FrameFence, m_CurrentFenceValue);
        m_FrameValues[m_FrameIndex] = m_CurrentFenceValue;
        
        // Advance frame index
        m_FrameIndex = (m_FrameIndex + 1) % MaxFramesInFlight;
    }
    
    [[nodiscard]] u32 GetFrameIndex() const { return m_FrameIndex; }
    [[nodiscard]] u64 GetCurrentFenceValue() const { return m_CurrentFenceValue; }
    
    void WaitIdle() {
        m_Device->WaitForFence(m_FrameFence, m_CurrentFenceValue);
    }

private:
    IDevice*                                    m_Device = nullptr;
    FenceHandle                                 m_FrameFence;
    u64                                         m_CurrentFenceValue = 0;
    u32                                         m_FrameIndex = 0;
    std::array<u64, MaxFramesInFlight>          m_FrameValues{};
};
```

---

## Semaphores (Binary)

### Semaphore for Swapchain

```cpp
struct SemaphoreTag {};
using SemaphoreHandle = Handle<SemaphoreTag>;

// Binary semaphore - for GPU-to-GPU sync (especially swapchain)
class IDevice {
    [[nodiscard]] virtual Expected<SemaphoreHandle> CreateSemaphore() = 0;
    virtual void DestroySemaphore(SemaphoreHandle handle) = 0;
};

// Swapchain acquire/present synchronization
class ISwapchain {
    // Acquire next image, signals semaphore when ready
    [[nodiscard]] virtual Expected<u32> AcquireNextImage(
        SemaphoreHandle signalSemaphore,
        u64 timeoutNs = UINT64_MAX) = 0;
    
    // Present waits for semaphore before displaying
    virtual void Present(SemaphoreHandle waitSemaphore) = 0;
};
```

### Swapchain Synchronization Pattern

```cpp
void Renderer::RenderFrame() {
    // 1. Wait for frame resources to be available
    m_FrameSync.BeginFrame();
    
    u32 frameIndex = m_FrameSync.GetFrameIndex();
    
    // 2. Acquire swapchain image
    auto imageIndex = m_Swapchain->AcquireNextImage(
        m_ImageAvailableSemaphores[frameIndex]
    );
    
    if (!imageIndex) {
        // Swapchain out of date - recreate
        RecreateSwapchain();
        return;
    }
    
    // 3. Record commands
    auto* cmd = m_CommandLists[frameIndex];
    cmd->Begin();
    RecordFrame(cmd, *imageIndex);
    cmd->End();
    
    // 4. Submit with synchronization
    QueueSubmitInfo submit{};
    submit.commandLists = { cmd };
    submit.waitSemaphores = { m_ImageAvailableSemaphores[frameIndex] };
    submit.waitStages = { EPipelineStage::ColorAttachmentOutput };
    submit.signalSemaphores = { m_RenderFinishedSemaphores[frameIndex] };
    
    m_GraphicsQueue->Submit(submit);
    
    // 5. Present
    m_Swapchain->Present(m_RenderFinishedSemaphores[frameIndex]);
    
    // 6. Signal frame completion
    m_FrameSync.EndFrame(m_GraphicsQueue);
}
```

---

## Resource Barriers

### Barrier Types and States

```cpp
enum class EResourceState : u32 {
    Undefined           = 0,
    Common              = 1 << 0,
    VertexBuffer        = 1 << 1,
    IndexBuffer         = 1 << 2,
    ConstantBuffer      = 1 << 3,
    ShaderRead          = 1 << 4,
    ShaderWrite         = 1 << 5,
    RenderTarget        = 1 << 6,
    DepthWrite          = 1 << 7,
    DepthRead           = 1 << 8,
    CopySrc             = 1 << 9,
    CopyDst             = 1 << 10,
    Present             = 1 << 11,
    IndirectArgument    = 1 << 12,
    AccelStructRead     = 1 << 13,
    AccelStructWrite    = 1 << 14,
    AccelStructBuild    = 1 << 15,
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EResourceState)

enum class EPipelineStage : u32 {
    None                = 0,
    TopOfPipe           = 1 << 0,
    DrawIndirect        = 1 << 1,
    VertexInput         = 1 << 2,
    VertexShader        = 1 << 3,
    HullShader          = 1 << 4,
    DomainShader        = 1 << 5,
    GeometryShader      = 1 << 6,
    PixelShader         = 1 << 7,
    EarlyFragmentTests  = 1 << 8,
    LateFragmentTests   = 1 << 9,
    ColorAttachmentOutput = 1 << 10,
    ComputeShader       = 1 << 11,
    Transfer            = 1 << 12,
    BottomOfPipe        = 1 << 13,
    Host                = 1 << 14,
    AllGraphics         = 1 << 15,
    AllCommands         = 1 << 16,
    Copy                = 1 << 17,
    Resolve             = 1 << 18,
    Blit                = 1 << 19,
    Clear               = 1 << 20,
    AccelStructBuild    = 1 << 21,
    RayTracing          = 1 << 22,
    MeshShader          = 1 << 23,
    TaskShader          = 1 << 24,
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EPipelineStage)
```

### Buffer Barriers

```cpp
struct BufferBarrier {
    BufferHandle    buffer;
    EResourceState  stateBefore;
    EResourceState  stateAfter;
    u64             offset = 0;
    u64             size = WholeSize;
    
    // Queue family ownership transfer
    EQueueType      srcQueue = EQueueType::Graphics;
    EQueueType      dstQueue = EQueueType::Graphics;
    
    static constexpr u64 WholeSize = ~0ull;
};

// Usage
cmd->BufferBarrier({
    .buffer = computeBuffer,
    .stateBefore = EResourceState::ShaderWrite,
    .stateAfter = EResourceState::ShaderRead,
});
```

### Texture Barriers

```cpp
struct TextureBarrier {
    TextureHandle   texture;
    EResourceState  stateBefore;
    EResourceState  stateAfter;
    
    // Subresource range
    u32             baseMipLevel = 0;
    u32             mipLevelCount = AllMips;
    u32             baseArrayLayer = 0;
    u32             arrayLayerCount = AllLayers;
    ETextureAspect  aspect = ETextureAspect::Color;
    
    // Queue family ownership transfer
    EQueueType      srcQueue = EQueueType::Graphics;
    EQueueType      dstQueue = EQueueType::Graphics;
    
    static constexpr u32 AllMips = ~0u;
    static constexpr u32 AllLayers = ~0u;
};

// Usage - single texture
cmd->TextureBarrier({
    .texture = gbufferAlbedo,
    .stateBefore = EResourceState::RenderTarget,
    .stateAfter = EResourceState::ShaderRead,
});

// Usage - specific mip level
cmd->TextureBarrier({
    .texture = shadowMap,
    .stateBefore = EResourceState::DepthWrite,
    .stateAfter = EResourceState::ShaderRead,
    .baseMipLevel = 0,
    .mipLevelCount = 1,
});
```

### Global Memory Barrier

```cpp
struct MemoryBarrier {
    EResourceState  stateBefore;
    EResourceState  stateAfter;
};

// UAV barrier - ensure all writes complete before reads
cmd->MemoryBarrier({
    .stateBefore = EResourceState::ShaderWrite,
    .stateAfter = EResourceState::ShaderRead,
});
```

### Batched Barriers

```cpp
struct BarrierBatch {
    std::span<const BufferBarrier>  bufferBarriers;
    std::span<const TextureBarrier> textureBarriers;
    std::span<const MemoryBarrier>  memoryBarriers;
};

// Batch multiple barriers for efficiency
cmd->Barriers({
    .textureBarriers = {
        { gbufferAlbedo, EResourceState::RenderTarget, EResourceState::ShaderRead },
        { gbufferNormal, EResourceState::RenderTarget, EResourceState::ShaderRead },
        { gbufferDepth,  EResourceState::DepthWrite,   EResourceState::ShaderRead },
    }
});
```

---

## Queue Synchronization

### Cross-Queue Dependencies

```cpp
// Transfer resource ownership between queues
void UploadTextureAsync(IDevice* device, TextureHandle texture, const void* data) {
    // Record copy on transfer queue
    auto* transferCmd = device->AllocateCommandList(EQueueType::Transfer);
    transferCmd->Begin();
    
    // Copy from staging to texture
    transferCmd->CopyBufferToTexture(stagingBuffer, texture, regions);
    
    // Release ownership to graphics queue
    transferCmd->TextureBarrier({
        .texture = texture,
        .stateBefore = EResourceState::CopyDst,
        .stateAfter = EResourceState::ShaderRead,
        .srcQueue = EQueueType::Transfer,
        .dstQueue = EQueueType::Graphics,
    });
    
    transferCmd->End();
    
    // Submit and signal
    u64 transferComplete = m_TransferFenceValue++;
    QueueSubmitInfo transferSubmit{};
    transferSubmit.commandLists = { transferCmd };
    transferSubmit.signalFence = m_TransferFence;
    transferSubmit.signalValue = transferComplete;
    
    device->GetTransferQueue()->Submit(transferSubmit);
    
    // Graphics queue waits for transfer and acquires ownership
    auto* graphicsCmd = device->AllocateCommandList(EQueueType::Graphics);
    graphicsCmd->Begin();
    
    graphicsCmd->TextureBarrier({
        .texture = texture,
        .stateBefore = EResourceState::CopyDst,
        .stateAfter = EResourceState::ShaderRead,
        .srcQueue = EQueueType::Transfer,
        .dstQueue = EQueueType::Graphics,
    });
    
    graphicsCmd->End();
    
    QueueSubmitInfo graphicsSubmit{};
    graphicsSubmit.commandLists = { graphicsCmd };
    graphicsSubmit.waitFences = { m_TransferFence };
    graphicsSubmit.waitValues = { transferComplete };
    
    device->GetGraphicsQueue()->Submit(graphicsSubmit);
}
```

### Compute-Graphics Sync

```cpp
void RenderWithGPUCulling(IDevice* device) {
    // 1. GPU culling on compute queue
    auto* computeCmd = device->AllocateCommandList(EQueueType::Compute);
    computeCmd->Begin();
    
    computeCmd->SetPipeline(m_CullingPipeline);
    computeCmd->SetDescriptorSet(0, m_CullingDescriptors);
    computeCmd->Dispatch(objectCount / 64 + 1, 1, 1);
    
    // Barrier for indirect buffer
    computeCmd->BufferBarrier({
        .buffer = m_IndirectDrawBuffer,
        .stateBefore = EResourceState::ShaderWrite,
        .stateAfter = EResourceState::IndirectArgument,
        .srcQueue = EQueueType::Compute,
        .dstQueue = EQueueType::Graphics,
    });
    
    computeCmd->End();
    
    u64 cullComplete = m_ComputeFenceValue++;
    QueueSubmitInfo computeSubmit{};
    computeSubmit.commandLists = { computeCmd };
    computeSubmit.signalFence = m_ComputeFence;
    computeSubmit.signalValue = cullComplete;
    
    device->GetComputeQueue()->Submit(computeSubmit);
    
    // 2. Graphics rendering waits for culling
    auto* graphicsCmd = device->AllocateCommandList(EQueueType::Graphics);
    graphicsCmd->Begin();
    
    // Acquire barrier
    graphicsCmd->BufferBarrier({
        .buffer = m_IndirectDrawBuffer,
        .stateBefore = EResourceState::ShaderWrite,
        .stateAfter = EResourceState::IndirectArgument,
        .srcQueue = EQueueType::Compute,
        .dstQueue = EQueueType::Graphics,
    });
    
    // Draw with indirect buffer
    graphicsCmd->BeginRenderPass(renderPassInfo);
    graphicsCmd->SetPipeline(m_DrawPipeline);
    graphicsCmd->DrawIndexedIndirect(m_IndirectDrawBuffer, 0, maxDrawCount, stride);
    graphicsCmd->EndRenderPass();
    
    graphicsCmd->End();
    
    QueueSubmitInfo graphicsSubmit{};
    graphicsSubmit.commandLists = { graphicsCmd };
    graphicsSubmit.waitFences = { m_ComputeFence };
    graphicsSubmit.waitValues = { cullComplete };
    
    device->GetGraphicsQueue()->Submit(graphicsSubmit);
}
```

---

## Split Barriers

### Concept

```

                     Regular Barrier                                     
                                                                         
  Work A  Barrier (Stall)  Work B                 
                                                                       
                  GPU Idle                              



                     Split Barrier                                       
                                                                         
  Work A  Begin Barrier  End Barrier  Work B  
                                                                      
             Unrelated Work                                    
                  (No stall!)                                           

```

### Implementation

```cpp
// Begin split barrier - signal that write is complete
cmd->BeginBarrier({
    .texture = shadowMap,
    .stateBefore = EResourceState::DepthWrite,
    .stateAfter = EResourceState::ShaderRead,
});

// Do unrelated work
cmd->SetPipeline(m_PostProcessPipeline);
cmd->Dispatch(width / 8, height / 8, 1);

// End split barrier - wait for transition to complete
cmd->EndBarrier({
    .texture = shadowMap,
    .stateBefore = EResourceState::DepthWrite,
    .stateAfter = EResourceState::ShaderRead,
});

// Now safe to read shadow map
cmd->BeginRenderPass(lightingPass);
// ...
```

---

## Automatic State Tracking

### State Tracker

```cpp
class ResourceStateTracker {
public:
    void SetInitialState(BufferHandle buffer, EResourceState state) {
        m_BufferStates[buffer.index] = state;
    }
    
    void SetInitialState(TextureHandle texture, EResourceState state) {
        auto& texState = m_TextureStates[texture.index];
        texState.globalState = state;
        texState.subresourceStates.clear();
    }
    
    // Track state changes from command list
    void TrackBarrier(const BufferBarrier& barrier) {
        m_BufferStates[barrier.buffer.index] = barrier.stateAfter;
    }
    
    void TrackBarrier(const TextureBarrier& barrier) {
        if (barrier.mipLevelCount == TextureBarrier::AllMips &&
            barrier.arrayLayerCount == TextureBarrier::AllLayers) {
            m_TextureStates[barrier.texture.index].globalState = barrier.stateAfter;
        } else {
            // Track per-subresource
            // ...
        }
    }
    
    // Get current state
    [[nodiscard]] EResourceState GetState(BufferHandle buffer) const {
        auto it = m_BufferStates.find(buffer.index);
        return it != m_BufferStates.end() ? it->second : EResourceState::Undefined;
    }
    
    [[nodiscard]] EResourceState GetState(TextureHandle texture, u32 mip = 0, u32 layer = 0) const {
        auto it = m_TextureStates.find(texture.index);
        if (it == m_TextureStates.end()) {
            return EResourceState::Undefined;
        }
        // Check subresource states first, then global
        // ...
        return it->second.globalState;
    }
    
    // Generate barriers for required transitions
    std::vector<BufferBarrier> GetRequiredBarriers(
        BufferHandle buffer, EResourceState requiredState) {
        
        EResourceState currentState = GetState(buffer);
        if (currentState == requiredState) {
            return {};
        }
        
        return {{ buffer, currentState, requiredState }};
    }

private:
    struct TextureState {
        EResourceState globalState = EResourceState::Undefined;
        std::unordered_map<u64, EResourceState> subresourceStates;
    };
    
    std::unordered_map<u32, EResourceState> m_BufferStates;
    std::unordered_map<u32, TextureState>   m_TextureStates;
};
```

---

## Backend Mapping

### DirectX 12

```cpp
// D3D12 Fence = Timeline Semaphore
namespace dx12 {

class FenceDX12 {
public:
    void Initialize(ID3D12Device* device, u64 initialValue) {
        device->CreateFence(initialValue, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence));
        m_Event = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    }
    
    u64 GetCompletedValue() const {
        return m_Fence->GetCompletedValue();
    }
    
    void Wait(u64 value, u64 timeoutNs) {
        if (m_Fence->GetCompletedValue() < value) {
            m_Fence->SetEventOnCompletion(value, m_Event);
            WaitForSingleObject(m_Event, 
                timeoutNs == UINT64_MAX ? INFINITE : static_cast<DWORD>(timeoutNs / 1000000));
        }
    }
    
    void Signal(u64 value) {
        m_Fence->Signal(value);
    }
    
    ID3D12Fence* GetD3D12Fence() const { return m_Fence.Get(); }

private:
    ComPtr<ID3D12Fence>     m_Fence;
    HANDLE                  m_Event = nullptr;
};

// Resource barriers
D3D12_RESOURCE_BARRIER ToD3D12Barrier(const TextureBarrier& barrier, TextureDX12* texture) {
    D3D12_RESOURCE_BARRIER d3dBarrier{};
    d3dBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    d3dBarrier.Transition.pResource = texture->resource.Get();
    d3dBarrier.Transition.StateBefore = ToD3D12State(barrier.stateBefore);
    d3dBarrier.Transition.StateAfter = ToD3D12State(barrier.stateAfter);
    d3dBarrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return d3dBarrier;
}

} // namespace dx12
```

### Vulkan

```cpp
namespace vk {

class FenceVk {
public:
    void Initialize(VkDevice device, u64 initialValue) {
        VkSemaphoreTypeCreateInfo timelineInfo{};
        timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
        timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        timelineInfo.initialValue = initialValue;
        
        VkSemaphoreCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        createInfo.pNext = &timelineInfo;
        
        vkCreateSemaphore(device, &createInfo, nullptr, &m_Semaphore);
        m_Device = device;
    }
    
    u64 GetCompletedValue() const {
        u64 value;
        vkGetSemaphoreCounterValue(m_Device, m_Semaphore, &value);
        return value;
    }
    
    void Wait(u64 value, u64 timeoutNs) {
        VkSemaphoreWaitInfo waitInfo{};
        waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
        waitInfo.semaphoreCount = 1;
        waitInfo.pSemaphores = &m_Semaphore;
        waitInfo.pValues = &value;
        
        vkWaitSemaphores(m_Device, &waitInfo, timeoutNs);
    }
    
    VkSemaphore GetVkSemaphore() const { return m_Semaphore; }

private:
    VkDevice        m_Device = VK_NULL_HANDLE;
    VkSemaphore     m_Semaphore = VK_NULL_HANDLE;
};

// Pipeline barrier
void CommandListVk::TextureBarrier(const TextureBarrier& barrier) {
    VkImageMemoryBarrier2 imageBarrier{};
    imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    imageBarrier.srcStageMask = ToVkPipelineStage(barrier.stateBefore);
    imageBarrier.srcAccessMask = ToVkAccessFlags(barrier.stateBefore);
    imageBarrier.dstStageMask = ToVkPipelineStage(barrier.stateAfter);
    imageBarrier.dstAccessMask = ToVkAccessFlags(barrier.stateAfter);
    imageBarrier.oldLayout = ToVkImageLayout(barrier.stateBefore);
    imageBarrier.newLayout = ToVkImageLayout(barrier.stateAfter);
    imageBarrier.image = GetVkImage(barrier.texture);
    imageBarrier.subresourceRange = {
        .aspectMask = ToVkAspect(barrier.aspect),
        .baseMipLevel = barrier.baseMipLevel,
        .levelCount = barrier.mipLevelCount,
        .baseArrayLayer = barrier.baseArrayLayer,
        .layerCount = barrier.arrayLayerCount,
    };
    
    VkDependencyInfo depInfo{};
    depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    depInfo.imageMemoryBarrierCount = 1;
    depInfo.pImageMemoryBarriers = &imageBarrier;
    
    vkCmdPipelineBarrier2(m_CommandBuffer, &depInfo);
}

} // namespace vk
```

---

## Best Practices

### Do's

1. **Use timeline fences** - Superior to binary fences for frame sync
2. **Batch barriers** - Combine multiple transitions when possible
3. **Track resource states** - Avoid redundant barriers
4. **Use split barriers** - Hide latency with unrelated work
5. **Minimize queue transitions** - Queue ownership transfers are expensive

### Don'ts

1. **Don't over-synchronize** - Barriers are not free
2. **Don't forget UAV barriers** - Read-after-write hazards are real
3. **Don't block GPU with CPU waits** - Use callbacks or polls
4. **Don't ignore queue families** - Cross-queue sync needs ownership transfer
5. **Don't leak fences** - Destroy them properly

### Common Patterns

```cpp
// Pattern: Double-buffer with timeline fence
constexpr u32 FrameCount = 2;
u64 fenceValues[FrameCount] = { 0, 0 };
u32 frameIndex = 0;
FenceHandle frameFence;

void BeginFrame() {
    // Wait for frame N-1 (or earlier) to complete
    if (fenceValues[frameIndex] > 0) {
        device->WaitForFence(frameFence, fenceValues[frameIndex]);
    }
}

void EndFrame() {
    u64 newValue = std::max(fenceValues[0], fenceValues[1]) + 1;
    queue->SignalFence(frameFence, newValue);
    fenceValues[frameIndex] = newValue;
    frameIndex = (frameIndex + 1) % FrameCount;
}
```

---

## Next Steps

Continue to [06-memory.md](06-memory.md) to learn about GPU memory allocation strategies.
