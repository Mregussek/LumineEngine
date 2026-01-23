# GPU Resources

## Overview

This document describes the GPU resource abstraction layer including buffers, textures, samplers, and views. The design provides efficient resource management with deferred destruction and handle-based access.

---

## Buffer Resources

### Buffer Usage Flags

```cpp
enum class EBufferUsage : u32 {
    None            = 0,
    Vertex          = 1 << 0,   // Vertex buffer
    Index           = 1 << 1,   // Index buffer
    Uniform         = 1 << 2,   // Constant/uniform buffer
    Storage         = 1 << 3,   // Shader storage buffer (UAV)
    Indirect        = 1 << 4,   // Indirect draw/dispatch arguments
    TransferSrc     = 1 << 5,   // Copy source
    TransferDst     = 1 << 6,   // Copy destination
    AccelStructure  = 1 << 7,   // Acceleration structure (ray tracing)
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EBufferUsage)
```

### Memory Usage

```cpp
enum class EMemoryUsage : u8 {
    // GPU-only memory (fastest for GPU access, no CPU access)
    GpuLocal,
    
    // CPU-writable, GPU-readable (staging/upload buffers)
    CpuToGpu,
    
    // GPU-writable, CPU-readable (readback buffers)
    GpuToCpu,
    
    // CPU-only memory (mapped persistently, good for dynamic uniforms)
    CpuLocal,
};
```

### Buffer Creation

```cpp
struct BufferCreateInfo {
    u64             size = 0;
    EBufferUsage    usage = EBufferUsage::None;
    EMemoryUsage    memoryUsage = EMemoryUsage::GpuLocal;
    const char*     debugName = nullptr;
    
    // Initial data (optional - uploaded via staging if GpuLocal)
    const void*     initialData = nullptr;
    u64             initialDataSize = 0;
};

// Usage example
BufferCreateInfo info{};
info.size = sizeof(Vertex) * vertexCount;
info.usage = EBufferUsage::Vertex | EBufferUsage::TransferDst;
info.memoryUsage = EMemoryUsage::GpuLocal;
info.debugName = "MainMesh_VertexBuffer";

auto bufferHandle = device->CreateBuffer(info);
```

### Backend Buffer Storage

```cpp
// DirectX 12
struct BufferDX12 {
    ComPtr<ID3D12Resource>          resource;
    D3D12MA::Allocation*            allocation = nullptr;
    D3D12_GPU_VIRTUAL_ADDRESS       gpuAddress = 0;
    void*                           mappedPtr = nullptr;
    u64                             size = 0;
    EBufferUsage                    usage = EBufferUsage::None;
    D3D12_RESOURCE_STATES           currentState = D3D12_RESOURCE_STATE_COMMON;
};

// Vulkan
struct BufferVk {
    VkBuffer                        buffer = VK_NULL_HANDLE;
    VmaAllocation                   allocation = VK_NULL_HANDLE;
    VkDeviceAddress                 deviceAddress = 0;
    void*                           mappedPtr = nullptr;
    u64                             size = 0;
    EBufferUsage                    usage = EBufferUsage::None;
};
```

---

## Texture Resources

### Texture Types

```cpp
enum class ETextureDimension : u8 {
    Texture1D,
    Texture2D,
    Texture3D,
    TextureCube,
};

enum class ETextureUsage : u32 {
    None            = 0,
    Sampled         = 1 << 0,   // Shader read (SRV)
    Storage         = 1 << 1,   // Shader read/write (UAV)
    ColorAttachment = 1 << 2,   // Render target
    DepthStencil    = 1 << 3,   // Depth/stencil target
    TransferSrc     = 1 << 4,   // Copy source
    TransferDst     = 1 << 5,   // Copy destination
    InputAttachment = 1 << 6,   // Subpass input
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(ETextureUsage)
```

### Texture Formats

