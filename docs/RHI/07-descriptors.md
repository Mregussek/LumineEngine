# Descriptor and Binding Model

## Overview

This document describes the descriptor/binding system that connects shader resources (textures, buffers, samplers) to pipeline stages. Modern approaches favor bindless resources for flexibility and performance.

---

## Binding Architecture

```

                      Traditional Binding                                
                                                                         
               
   Descriptor Set 0      Descriptor Set 1      Descriptor Set 2   
   (Per-Frame)           (Per-Material)        (Per-Object)       
   - Camera UBO          - Albedo Tex          - Transform UBO    
   - Lights UBO          - Normal Tex                             
               



                        Bindless Binding                                 
                                                                         
     
                      Global Descriptor Set                           
                        
     Texture[]      Buffer[]       Sampler[]                   
     (65536)        (65536)        (2048)                      
                        
     
                                                                         
  Shader accesses via index: texture2D(textures[materialData.albedoIdx])

```

---

## Descriptor Types

```cpp
enum class EDescriptorType : u8 {
    // Buffers
    UniformBuffer,          // Read-only constant data
    StorageBuffer,          // Read-write buffer (UAV)
    UniformBufferDynamic,   // Uniform with dynamic offset
    StorageBufferDynamic,   // Storage with dynamic offset
    
    // Textures
    SampledTexture,         // Texture + sampler combined
    StorageTexture,         // Read-write texture (UAV)
    
    // Samplers
    Sampler,                // Standalone sampler
    
    // Combined
    CombinedImageSampler,   // Vulkan-style combined
    
    // Acceleration Structures
    AccelerationStructure,  // Ray tracing TLAS/BLAS
    
    // Input Attachments
    InputAttachment,        // Subpass input (tile-based)
};
```

---

## Descriptor Set Layout

### Layout Definition

```cpp
struct DescriptorBinding {
    u32                     binding = 0;
    EDescriptorType         type = EDescriptorType::UniformBuffer;
    u32                     count = 1;
    EShaderStage            stages = EShaderStage::All;
    EDescriptorBindingFlags flags = EDescriptorBindingFlags::None;
};

enum class EDescriptorBindingFlags : u32 {
    None                    = 0,
    PartiallyBound          = 1 << 0,   // Not all descriptors need to be valid
    UpdateAfterBind         = 1 << 1,   // Can update while in use
    VariableCount           = 1 << 2,   // Variable descriptor count
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EDescriptorBindingFlags)

struct DescriptorSetLayoutCreateInfo {
    std::span<const DescriptorBinding>  bindings;
    const char*                         debugName = nullptr;
};

// Example layouts
DescriptorSetLayoutHandle CreateGlobalLayout(IDevice* device) {
    return device->CreateDescriptorSetLayout({
        .bindings = {
            { .binding = 0, .type = EDescriptorType::UniformBuffer, .count = 1,
              .stages = EShaderStage::AllGraphics },  // Frame data
            { .binding = 1, .type = EDescriptorType::StorageBuffer, .count = 1,
              .stages = EShaderStage::Vertex | EShaderStage::Compute },  // Object transforms
        },
        .debugName = "Global Layout",
    }).value();
}

DescriptorSetLayoutHandle CreateBindlessLayout(IDevice* device) {
    return device->CreateDescriptorSetLayout({
        .bindings = {
            { .binding = 0, .type = EDescriptorType::SampledTexture, .count = 65536,
              .stages = EShaderStage::Pixel,
              .flags = EDescriptorBindingFlags::PartiallyBound | 
                       EDescriptorBindingFlags::UpdateAfterBind },
            { .binding = 1, .type = EDescriptorType::Sampler, .count = 2048,
              .stages = EShaderStage::Pixel,
              .flags = EDescriptorBindingFlags::PartiallyBound },
            { .binding = 2, .type = EDescriptorType::StorageBuffer, .count = 65536,
              .stages = EShaderStage::All,
              .flags = EDescriptorBindingFlags::PartiallyBound |
                       EDescriptorBindingFlags::UpdateAfterBind },
        },
        .debugName = "Bindless Layout",
    }).value();
}
```

---

## Descriptor Set

### Descriptor Set Interface

