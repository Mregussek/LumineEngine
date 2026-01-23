# GPU Memory Management

## Overview

This document describes the memory allocation strategy for GPU resources. Both DX12 and Vulkan require explicit memory management, and this layer provides efficient allocation using suballocation, memory pools, and defragmentation.

---

## Memory Architecture

```
┌─────────────────────────────────────────────────────────────────────────┐
│                         Application                                     │
│                    (Uses BufferHandle, TextureHandle)                   │
└─────────────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────────────┐
│                      GPU Memory Allocator                               │
│  ┌────────────────┬────────────────┬────────────────────────────────┐  │
│  │ Linear Allocator│ Pool Allocator │ TLSF/Buddy Allocator          │  │
│  │ (Staging/Frame) │ (Descriptors)  │ (General Purpose)             │  │
│  └────────────────┴────────────────┴────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────┘
                                    │
                                    ▼
┌─────────────────────────────────────────────────────────────────────────┐
│                      Memory Heap Manager                                │
│  ┌────────────────────────────────────────────────────────────────────┐│
│  │ Device Local    │ Host Visible   │ Host Cached    │ Custom Heaps  ││
│  │ (VRAM)          │ (Upload)       │ (Readback)     │               ││
│  └────────────────────────────────────────────────────────────────────┘│
└─────────────────────────────────────────────────────────────────────────┘
                                    │
                    ┌───────────────┴───────────────┐
                    ▼                               ▼
        ┌───────────────────────┐       ┌───────────────────────┐
        │    D3D12MA (DX12)     │       │    VMA (Vulkan)       │
        │  D3D12 Memory         │       │  Vulkan Memory        │
        │  Allocator Library    │       │  Allocator Library    │
        └───────────────────────┘       └───────────────────────┘
```

---

## Memory Types

```cpp
enum class EMemoryType : u8 {
    // GPU-only memory (fastest for GPU access)
    GpuLocal,
    
    // CPU-writable, GPU-readable (upload heaps)
    CpuToGpu,
    
    // GPU-writable, CPU-readable (readback heaps)  
    GpuToCpu,
    
    // CPU-only memory (system RAM, for uniform buffers)
    CpuLocal,
};

struct MemoryRequirements {
    u64             size;
    u64             alignment;
    u32             memoryTypeBits;     // Bitmask of compatible memory types
};

struct AllocationInfo {
    u64             offset;             // Offset within the heap
    u64             size;               // Allocated size
    void*           mappedPtr;          // CPU-visible pointer (if applicable)
    u32             heapIndex;          // Which heap this came from
};
```

---

## Allocator Interface

```cpp
class IGpuAllocator {
public:
    virtual ~IGpuAllocator() = default;
    
    // Allocate memory for a resource
    [[nodiscard]] virtual Expected<AllocationInfo> Allocate(
        const MemoryRequirements& requirements,
        EMemoryType preferredType) = 0;
    
    // Free previously allocated memory
    virtual void Free(const AllocationInfo& allocation) = 0;
    
    // Map memory for CPU access
    [[nodiscard]] virtual void* Map(const AllocationInfo& allocation) = 0;
    virtual void Unmap(const AllocationInfo& allocation) = 0;
    
    // Flush writes to GPU (for non-coherent memory)
    virtual void Flush(const AllocationInfo& allocation, u64 offset, u64 size) = 0;
    
    // Invalidate CPU cache (for reading GPU writes)
    virtual void Invalidate(const AllocationInfo& allocation, u64 offset, u64 size) = 0;
    
    // Statistics
    struct Stats {
        u64 totalAllocated;
        u64 totalUsed;
        u64 allocationCount;
        u64 heapCount;
    };
    
    [[nodiscard]] virtual Stats GetStats() const = 0;
    
    // Defragmentation (optional)
    virtual void BeginDefragmentation() = 0;
    virtual bool StepDefragmentation() = 0;  // Returns true when complete
    virtual void EndDefragmentation() = 0;
};
```

---

## Linear Allocator (Ring Buffer)

Best for per-frame temporary allocations (staging buffers, constant buffers):

