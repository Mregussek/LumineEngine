# RHI Core Architecture

## Overview

The RHI (Render Hardware Interface) Core defines the foundational types, device abstraction, and initialization system that enable cross-platform rendering. This layer provides a unified interface to both DirectX 12 and Vulkan.

---

## Core Types

### Primitive Types

```cpp
// Fixed-width types for cross-platform consistency
using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using f32 = float;
using f64 = double;

// Result type for error handling
template<typename T>
using Expected = std::expected<T, std::string>;

using Unexpected = std::unexpected<std::string>;
```

### Handle System

Handles provide type-safe, generation-counted references to GPU resources:

```cpp
template<typename Tag>
struct Handle {
    static constexpr u32 InvalidIndex = ~0u;
    
    u32 index      : 24 = InvalidIndex;  // Supports 16M resources
    u32 generation : 8  = 0;             // 256 generations before wrap
    
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    [[nodiscard]] explicit operator bool() const { return IsValid(); }
    
    bool operator==(const Handle&) const = default;
};

// Strongly-typed handles prevent mixing resource types
struct BufferTag {};
struct TextureTag {};
struct SamplerTag {};
struct PipelineTag {};
struct ShaderTag {};
struct RenderPassTag {};

using BufferHandle   = Handle<BufferTag>;
using TextureHandle  = Handle<TextureTag>;
using SamplerHandle  = Handle<SamplerTag>;
using PipelineHandle = Handle<PipelineTag>;
using ShaderHandle   = Handle<ShaderTag>;
using RenderPassHandle = Handle<RenderPassTag>;
```

### Slot Map

Efficient storage for handle-based resources:

```cpp
template<typename T, typename HandleType>
class SlotMap {
public:
    struct Slot {
        T       data;
        u32     generation = 0;
        bool    occupied = false;
    };
    
    [[nodiscard]] HandleType Insert(T&& value) {
        u32 index;
        if (!m_FreeList.empty()) {
            index = m_FreeList.back();
            m_FreeList.pop_back();
        } else {
            index = static_cast<u32>(m_Slots.size());
            m_Slots.emplace_back();
        }
        
        auto& slot = m_Slots[index];
        slot.data = std::move(value);
        slot.occupied = true;
        
        return HandleType{ index, slot.generation };
    }
    
    void Remove(HandleType handle) {
        if (!IsValid(handle)) return;
        
        auto& slot = m_Slots[handle.index];
        slot.data = T{};
        slot.occupied = false;
        slot.generation++;  // Invalidate existing handles
        m_FreeList.push_back(handle.index);
    }
    
    [[nodiscard]] T* Get(HandleType handle) {
        if (!IsValid(handle)) return nullptr;
        return &m_Slots[handle.index].data;
    }
    
    [[nodiscard]] const T* Get(HandleType handle) const {
        if (!IsValid(handle)) return nullptr;
        return &m_Slots[handle.index].data;
    }
    
    [[nodiscard]] bool IsValid(HandleType handle) const {
        return handle.index < m_Slots.size() &&
               m_Slots[handle.index].occupied &&
               m_Slots[handle.index].generation == handle.generation;
    }

private:
    std::vector<Slot>   m_Slots;
    std::vector<u32>    m_FreeList;
};
```

---

## Backend Selection

### Backend Type Enumeration

```cpp
enum class EBackendType : u8 {
    Vulkan    = 0,
    DirectX12 = 1,
    // Future: Metal, WebGPU
};

// Compile-time platform detection
#if defined(_WIN32)
    constexpr EBackendType DefaultBackend = EBackendType::DirectX12;
    constexpr bool SupportsDirectX12 = true;
#else
    constexpr EBackendType DefaultBackend = EBackendType::Vulkan;
    constexpr bool SupportsDirectX12 = false;
#endif

constexpr bool SupportsVulkan = true;  // Available on all platforms
```

### Device Creation