```cpp
enum class EFormat : u8 {
    Unknown = 0,
    
    // 8-bit per channel
    R8_UNORM,
    R8_SNORM,
    R8_UINT,
    R8_SINT,
    RG8_UNORM,
    RG8_SNORM,
    RGBA8_UNORM,
    RGBA8_SNORM,
    RGBA8_SRGB,
    BGRA8_UNORM,
    BGRA8_SRGB,
    
    // 16-bit per channel
    R16_FLOAT,
    R16_UNORM,
    R16_UINT,
    RG16_FLOAT,
    RG16_UNORM,
    RGBA16_FLOAT,
    RGBA16_UNORM,
    
    // 32-bit per channel
    R32_FLOAT,
    R32_UINT,
    R32_SINT,
    RG32_FLOAT,
    RGB32_FLOAT,
    RGBA32_FLOAT,
    
    // Packed formats
    RGB10A2_UNORM,
    RG11B10_FLOAT,
    RGB9E5_FLOAT,
    
    // Depth/stencil
    D16_UNORM,
    D32_FLOAT,
    D24_UNORM_S8_UINT,
    D32_FLOAT_S8_UINT,
    
    // Compressed formats
    BC1_UNORM,      // DXT1
    BC1_SRGB,
    BC2_UNORM,      // DXT3
    BC2_SRGB,
    BC3_UNORM,      // DXT5
    BC3_SRGB,
    BC4_UNORM,      // Single channel
    BC4_SNORM,
    BC5_UNORM,      // Two channel (normal maps)
    BC5_SNORM,
    BC6H_UFLOAT,    // HDR
    BC6H_SFLOAT,
    BC7_UNORM,      // High quality
    BC7_SRGB,
};
```

### Texture Creation

```cpp
struct TextureCreateInfo {
    ETextureDimension   dimension = ETextureDimension::Texture2D;
    EFormat             format = EFormat::RGBA8_UNORM;
    u32                 width = 1;
    u32                 height = 1;
    u32                 depth = 1;          // For 3D textures
    u32                 arrayLayers = 1;    // For array/cube textures
    u32                 mipLevels = 1;      // 0 = auto-calculate
    ETextureUsage       usage = ETextureUsage::Sampled;
    ESampleCount        sampleCount = ESampleCount::Count1;
    const char*         debugName = nullptr;
    
    // Optional initial data (mip 0 only, use upload manager for full mips)
    const void*         initialData = nullptr;
};

enum class ESampleCount : u8 {
    Count1  = 1,
    Count2  = 2,
    Count4  = 4,
    Count8  = 8,
    Count16 = 16,
};

// Calculate mip count helper
constexpr u32 CalculateMipLevels(u32 width, u32 height, u32 depth = 1) {
    u32 maxDim = std::max({width, height, depth});
    return static_cast<u32>(std::floor(std::log2(maxDim))) + 1;
}
```

### Texture Views

```cpp
struct TextureViewCreateInfo {
    TextureHandle       texture;
    EFormat             format = EFormat::Unknown;  // Inherit from texture
    ETextureDimension   viewDimension = ETextureDimension::Texture2D;
    u32                 baseMipLevel = 0;
    u32                 mipLevelCount = ~0u;        // All mips
    u32                 baseArrayLayer = 0;
    u32                 arrayLayerCount = ~0u;      // All layers
    ETextureAspect      aspect = ETextureAspect::Color;
};

enum class ETextureAspect : u8 {
    Color   = 0,
    Depth   = 1,
    Stencil = 2,
};

// Texture views are created implicitly or on-demand
// For render targets, the RHI creates views automatically
// For shader access, views are part of descriptor binding
```

### Backend Texture Storage

```cpp
// DirectX 12
struct TextureDX12 {
    ComPtr<ID3D12Resource>          resource;
    D3D12MA::Allocation*            allocation = nullptr;
    TextureCreateInfo               info;
    D3D12_RESOURCE_STATES           currentState = D3D12_RESOURCE_STATE_COMMON;
    
    // Descriptor indices (bindless)
    u32                             srvIndex = InvalidDescriptorIndex;
    u32                             uavIndex = InvalidDescriptorIndex;
    u32                             rtvIndex = InvalidDescriptorIndex;
    u32                             dsvIndex = InvalidDescriptorIndex;
};

// Vulkan
struct TextureVk {
    VkImage                         image = VK_NULL_HANDLE;
    VmaAllocation                   allocation = VK_NULL_HANDLE;
    VkImageView                     defaultView = VK_NULL_HANDLE;
    TextureCreateInfo               info;
    VkImageLayout                   currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    
    // Additional views for different aspects/mips
    std::unordered_map<u64, VkImageView> views;
};
```

---

## Samplers

### Sampler Configuration