```cpp
class LinearAllocator {
public:
    void Initialize(u64 size, EMemoryType memoryType) {
        m_Size = size;
        m_CurrentOffset = 0;
        m_FrameOffsets.fill(0);
        
        // Allocate backing memory
        m_Allocation = m_GpuAllocator->Allocate(
            { size, 256, ~0u }, 
            memoryType
        ).value();
        
        m_MappedPtr = m_GpuAllocator->Map(m_Allocation);
    }
    
    struct Allocation {
        u64     offset;
        u64     size;
        void*   cpuPtr;
    };
    
    [[nodiscard]] Allocation Allocate(u64 size, u64 alignment = 256) {
        u64 alignedOffset = AlignUp(m_CurrentOffset, alignment);
        
        if (alignedOffset + size > m_Size) {
            // Wrap around to beginning
            alignedOffset = 0;
        }
        
        Allocation alloc{};
        alloc.offset = alignedOffset;
        alloc.size = size;
        alloc.cpuPtr = static_cast<u8*>(m_MappedPtr) + alignedOffset;
        
        m_CurrentOffset = alignedOffset + size;
        
        return alloc;
    }
    
    void BeginFrame(u32 frameIndex) {
        // Reset to the position from N frames ago
        m_CurrentOffset = m_FrameOffsets[frameIndex];
    }
    
    void EndFrame(u32 frameIndex) {
        m_FrameOffsets[frameIndex] = m_CurrentOffset;
    }

private:
    u64                     m_Size = 0;
    u64                     m_CurrentOffset = 0;
    std::array<u64, 3>      m_FrameOffsets{};
    AllocationInfo          m_Allocation{};
    void*                   m_MappedPtr = nullptr;
    IGpuAllocator*          m_GpuAllocator = nullptr;
};
```

---

## Pool Allocator

Best for fixed-size allocations (descriptors, small uniform buffers):

```cpp
class PoolAllocator {
public:
    void Initialize(u64 blockSize, u32 blockCount, EMemoryType memoryType) {
        m_BlockSize = blockSize;
        m_BlockCount = blockCount;
        
        // Allocate backing memory
        u64 totalSize = blockSize * blockCount;
        m_Allocation = m_GpuAllocator->Allocate(
            { totalSize, blockSize, ~0u },
            memoryType
        ).value();
        
        // Initialize free list
        m_FreeList.resize(blockCount);
        for (u32 i = 0; i < blockCount; i++) {
            m_FreeList[i] = blockCount - 1 - i;
        }
    }
    
    [[nodiscard]] std::optional<u64> Allocate() {
        std::lock_guard lock(m_Mutex);
        
        if (m_FreeList.empty()) {
            return std::nullopt;
        }
        
        u32 index = m_FreeList.back();
        m_FreeList.pop_back();
        
        return m_Allocation.offset + index * m_BlockSize;
    }
    
    void Free(u64 offset) {
        std::lock_guard lock(m_Mutex);
        
        u32 index = static_cast<u32>((offset - m_Allocation.offset) / m_BlockSize);
        m_FreeList.push_back(index);
    }

private:
    u64                     m_BlockSize = 0;
    u32                     m_BlockCount = 0;
    AllocationInfo          m_Allocation{};
    std::vector<u32>        m_FreeList;
    std::mutex              m_Mutex;
    IGpuAllocator*          m_GpuAllocator = nullptr;
};
```

---

## TLSF Allocator

Two-Level Segregated Fit allocator for general-purpose GPU allocations:

```cpp
class TLSFAllocator {
public:
    // Configuration
    static constexpr u32 FirstLevelIndexCount = 32;
    static constexpr u32 SecondLevelIndexLog2 = 5;
    static constexpr u32 SecondLevelIndexCount = 1 << SecondLevelIndexLog2;
    static constexpr u64 MinBlockSize = 64;
    
    struct Block {
        u64     offset;
        u64     size;
        bool    isFree;
        Block*  prev;
        Block*  next;
        Block*  prevFree;
        Block*  nextFree;
    };
    
    void Initialize(u64 heapSize) {
        m_HeapSize = heapSize;
        
        // Create initial free block covering entire heap
        auto* block = new Block{};
        block->offset = 0;
        block->size = heapSize;
        block->isFree = true;
        
        InsertFreeBlock(block);
    }
    
    [[nodiscard]] std::optional<u64> Allocate(u64 size, u64 alignment) {
        // Round up to minimum block size
        size = std::max(size, MinBlockSize);
        size = AlignUp(size, MinBlockSize);
        
        // Find suitable free block
        auto [fl, sl] = MappingSearch(size);
        Block* block = FindSuitableBlock(fl, sl);
        
        if (!block) {
            return std::nullopt;
        }
        
        // Remove from free list
        RemoveFreeBlock(block);
        
        // Handle alignment
        u64 alignedOffset = AlignUp(block->offset, alignment);
        u64 alignmentWaste = alignedOffset - block->offset;
        
        // Split block if there's room
        if (block->size > size + alignmentWaste + MinBlockSize) {
            SplitBlock(block, size + alignmentWaste);
        }
        
        block->isFree = false;
        return alignedOffset;
    }
    
    void Free(u64 offset, u64 size) {
        Block* block = FindBlock(offset);
        if (!block) return;
        
        block->isFree = true;
        
        // Merge with adjacent free blocks
        if (block->prev && block->prev->isFree) {
            block = MergeBlocks(block->prev, block);
        }
        if (block->next && block->next->isFree) {
            block = MergeBlocks(block, block->next);
        }
        
        InsertFreeBlock(block);
    }

private:
    std::pair<u32, u32> MappingSearch(u64 size);
    Block* FindSuitableBlock(u32 fl, u32 sl);
    void InsertFreeBlock(Block* block);
    void RemoveFreeBlock(Block* block);
    void SplitBlock(Block* block, u64 size);
    Block* MergeBlocks(Block* first, Block* second);
    Block* FindBlock(u64 offset);
    
    u64                         m_HeapSize = 0;
    Block*                      m_FreeBlocks[FirstLevelIndexCount][SecondLevelIndexCount]{};
    u32                         m_FirstLevelBitmap = 0;
    u32                         m_SecondLevelBitmaps[FirstLevelIndexCount]{};
};
```

---

## Upload Manager

Manages staging buffer uploads to GPU-local memory:

```cpp
class UploadManager {
public:
    static constexpr u64 StagingBufferSize = 64 * 1024 * 1024;  // 64 MB per frame
    
    void Initialize(IDevice* device, u32 frameCount) {
        m_Device = device;
        
        // Create staging buffers per frame
        for (u32 i = 0; i < frameCount; i++) {
            m_StagingBuffers[i].allocator.Initialize(StagingBufferSize, EMemoryType::CpuToGpu);
            m_StagingBuffers[i].buffer = device->CreateBuffer({
                .size = StagingBufferSize,
                .usage = EBufferUsage::TransferSrc,
                .memoryUsage = EMemoryUsage::CpuToGpu,
            }).value();
        }
    }
    
    struct UploadContext {
        void*   stagingPtr;
        u64     stagingOffset;
        u64     size;
    };
    
    // Request upload space
    [[nodiscard]] UploadContext BeginUpload(u64 size, u64 alignment = 256) {
        auto& staging = GetCurrentStagingBuffer();
        auto alloc = staging.allocator.Allocate(size, alignment);
        
        return UploadContext{
            .stagingPtr = alloc.cpuPtr,
            .stagingOffset = alloc.offset,
            .size = size
        };
    }
    
    // Queue copy command
    void EndUpload(const UploadContext& ctx, BufferHandle dstBuffer, u64 dstOffset) {
        m_PendingCopies.push_back({
            .srcBuffer = GetCurrentStagingBuffer().buffer,
            .srcOffset = ctx.stagingOffset,
            .dstBuffer = dstBuffer,
            .dstOffset = dstOffset,
            .size = ctx.size,
        });
    }
    
    void EndUploadToTexture(const UploadContext& ctx, TextureHandle dstTexture,
                            u32 mipLevel, u32 arrayLayer) {
        m_PendingTextureCopies.push_back({
            .srcBuffer = GetCurrentStagingBuffer().buffer,
            .srcOffset = ctx.stagingOffset,
            .dstTexture = dstTexture,
            .mipLevel = mipLevel,
            .arrayLayer = arrayLayer,
        });
    }
    
    // Flush all pending uploads
    void FlushUploads(ICommandList* cmdList) {
        if (m_PendingCopies.empty() && m_PendingTextureCopies.empty()) {
            return;
        }
        
        // Buffer copies
        for (const auto& copy : m_PendingCopies) {
            cmdList->CopyBuffer(copy.srcBuffer, copy.dstBuffer, {{
                .srcOffset = copy.srcOffset,
                .dstOffset = copy.dstOffset,
                .size = copy.size
            }});
        }
        
        // Texture copies
        for (const auto& copy : m_PendingTextureCopies) {
            cmdList->CopyBufferToTexture(copy.srcBuffer, copy.dstTexture, {{
                .bufferOffset = copy.srcOffset,
                .textureMipLevel = copy.mipLevel,
                .textureArrayLayer = copy.arrayLayer,
            }});
        }
        
        m_PendingCopies.clear();
        m_PendingTextureCopies.clear();
    }
    
    void BeginFrame(u32 frameIndex) {
        m_CurrentFrameIndex = frameIndex;
        m_StagingBuffers[frameIndex].allocator.BeginFrame(frameIndex);
    }
    
    void EndFrame() {
        m_StagingBuffers[m_CurrentFrameIndex].allocator.EndFrame(m_CurrentFrameIndex);
    }

private:
    struct StagingBuffer {
        LinearAllocator     allocator;
        BufferHandle        buffer;
    };
    
    StagingBuffer& GetCurrentStagingBuffer() {
        return m_StagingBuffers[m_CurrentFrameIndex];
    }
    
    struct BufferCopy {
        BufferHandle srcBuffer;
        u64 srcOffset;
        BufferHandle dstBuffer;
        u64 dstOffset;
        u64 size;
    };
    
    struct TextureCopy {
        BufferHandle srcBuffer;
        u64 srcOffset;
        TextureHandle dstTexture;
        u32 mipLevel;
        u32 arrayLayer;
    };
    
    IDevice*                        m_Device = nullptr;
    u32                             m_CurrentFrameIndex = 0;
    std::array<StagingBuffer, 3>    m_StagingBuffers;
    std::vector<BufferCopy>         m_PendingCopies;
    std::vector<TextureCopy>        m_PendingTextureCopies;
};
```

---

## Backend Integration

### DirectX 12 with D3D12MA

```cpp
namespace dx12 {

class GpuAllocatorDX12 final : public IGpuAllocator {
public:
    void Initialize(ID3D12Device* device, IDXGIAdapter* adapter) {
        D3D12MA::ALLOCATOR_DESC allocatorDesc{};
        allocatorDesc.pDevice = device;
        allocatorDesc.pAdapter = adapter;
        allocatorDesc.Flags = D3D12MA::ALLOCATOR_FLAG_DEFAULT_POOLS_NOT_ZEROED;
        
        D3D12MA::CreateAllocator(&allocatorDesc, &m_Allocator);
    }
    
    Expected<AllocationInfo> Allocate(const MemoryRequirements& requirements,
                                       EMemoryType preferredType) override {
        D3D12MA::ALLOCATION_DESC allocDesc{};
        allocDesc.HeapType = ToD3D12HeapType(preferredType);
        
        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        resourceDesc.Width = requirements.size;
        resourceDesc.Height = 1;
        resourceDesc.DepthOrArraySize = 1;
        resourceDesc.MipLevels = 1;
        resourceDesc.SampleDesc.Count = 1;
        resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        
        D3D12MA::Allocation* allocation;
        ID3D12Resource* resource;
        
        HRESULT hr = m_Allocator->CreateResource(
            &allocDesc,
            &resourceDesc,
            D3D12_RESOURCE_STATE_COMMON,
            nullptr,
            &allocation,
            IID_PPV_ARGS(&resource)
        );
        
        if (FAILED(hr)) {
            return Unexpected("Failed to allocate GPU memory");
        }
        
        AllocationInfo info{};
        info.offset = allocation->GetOffset();
        info.size = requirements.size;
        
        // Store allocation for later
        m_Allocations[info.offset] = { allocation, resource };
        
        return info;
    }

private:
    D3D12MA::Allocator* m_Allocator = nullptr;
    std::unordered_map<u64, std::pair<D3D12MA::Allocation*, ID3D12Resource*>> m_Allocations;
};

} // namespace dx12
```