```cpp
struct DeviceCreateInfo {
    EBackendType        backendType = DefaultBackend;
    bool                enableValidation = true;
    bool                enableGpuValidation = false;  // Expensive, debug only
    const char*         applicationName = "LumineApp";
    u32                 applicationVersion = 1;
    
    // Optional: preferred GPU selection
    u32                 preferredGpuIndex = 0;
    bool                preferDiscreteGpu = true;
    
    // Feature requirements
    bool                requireRayTracing = false;
    bool                requireMeshShaders = false;
    bool                requireBindless = true;
};

// Factory function - returns appropriate backend
[[nodiscard]] Expected<std::unique_ptr<IDevice>> CreateDevice(const DeviceCreateInfo& info);
```

---

## Device Interface

### IDevice - Core GPU Interface

```cpp
class IDevice {
public:
    virtual ~IDevice() = default;
    
    // === Device Info ===
    [[nodiscard]] virtual EBackendType GetBackendType() const = 0;
    [[nodiscard]] virtual const DeviceCapabilities& GetCapabilities() const = 0;
    [[nodiscard]] virtual const DeviceLimits& GetLimits() const = 0;
    
    // === Queue Access ===
    [[nodiscard]] virtual IQueue* GetGraphicsQueue() = 0;
    [[nodiscard]] virtual IQueue* GetComputeQueue() = 0;
    [[nodiscard]] virtual IQueue* GetTransferQueue() = 0;
    
    // === Resource Creation ===
    [[nodiscard]] virtual Expected<BufferHandle> CreateBuffer(const BufferCreateInfo& info) = 0;
    [[nodiscard]] virtual Expected<TextureHandle> CreateTexture(const TextureCreateInfo& info) = 0;
    [[nodiscard]] virtual Expected<SamplerHandle> CreateSampler(const SamplerCreateInfo& info) = 0;
    [[nodiscard]] virtual Expected<PipelineHandle> CreateGraphicsPipeline(const GraphicsPipelineCreateInfo& info) = 0;
    [[nodiscard]] virtual Expected<PipelineHandle> CreateComputePipeline(const ComputePipelineCreateInfo& info) = 0;
    [[nodiscard]] virtual Expected<ShaderHandle> CreateShader(const ShaderCreateInfo& info) = 0;
    
    // === Resource Destruction (deferred to frame end) ===
    virtual void DestroyBuffer(BufferHandle handle) = 0;
    virtual void DestroyTexture(TextureHandle handle) = 0;
    virtual void DestroySampler(SamplerHandle handle) = 0;
    virtual void DestroyPipeline(PipelineHandle handle) = 0;
    virtual void DestroyShader(ShaderHandle handle) = 0;
    
    // === Command Allocation ===
    [[nodiscard]] virtual Expected<ICommandList*> AllocateCommandList(EQueueType queueType) = 0;
    virtual void FreeCommandList(ICommandList* cmdList) = 0;
    
    // === Swapchain ===
    [[nodiscard]] virtual Expected<ISwapchain*> CreateSwapchain(const SwapchainCreateInfo& info) = 0;
    virtual void DestroySwapchain(ISwapchain* swapchain) = 0;
    
    // === Synchronization ===
    [[nodiscard]] virtual Expected<FenceHandle> CreateFence(u64 initialValue = 0) = 0;
    virtual void DestroyFence(FenceHandle handle) = 0;
    virtual void WaitForFence(FenceHandle handle, u64 value) = 0;
    virtual void SignalFence(FenceHandle handle, u64 value) = 0;
    [[nodiscard]] virtual u64 GetFenceValue(FenceHandle handle) const = 0;
    
    // === Frame Management ===
    virtual void BeginFrame() = 0;
    virtual void EndFrame() = 0;
    [[nodiscard]] virtual u32 GetCurrentFrameIndex() const = 0;
    
    // === Resource Access ===
    [[nodiscard]] virtual void* MapBuffer(BufferHandle handle) = 0;
    virtual void UnmapBuffer(BufferHandle handle) = 0;
    
    // === Debug ===
    virtual void SetDebugName(BufferHandle handle, std::string_view name) = 0;
    virtual void SetDebugName(TextureHandle handle, std::string_view name) = 0;
    virtual void SetDebugName(PipelineHandle handle, std::string_view name) = 0;
};
```

---

## Device Capabilities