```cpp
struct DescriptorSetTag {};
using DescriptorSetHandle = Handle<DescriptorSetTag>;

struct DescriptorSetCreateInfo {
    DescriptorSetLayoutHandle   layout;
    u32                         variableCount = 0;  // For variable count bindings
    const char*                 debugName = nullptr;
};

class IDevice {
    [[nodiscard]] virtual Expected<DescriptorSetHandle> 
        CreateDescriptorSet(const DescriptorSetCreateInfo& info) = 0;
    virtual void DestroyDescriptorSet(DescriptorSetHandle handle) = 0;
    
    // Update descriptors
    virtual void UpdateDescriptorSet(DescriptorSetHandle handle,
                                     std::span<const DescriptorWrite> writes) = 0;
};
```

### Descriptor Writes

```cpp
struct DescriptorBufferInfo {
    BufferHandle    buffer;
    u64             offset = 0;
    u64             range = WholeSize;
    
    static constexpr u64 WholeSize = ~0ull;
};

struct DescriptorTextureInfo {
    TextureHandle   texture;
    SamplerHandle   sampler = {};       // Optional for separate samplers
    EResourceState  imageLayout = EResourceState::ShaderRead;
    u32             mipLevel = 0;       // Specific mip for storage textures
    u32             arrayLayer = 0;     // Specific layer
};

struct DescriptorWrite {
    u32                                 binding = 0;
    u32                                 arrayElement = 0;
    EDescriptorType                     type;
    std::span<const DescriptorBufferInfo>   bufferInfos;
    std::span<const DescriptorTextureInfo>  textureInfos;
};

// Example: Update descriptor set
void UpdateMaterialDescriptors(IDevice* device, DescriptorSetHandle set,
                               TextureHandle albedo, TextureHandle normal,
                               SamplerHandle sampler) {
    std::array textureInfos = {
        DescriptorTextureInfo{ albedo, sampler },
        DescriptorTextureInfo{ normal, sampler },
    };
    
    device->UpdateDescriptorSet(set, {
        DescriptorWrite{
            .binding = 0,
            .type = EDescriptorType::SampledTexture,
            .textureInfos = { textureInfos[0] },
        },
        DescriptorWrite{
            .binding = 1,
            .type = EDescriptorType::SampledTexture,
            .textureInfos = { textureInfos[1] },
        },
    });
}
```

---

## Bindless Resource Manager

### Bindless Architecture