```cpp
enum class EFilter : u8 {
    Nearest,
    Linear,
};

enum class EMipmapMode : u8 {
    Nearest,
    Linear,
};

enum class EAddressMode : u8 {
    Repeat,
    MirroredRepeat,
    ClampToEdge,
    ClampToBorder,
};

enum class EBorderColor : u8 {
    TransparentBlack,
    OpaqueBlack,
    OpaqueWhite,
};

enum class ECompareOp : u8 {
    Never,
    Less,
    Equal,
    LessEqual,
    Greater,
    NotEqual,
    GreaterEqual,
    Always,
};

struct SamplerCreateInfo {
    EFilter         magFilter = EFilter::Linear;
    EFilter         minFilter = EFilter::Linear;
    EMipmapMode     mipmapMode = EMipmapMode::Linear;
    EAddressMode    addressModeU = EAddressMode::Repeat;
    EAddressMode    addressModeV = EAddressMode::Repeat;
    EAddressMode    addressModeW = EAddressMode::Repeat;
    f32             mipLodBias = 0.0f;
    bool            anisotropyEnable = true;
    f32             maxAnisotropy = 16.0f;
    bool            compareEnable = false;
    ECompareOp      compareOp = ECompareOp::Always;
    f32             minLod = 0.0f;
    f32             maxLod = 1000.0f;
    EBorderColor    borderColor = EBorderColor::OpaqueBlack;
    const char*     debugName = nullptr;
};
```

### Common Samplers

```cpp
// Pre-defined sampler configurations
namespace Samplers {

inline SamplerCreateInfo PointClamp() {
    return SamplerCreateInfo{
        .magFilter = EFilter::Nearest,
        .minFilter = EFilter::Nearest,
        .mipmapMode = EMipmapMode::Nearest,
        .addressModeU = EAddressMode::ClampToEdge,
        .addressModeV = EAddressMode::ClampToEdge,
        .addressModeW = EAddressMode::ClampToEdge,
        .anisotropyEnable = false,
    };
}

inline SamplerCreateInfo LinearClamp() {
    return SamplerCreateInfo{
        .magFilter = EFilter::Linear,
        .minFilter = EFilter::Linear,
        .mipmapMode = EMipmapMode::Linear,
        .addressModeU = EAddressMode::ClampToEdge,
        .addressModeV = EAddressMode::ClampToEdge,
        .addressModeW = EAddressMode::ClampToEdge,
    };
}

inline SamplerCreateInfo LinearRepeat() {
    return SamplerCreateInfo{
        .magFilter = EFilter::Linear,
        .minFilter = EFilter::Linear,
        .mipmapMode = EMipmapMode::Linear,
        .addressModeU = EAddressMode::Repeat,
        .addressModeV = EAddressMode::Repeat,
        .addressModeW = EAddressMode::Repeat,
    };
}

inline SamplerCreateInfo AnisotropicRepeat(f32 maxAniso = 16.0f) {
    return SamplerCreateInfo{
        .magFilter = EFilter::Linear,
        .minFilter = EFilter::Linear,
        .mipmapMode = EMipmapMode::Linear,
        .addressModeU = EAddressMode::Repeat,
        .addressModeV = EAddressMode::Repeat,
        .addressModeW = EAddressMode::Repeat,
        .anisotropyEnable = true,
        .maxAnisotropy = maxAniso,
    };
}

inline SamplerCreateInfo ShadowMap() {
    return SamplerCreateInfo{
        .magFilter = EFilter::Linear,
        .minFilter = EFilter::Linear,
        .mipmapMode = EMipmapMode::Nearest,
        .addressModeU = EAddressMode::ClampToBorder,
        .addressModeV = EAddressMode::ClampToBorder,
        .addressModeW = EAddressMode::ClampToBorder,
        .anisotropyEnable = false,
        .compareEnable = true,
        .compareOp = ECompareOp::LessEqual,
        .borderColor = EBorderColor::OpaqueWhite,
    };
}

} // namespace Samplers
```

---

## Resource Lifecycle

### Deferred Destruction

Resources may be in-flight on the GPU when destruction is requested. The RHI defers actual deletion:

```

  Frame N: User calls DestroyBuffer(handle)                             
            Handle marked invalid immediately                          
            Resource added to deletion queue[N % FrameCount]           

                                    
                                    

  Frame N+1, N+2: GPU may still be using the resource                   
                  Deletion queue untouched                              

                                    
                                    

  Frame N+3: BeginFrame() processes deletion queue[N % FrameCount]      
              Fence guarantees GPU finished with Frame N               
              Resources safely destroyed                               

```

### Resource State Tracking