```cpp
struct DeviceCapabilities {
    // Shader model / features
    bool    supportsRayTracing = false;
    bool    supportsMeshShaders = false;
    bool    supportsVariableRateShading = false;
    bool    supportsBindlessResources = false;
    bool    supports16BitTypes = false;
    bool    supportsWaveOps = false;
    
    // Memory
    bool    supportsReBAR = false;          // Resizable BAR
    bool    supportsMemoryBudget = false;
    
    // Compute
    u32     maxComputeWorkGroupSize[3] = {0, 0, 0};
    u32     maxComputeWorkGroupCount[3] = {0, 0, 0};
    
    // Ray Tracing (if supported)
    u32     maxRayRecursionDepth = 0;
    u32     maxRayHitAttributeSize = 0;
};

struct DeviceLimits {
    u64     maxBufferSize = 0;
    u32     maxTexture2DSize = 0;
    u32     maxTexture3DSize = 0;
    u32     maxTextureArrayLayers = 0;
    u32     maxColorAttachments = 0;
    u32     maxSamplerAnisotropy = 0;
    u32     maxBoundDescriptorSets = 0;
    u32     maxDescriptorsPerSet = 0;
    u64     minUniformBufferOffsetAlignment = 0;
    u64     minStorageBufferOffsetAlignment = 0;
};
```

---

## Queue System

### Queue Types

```cpp
enum class EQueueType : u8 {
    Graphics = 0,   // Supports all operations
    Compute  = 1,   // Compute and transfer only
    Transfer = 2,   // Transfer/copy only (DMA engine)
};

struct QueueSubmitInfo {
    std::span<ICommandList*>    commandLists;
    std::span<FenceHandle>      waitFences;
    std::span<u64>              waitValues;
    FenceHandle                 signalFence = {};
    u64                         signalValue = 0;
};
```

### IQueue Interface

```cpp
class IQueue {
public:
    virtual ~IQueue() = default;
    
    [[nodiscard]] virtual EQueueType GetType() const = 0;
    
    // Submit command lists for execution
    virtual void Submit(const QueueSubmitInfo& info) = 0;
    
    // Convenience: submit single command list
    virtual void Submit(ICommandList* cmdList) = 0;
    
    // Wait for all submitted work to complete
    virtual void WaitIdle() = 0;
    
    // Present swapchain (graphics queue only)
    virtual void Present(ISwapchain* swapchain) = 0;
};
```

---

## Backend Implementation Pattern

### CRTP for Zero-Cost Abstraction

```cpp
template<typename TDerived>
class DeviceBase : public IDevice {
public:
    // Common functionality implemented once
    void BeginFrame() override {
        m_FrameIndex = (m_FrameIndex + 1) % FrameCount;
        static_cast<TDerived*>(this)->BeginFrameImpl();
    }
    
    void EndFrame() override {
        ProcessDeferredDeletions();
        static_cast<TDerived*>(this)->EndFrameImpl();
    }

protected:
    static constexpr u32 FrameCount = 3;  // Triple buffering
    u32 m_FrameIndex = 0;
    
    // Deferred deletion queues (per frame)
    std::array<std::vector<BufferHandle>, FrameCount>  m_PendingBufferDeletions;
    std::array<std::vector<TextureHandle>, FrameCount> m_PendingTextureDeletions;
    
    void ProcessDeferredDeletions() {
        // Delete resources from N frames ago (now safe)
        for (auto handle : m_PendingBufferDeletions[m_FrameIndex]) {
            static_cast<TDerived*>(this)->DestroyBufferImmediate(handle);
        }
        m_PendingBufferDeletions[m_FrameIndex].clear();
        
        // ... similar for other resource types
    }
};
```

### DirectX 12 Device

```cpp
namespace dx12 {

class DeviceDX12 final : public DeviceBase<DeviceDX12> {
public:
    Expected<void> Initialize(const DeviceCreateInfo& info);
    void Shutdown();
    
    // IDevice implementation
    EBackendType GetBackendType() const override { return EBackendType::DirectX12; }
    
    Expected<BufferHandle> CreateBuffer(const BufferCreateInfo& info) override;
    // ... other overrides
    
    // Internal accessors
    ID3D12Device* GetD3D12Device() const { return m_Device.Get(); }
    
private:
    friend class DeviceBase<DeviceDX12>;
    
    void BeginFrameImpl();
    void EndFrameImpl();
    void DestroyBufferImmediate(BufferHandle handle);
    
    ComPtr<IDXGIFactory6>           m_Factory;
    ComPtr<IDXGIAdapter4>           m_Adapter;
    ComPtr<ID3D12Device6>           m_Device;
    ComPtr<ID3D12Debug1>            m_DebugController;
    
    std::unique_ptr<QueueDX12>      m_GraphicsQueue;
    std::unique_ptr<QueueDX12>      m_ComputeQueue;
    std::unique_ptr<QueueDX12>      m_TransferQueue;
    
    SlotMap<BufferDX12, BufferHandle>   m_Buffers;
    SlotMap<TextureDX12, TextureHandle> m_Textures;
    // ... other resource storage
};

} // namespace dx12
```