```cpp
class BindlessResourceManager {
public:
    static constexpr u32 MaxTextures = 65536;
    static constexpr u32 MaxBuffers = 65536;
    static constexpr u32 MaxSamplers = 2048;
    static constexpr u32 InvalidIndex = ~0u;
    
    void Initialize(IDevice* device) {
        m_Device = device;
        
        // Create bindless descriptor set layout
        m_Layout = device->CreateDescriptorSetLayout({
            .bindings = {
                { .binding = 0, .type = EDescriptorType::SampledTexture, 
                  .count = MaxTextures, .stages = EShaderStage::All,
                  .flags = EDescriptorBindingFlags::PartiallyBound |
                           EDescriptorBindingFlags::UpdateAfterBind },
                { .binding = 1, .type = EDescriptorType::StorageTexture,
                  .count = MaxTextures, .stages = EShaderStage::All,
                  .flags = EDescriptorBindingFlags::PartiallyBound |
                           EDescriptorBindingFlags::UpdateAfterBind },
                { .binding = 2, .type = EDescriptorType::Sampler,
                  .count = MaxSamplers, .stages = EShaderStage::All,
                  .flags = EDescriptorBindingFlags::PartiallyBound },
                { .binding = 3, .type = EDescriptorType::StorageBuffer,
                  .count = MaxBuffers, .stages = EShaderStage::All,
                  .flags = EDescriptorBindingFlags::PartiallyBound |
                           EDescriptorBindingFlags::UpdateAfterBind },
            },
        }).value();
        
        // Create the global descriptor set
        m_DescriptorSet = device->CreateDescriptorSet({
            .layout = m_Layout,
        }).value();
        
        // Initialize free lists
        for (u32 i = MaxTextures; i > 0; --i) m_FreeTextureIndices.push_back(i - 1);
        for (u32 i = MaxBuffers; i > 0; --i) m_FreeBufferIndices.push_back(i - 1);
        for (u32 i = MaxSamplers; i > 0; --i) m_FreeSamplerIndices.push_back(i - 1);
    }
    
    // Register texture and get bindless index
    [[nodiscard]] u32 RegisterTexture(TextureHandle texture, SamplerHandle sampler = {}) {
        std::lock_guard lock(m_Mutex);
        
        if (m_FreeTextureIndices.empty()) {
            return InvalidIndex;
        }
        
        u32 index = m_FreeTextureIndices.back();
        m_FreeTextureIndices.pop_back();
        
        // Update descriptor
        m_Device->UpdateDescriptorSet(m_DescriptorSet, {{
            .binding = 0,
            .arrayElement = index,
            .type = EDescriptorType::SampledTexture,
            .textureInfos = {{ texture, sampler }},
        }});
        
        m_TextureToIndex[texture.index] = index;
        return index;
    }
    
    void UnregisterTexture(TextureHandle texture) {
        std::lock_guard lock(m_Mutex);
        
        auto it = m_TextureToIndex.find(texture.index);
        if (it != m_TextureToIndex.end()) {
            m_FreeTextureIndices.push_back(it->second);
            m_TextureToIndex.erase(it);
        }
    }
    
    [[nodiscard]] u32 RegisterBuffer(BufferHandle buffer) {
        std::lock_guard lock(m_Mutex);
        
        if (m_FreeBufferIndices.empty()) {
            return InvalidIndex;
        }
        
        u32 index = m_FreeBufferIndices.back();
        m_FreeBufferIndices.pop_back();
        
        m_Device->UpdateDescriptorSet(m_DescriptorSet, {{
            .binding = 3,
            .arrayElement = index,
            .type = EDescriptorType::StorageBuffer,
            .bufferInfos = {{ buffer }},
        }});
        
        m_BufferToIndex[buffer.index] = index;
        return index;
    }
    
    [[nodiscard]] u32 RegisterSampler(SamplerHandle sampler) {
        std::lock_guard lock(m_Mutex);
        
        if (m_FreeSamplerIndices.empty()) {
            return InvalidIndex;
        }
        
        u32 index = m_FreeSamplerIndices.back();
        m_FreeSamplerIndices.pop_back();
        
        m_Device->UpdateDescriptorSet(m_DescriptorSet, {{
            .binding = 2,
            .arrayElement = index,
            .type = EDescriptorType::Sampler,
            .textureInfos = {{ {}, sampler }},
        }});
        
        return index;
    }
    
    [[nodiscard]] DescriptorSetHandle GetDescriptorSet() const { return m_DescriptorSet; }
    [[nodiscard]] DescriptorSetLayoutHandle GetLayout() const { return m_Layout; }

private:
    IDevice*                            m_Device = nullptr;
    DescriptorSetLayoutHandle           m_Layout;
    DescriptorSetHandle                 m_DescriptorSet;
    
    std::mutex                          m_Mutex;
    std::vector<u32>                    m_FreeTextureIndices;
    std::vector<u32>                    m_FreeBufferIndices;
    std::vector<u32>                    m_FreeSamplerIndices;
    std::unordered_map<u32, u32>        m_TextureToIndex;
    std::unordered_map<u32, u32>        m_BufferToIndex;
};
```

---

## Shader Integration

### HLSL Bindless Example

```hlsl
// Bindless resource arrays
Texture2D<float4> g_Textures[]          : register(t0, space0);
RWTexture2D<float4> g_StorageTextures[] : register(u0, space0);
SamplerState g_Samplers[]               : register(s0, space0);
ByteAddressBuffer g_Buffers[]           : register(t0, space1);

// Material data stored in buffer
struct Material {
    uint    albedoTextureIndex;
    uint    normalTextureIndex;
    uint    metallicRoughnessIndex;
    uint    samplerIndex;
    float4  baseColorFactor;
    float   metallicFactor;
    float   roughnessFactor;
    float2  _padding;
};

StructuredBuffer<Material> g_Materials : register(t0, space2);

// Push constants for per-draw data
struct PushConstants {
    float4x4    worldMatrix;
    uint        materialIndex;
    uint        _padding[3];
};

[[vk::push_constant]] PushConstants pc;

float4 SampleAlbedo(uint materialIndex, float2 uv) {
    Material mat = g_Materials[materialIndex];
    return g_Textures[mat.albedoTextureIndex].Sample(
        g_Samplers[mat.samplerIndex], uv) * mat.baseColorFactor;
}

float3 SampleNormal(uint materialIndex, float2 uv) {
    Material mat = g_Materials[materialIndex];
    return g_Textures[mat.normalTextureIndex].Sample(
        g_Samplers[mat.samplerIndex], uv).xyz * 2.0 - 1.0;
}
```