### Vulkan with VMA

```cpp
namespace vk {

class GpuAllocatorVk final : public IGpuAllocator {
public:
    void Initialize(VkInstance instance, VkPhysicalDevice physicalDevice, VkDevice device) {
        VmaAllocatorCreateInfo createInfo{};
        createInfo.instance = instance;
        createInfo.physicalDevice = physicalDevice;
        createInfo.device = device;
        createInfo.vulkanApiVersion = VK_API_VERSION_1_3;
        
        vmaCreateAllocator(&createInfo, &m_Allocator);
    }
    
    Expected<AllocationInfo> Allocate(const MemoryRequirements& requirements,
                                       EMemoryType preferredType) override {
        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = ToVmaMemoryUsage(preferredType);
        allocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;  // Auto-map if possible
        
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = requirements.size;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        
        VkBuffer buffer;
        VmaAllocation allocation;
        VmaAllocationInfo allocationInfo;
        
        VkResult result = vmaCreateBuffer(
            m_Allocator,
            &bufferInfo,
            &allocInfo,
            &buffer,
            &allocation,
            &allocationInfo
        );
        
        if (result != VK_SUCCESS) {
            return Unexpected("Failed to allocate GPU memory");
        }
        
        AllocationInfo info{};
        info.offset = allocationInfo.offset;
        info.size = requirements.size;
        info.mappedPtr = allocationInfo.pMappedData;
        
        // Store allocation for later
        m_Allocations[info.offset] = { buffer, allocation };
        
        return info;
    }

private:
    VmaAllocator m_Allocator = nullptr;
    std::unordered_map<u64, std::pair<VkBuffer, VmaAllocation>> m_Allocations;
};

} // namespace vk
```

---

## Memory Budget and Statistics

```cpp
struct MemoryBudget {
    u64     usage;          // Current usage
    u64     budget;         // Available budget
    u64     available;      // budget - usage
};

class MemoryStats {
public:
    void Update() {
        // DX12: IDXGIAdapter3::QueryVideoMemoryInfo
        // Vulkan: VK_EXT_memory_budget
        
        m_LocalBudget = QueryLocalMemoryBudget();
        m_SharedBudget = QuerySharedMemoryBudget();
    }
    
    [[nodiscard]] MemoryBudget GetLocalMemoryBudget() const { return m_LocalBudget; }
    [[nodiscard]] MemoryBudget GetSharedMemoryBudget() const { return m_SharedBudget; }
    
    [[nodiscard]] bool IsOverBudget() const {
        return m_LocalBudget.usage > m_LocalBudget.budget;
    }

private:
    MemoryBudget m_LocalBudget;
    MemoryBudget m_SharedBudget;
};
```

---

## Best Practices

### Do's

1. **Use suballocators** - Reduce allocation overhead with pools and linear allocators
2. **Use staging buffers** - Upload to GPU-local memory via CpuToGpu staging
3. **Pool similar resources** - Group constant buffers, descriptors, etc.
4. **Monitor memory budget** - Stay within GPU memory limits
5. **Defragment periodically** - Reduce fragmentation in long-running apps

### Don'ts

1. **Don't allocate per-frame** - Reuse allocations across frames
2. **Don't fragment GPU memory** - Use appropriate allocator strategies
3. **Don't ignore alignment** - Respect resource alignment requirements
4. **Don't leak memory** - Track all allocations and free properly

---

## Next Steps

Continue to [07-descriptors.md](07-descriptors.md) to learn about the descriptor/binding model.