### Vulkan Device

```cpp
namespace vk {

class DeviceVk final : public DeviceBase<DeviceVk> {
public:
    Expected<void> Initialize(const DeviceCreateInfo& info);
    void Shutdown();
    
    // IDevice implementation
    EBackendType GetBackendType() const override { return EBackendType::Vulkan; }
    
    Expected<BufferHandle> CreateBuffer(const BufferCreateInfo& info) override;
    // ... other overrides
    
    // Internal accessors
    VkDevice GetVkDevice() const { return m_Device; }
    VkInstance GetVkInstance() const { return m_Instance; }
    
private:
    friend class DeviceBase<DeviceVk>;
    
    void BeginFrameImpl();
    void EndFrameImpl();
    void DestroyBufferImmediate(BufferHandle handle);
    
    VkInstance                      m_Instance = VK_NULL_HANDLE;
    VkPhysicalDevice                m_PhysicalDevice = VK_NULL_HANDLE;
    VkDevice                        m_Device = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT        m_DebugMessenger = VK_NULL_HANDLE;
    
    std::unique_ptr<QueueVk>        m_GraphicsQueue;
    std::unique_ptr<QueueVk>        m_ComputeQueue;
    std::unique_ptr<QueueVk>        m_TransferQueue;
    
    VmaAllocator                    m_Allocator = VK_NULL_HANDLE;
    
    SlotMap<BufferVk, BufferHandle>   m_Buffers;
    SlotMap<TextureVk, TextureHandle> m_Textures;
    // ... other resource storage
};

} // namespace vk
```

---

## Initialization Flow

```

                        Application Startup                              

                                    
                                    

  1. CreateDevice(DeviceCreateInfo)                                      
     - Select backend (DX12/Vulkan)                                      
     - Create instance/factory                                           
     - Enumerate adapters/physical devices                               
     - Select best GPU                                                   
     - Enable validation layers (debug)                                  
     - Create logical device                                             
     - Create queues                                                     
     - Initialize memory allocator                                       

                                    
                                    

  2. CreateSwapchain(SwapchainCreateInfo)                                
     - Attach to window                                                  
     - Create backbuffers                                                
     - Setup present mode                                                

                                    
                                    

  3. Create Resources and Pipelines                                      
     - Load shaders                                                      
     - Create buffers/textures                                           
     - Build pipelines                                                   

                                    
                                    

  4. Render Loop                                                         
     while (running) {                                                   
         device->BeginFrame();                                           
         // Record commands                                              
         // Submit work                                                  
         // Present                                                      
         device->EndFrame();                                             
     }                                                                   

```

---

## Error Handling

```cpp
// Use Expected<T> for fallible operations
Expected<BufferHandle> CreateVertexBuffer(IDevice* device, std::span<Vertex> vertices) {
    BufferCreateInfo info{};
    info.size = vertices.size() * sizeof(Vertex);
    info.usage = EBufferUsage::Vertex;
    info.memoryUsage = EMemoryUsage::GpuLocal;
    
    auto result = device->CreateBuffer(info);
    if (!result) {
        return Unexpected(std::format("Failed to create vertex buffer: {}", result.error()));
    }
    
    return *result;
}

// Or use monadic operations
auto buffer = device->CreateBuffer(info)
    .and_then([&](BufferHandle h) { return UploadData(device, h, data); })
    .transform([](BufferHandle h) { return SomeWrapper{h}; });
```

---

## Next Steps

Continue to [02-resources.md](02-resources.md) to learn about GPU resource management.