### GLSL Bindless Example

```glsl
#version 460
#extension GL_EXT_nonuniform_qualifier : require

// Bindless arrays
layout(set = 0, binding = 0) uniform sampler2D textures[];
layout(set = 0, binding = 1) uniform sampler samplers[];
layout(set = 0, binding = 2) buffer Buffers { uint data[]; } buffers[];

// Material buffer
struct Material {
    uint albedoIndex;
    uint normalIndex;
    uint samplerIndex;
    uint _padding;
    vec4 baseColor;
};

layout(set = 1, binding = 0) readonly buffer MaterialBuffer {
    Material materials[];
};

// Push constants
layout(push_constant) uniform PushConstants {
    mat4 worldMatrix;
    uint materialIndex;
} pc;

vec4 sampleAlbedo(uint matIndex, vec2 uv) {
    Material mat = materials[matIndex];
    return texture(textures[nonuniformEXT(mat.albedoIndex)], uv) * mat.baseColor;
}
```

---

## Push Constants

### Push Constant Usage

```cpp
struct PushConstantRange {
    EShaderStage    stages;
    u32             offset;
    u32             size;
};

// Maximum push constant size varies:
// - Vulkan minimum: 128 bytes
// - DX12 root constants: 64 DWORDs (256 bytes) total in root signature

struct DrawPushConstants {
    float4x4    worldMatrix;        // 64 bytes
    u32         materialIndex;      // 4 bytes
    u32         objectId;           // 4 bytes
    u32         _padding[2];        // 8 bytes (align to 16)
};  // Total: 80 bytes

static_assert(sizeof(DrawPushConstants) <= 128, "Push constants exceed minimum guaranteed size");

// Usage in command list
cmd->PushConstants(EShaderStage::Vertex | EShaderStage::Pixel, 
                   0, sizeof(DrawPushConstants), &pushData);
```

---

## Descriptor Pool

### Pool Management

```cpp
struct DescriptorPoolSize {
    EDescriptorType     type;
    u32                 count;
};

struct DescriptorPoolCreateInfo {
    u32                                 maxSets;
    std::span<const DescriptorPoolSize> poolSizes;
    bool                                freeDescriptorSet = false;  // Allow individual frees
    const char*                         debugName = nullptr;
};

class DescriptorAllocator {
public:
    void Initialize(IDevice* device, const std::vector<DescriptorPoolSize>& sizes, u32 maxSetsPerPool) {
        m_Device = device;
        m_PoolSizes = sizes;
        m_MaxSetsPerPool = maxSetsPerPool;
    }
    
    [[nodiscard]] DescriptorSetHandle Allocate(DescriptorSetLayoutHandle layout) {
        // Try to allocate from current pool
        for (auto& pool : m_Pools) {
            if (pool.allocatedSets < m_MaxSetsPerPool) {
                auto result = m_Device->AllocateDescriptorSet(pool.handle, layout);
                if (result) {
                    pool.allocatedSets++;
                    return *result;
                }
            }
        }
        
        // Create new pool
        auto newPool = m_Device->CreateDescriptorPool({
            .maxSets = m_MaxSetsPerPool,
            .poolSizes = m_PoolSizes,
        }).value();
        
        m_Pools.push_back({ newPool, 0 });
        
        auto result = m_Device->AllocateDescriptorSet(newPool, layout);
        if (result) {
            m_Pools.back().allocatedSets++;
            return *result;
        }
        
        return DescriptorSetHandle{};
    }
    
    void ResetPools() {
        for (auto& pool : m_Pools) {
            m_Device->ResetDescriptorPool(pool.handle);
            pool.allocatedSets = 0;
        }
    }

private:
    struct Pool {
        DescriptorPoolHandle    handle;
        u32                     allocatedSets = 0;
    };
    
    IDevice*                            m_Device = nullptr;
    std::vector<DescriptorPoolSize>     m_PoolSizes;
    u32                                 m_MaxSetsPerPool = 0;
    std::vector<Pool>                   m_Pools;
};
```