```cpp
// Resource states for barrier insertion
enum class EResourceState : u32 {
    Undefined           = 0,
    Common              = 1 << 0,
    VertexBuffer        = 1 << 1,
    IndexBuffer         = 1 << 2,
    UniformBuffer       = 1 << 3,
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
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EResourceState)

// State tracked per-subresource for textures
struct SubresourceState {
    u32             mipLevel;
    u32             arrayLayer;
    EResourceState  state;
};
```

---

## Resource Binding

### Bindless Resources

Modern approach using descriptor indexing:

```cpp
// All resources get a bindless index at creation
struct BindlessResourceManager {
    static constexpr u32 MaxTextures = 65536;
    static constexpr u32 MaxBuffers = 65536;
    static constexpr u32 MaxSamplers = 2048;
    
    // Allocate indices from pools
    [[nodiscard]] u32 AllocateTextureIndex();
    [[nodiscard]] u32 AllocateBufferIndex();
    [[nodiscard]] u32 AllocateSamplerIndex();
    
    void FreeTextureIndex(u32 index);
    void FreeBufferIndex(u32 index);
    void FreeSamplerIndex(u32 index);
    
    // Shader accesses resources via index
    // texture(textures[resourceIndex], uv)
    // buffer[resourceIndex].data
};
```

### Shader Resource Access

```hlsl
// HLSL example - Bindless textures
Texture2D<float4> g_Textures[] : register(t0, space0);
SamplerState g_Samplers[] : register(s0, space1);
ByteAddressBuffer g_Buffers[] : register(t0, space2);

struct MaterialData {
    uint albedoTextureIndex;
    uint normalTextureIndex;
    uint samplerIndex;
    // ...
};

StructuredBuffer<MaterialData> g_Materials : register(t0, space3);

float4 SampleAlbedo(uint materialIndex, float2 uv) {
    MaterialData mat = g_Materials[materialIndex];
    return g_Textures[mat.albedoTextureIndex].Sample(
        g_Samplers[mat.samplerIndex], 
        uv
    );
}
```

---

## Upload Manager

Efficient data upload to GPU-local resources:

```cpp
class UploadManager {
public:
    static constexpr u64 StagingBufferSize = 64 * 1024 * 1024;  // 64 MB
    
    // Request staging space and get CPU pointer
    struct StagingAllocation {
        void*   cpuPtr;
        u64     offset;
        u64     size;
    };
    
    [[nodiscard]] StagingAllocation Allocate(u64 size, u64 alignment = 256);
    
    // Queue copy to buffer
    void CopyToBuffer(const StagingAllocation& src, 
                      BufferHandle dst, 
                      u64 dstOffset);
    
    // Queue copy to texture
    void CopyToTexture(const StagingAllocation& src,
                       TextureHandle dst,
                       u32 mipLevel,
                       u32 arrayLayer,
                       u32 width, u32 height, u32 depth);
    
    // Record all pending copies to command list
    void FlushPendingUploads(ICommandList* cmdList);
    
    // Per-frame management
    void BeginFrame(u32 frameIndex);
    void EndFrame();
};
```

---

## Resource Queries

```cpp
// Query resource information
struct BufferInfo {
    u64             size;
    EBufferUsage    usage;
    EMemoryUsage    memoryUsage;
    bool            isMapped;
};

struct TextureInfo {
    ETextureDimension   dimension;
    EFormat             format;
    u32                 width;
    u32                 height;
    u32                 depth;
    u32                 arrayLayers;
    u32                 mipLevels;
    ETextureUsage       usage;
    ESampleCount        sampleCount;
};

// IDevice methods
[[nodiscard]] virtual std::optional<BufferInfo> GetBufferInfo(BufferHandle handle) const = 0;
[[nodiscard]] virtual std::optional<TextureInfo> GetTextureInfo(TextureHandle handle) const = 0;
```

---

## Best Practices

### Do's

1. **Prefer GpuLocal memory** - Fastest for GPU access, use staging for uploads
2. **Use appropriate alignment** - Uniform buffers need 256-byte alignment
3. **Batch resource creation** - Create multiple resources before first frame
4. **Reuse staging buffers** - Linear allocator pattern for per-frame uploads
5. **Use compressed formats** - BC7 for quality, BC1 for speed/size

### Don'ts

1. **Don't create resources per-frame** - Pool and reuse instead
2. **Don't map GpuLocal memory** - Use staging buffers
3. **Don't ignore format support** - Query device capabilities first
4. **Don't forget barriers** - State transitions are required
5. **Don't waste mip levels** - Generate or upload all needed mips

---

## Next Steps

Continue to [03-commands.md](03-commands.md) to learn about command recording and submission.