---

## Backend Implementation

### DirectX 12

```cpp
namespace dx12 {

class DescriptorHeapDX12 {
public:
    void Initialize(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type,
                    u32 count, bool shaderVisible) {
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = type;
        desc.NumDescriptors = count;
        desc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE
                                   : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        
        device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&m_Heap));
        m_IncrementSize = device->GetDescriptorHandleIncrementSize(type);
        m_CpuStart = m_Heap->GetCPUDescriptorHandleForHeapStart();
        if (shaderVisible) {
            m_GpuStart = m_Heap->GetGPUDescriptorHandleForHeapStart();
        }
    }
    
    D3D12_CPU_DESCRIPTOR_HANDLE GetCpuHandle(u32 index) const {
        return { m_CpuStart.ptr + index * m_IncrementSize };
    }
    
    D3D12_GPU_DESCRIPTOR_HANDLE GetGpuHandle(u32 index) const {
        return { m_GpuStart.ptr + index * m_IncrementSize };
    }

private:
    ComPtr<ID3D12DescriptorHeap>    m_Heap;
    D3D12_CPU_DESCRIPTOR_HANDLE     m_CpuStart{};
    D3D12_GPU_DESCRIPTOR_HANDLE     m_GpuStart{};
    u32                             m_IncrementSize = 0;
};

// Bindless implementation uses large CBV_SRV_UAV heap
class BindlessManagerDX12 {
    DescriptorHeapDX12 m_CbvSrvUavHeap;  // Shader visible, 1M descriptors
    DescriptorHeapDX12 m_SamplerHeap;    // Shader visible, 2048 descriptors
    DescriptorHeapDX12 m_RtvHeap;        // Non-visible, for render targets
    DescriptorHeapDX12 m_DsvHeap;        // Non-visible, for depth stencil
};

} // namespace dx12
```

### Vulkan

```cpp
namespace vk {

class DescriptorSetVk {
public:
    void Allocate(VkDevice device, VkDescriptorPool pool, VkDescriptorSetLayout layout) {
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = pool;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &layout;
        
        vkAllocateDescriptorSets(device, &allocInfo, &m_Set);
    }
    
    void Update(VkDevice device, const std::vector<VkWriteDescriptorSet>& writes) {
        vkUpdateDescriptorSets(device, 
            static_cast<u32>(writes.size()), writes.data(),
            0, nullptr);
    }

private:
    VkDescriptorSet m_Set = VK_NULL_HANDLE;
};

// Bindless uses VK_EXT_descriptor_indexing
void CreateBindlessLayout(VkDevice device) {
    VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{};
    flagsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    
    std::array<VkDescriptorBindingFlags, 4> bindingFlags = {
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | 
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        // ... for each binding
    };
    flagsInfo.bindingCount = static_cast<u32>(bindingFlags.size());
    flagsInfo.pBindingFlags = bindingFlags.data();
    
    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.pNext = &flagsInfo;
    layoutInfo.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    // ... bindings
}

} // namespace vk
```

---

## Best Practices

### Do's

1. **Use bindless for large resource sets** - Eliminates descriptor set switching
2. **Group descriptors by update frequency** - Frame, material, object
3. **Use push constants for per-draw data** - Fastest path for small data
4. **Pre-allocate descriptor pools** - Avoid runtime allocation
5. **Update descriptors outside render loop** - Batch updates before frame

### Don'ts

1. **Don't update descriptors while in use** - Use UPDATE_AFTER_BIND or double-buffer
2. **Don't exceed push constant limits** - 128 bytes is the safe minimum
3. **Don't fragment descriptor pools** - Reset entire pools when possible
4. **Don't ignore nonuniform indexing** - Required for bindless in GLSL
5. **Don't over-allocate descriptor sets** - Memory adds up

---

## Next Steps

Continue to [08-render-graph.md](08-render-graph.md) to learn about the frame graph system.
