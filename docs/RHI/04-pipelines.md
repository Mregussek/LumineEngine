# Pipeline State Objects

## Overview

This document describes the pipeline state system that encapsulates GPU rendering and compute configurations. Pipeline State Objects (PSOs) are immutable, pre-validated configurations that minimize runtime state changes.

---

## Pipeline Architecture

```

                      Pipeline Creation                                  
                                                                         
               
    Shader Modules   +    Pipeline Layout   +    Render State      
    (VS, PS, etc.)        (Descriptors)          (Blend, Depth)    
               
                                                                        
                                                                        
                                         
                         Pipeline State Object                        
                           (Immutable, Cached)                        
                                         

```

---

## Graphics Pipeline

### Graphics Pipeline Creation

```cpp
struct GraphicsPipelineCreateInfo {
    // Shaders
    ShaderHandle                        vertexShader;
    ShaderHandle                        pixelShader;
    ShaderHandle                        geometryShader = {};    // Optional
    ShaderHandle                        hullShader = {};        // Optional (tessellation)
    ShaderHandle                        domainShader = {};      // Optional (tessellation)
    ShaderHandle                        meshShader = {};        // Optional (mesh shading)
    ShaderHandle                        amplificationShader = {};// Optional (mesh shading)
    
    // Vertex Input
    std::span<const VertexInputBinding>     vertexBindings;
    std::span<const VertexInputAttribute>   vertexAttributes;
    
    // Input Assembly
    EPrimitiveTopology                  topology = EPrimitiveTopology::TriangleList;
    bool                                primitiveRestartEnable = false;
    
    // Rasterization
    RasterizationState                  rasterization;
    
    // Multisample
    MultisampleState                    multisample;
    
    // Depth/Stencil
    DepthStencilState                   depthStencil;
    
    // Color Blending
    std::span<const ColorBlendAttachment>   colorBlendAttachments;
    f32                                 blendConstants[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    
    // Dynamic State
    std::span<const EDynamicState>      dynamicStates;
    
    // Render Target Formats
    std::span<const EFormat>            colorFormats;
    EFormat                             depthStencilFormat = EFormat::Unknown;
    
    // Pipeline Layout
    PipelineLayoutHandle                layout;
    
    // Debug
    const char*                         debugName = nullptr;
};
```

### Vertex Input

```cpp
struct VertexInputBinding {
    u32                 binding = 0;
    u32                 stride = 0;
    EVertexInputRate    inputRate = EVertexInputRate::Vertex;
};

struct VertexInputAttribute {
    u32         location = 0;
    u32         binding = 0;
    EFormat     format = EFormat::Unknown;
    u32         offset = 0;
};

enum class EVertexInputRate : u8 {
    Vertex,     // Advance per vertex
    Instance,   // Advance per instance
};

// Example vertex layout
struct Vertex {
    float3  position;   // location 0
    float3  normal;     // location 1
    float2  texCoord;   // location 2
    float4  tangent;    // location 3
};

constexpr std::array<VertexInputBinding, 1> VertexBindings = {{
    { .binding = 0, .stride = sizeof(Vertex), .inputRate = EVertexInputRate::Vertex }
}};

constexpr std::array<VertexInputAttribute, 4> VertexAttributes = {{
    { .location = 0, .binding = 0, .format = EFormat::RGB32_FLOAT, .offset = offsetof(Vertex, position) },
    { .location = 1, .binding = 0, .format = EFormat::RGB32_FLOAT, .offset = offsetof(Vertex, normal) },
    { .location = 2, .binding = 0, .format = EFormat::RG32_FLOAT,  .offset = offsetof(Vertex, texCoord) },
    { .location = 3, .binding = 0, .format = EFormat::RGBA32_FLOAT,.offset = offsetof(Vertex, tangent) },
}};
```

### Primitive Topology

```cpp
enum class EPrimitiveTopology : u8 {
    PointList,
    LineList,
    LineStrip,
    TriangleList,
    TriangleStrip,
    TriangleFan,
    LineListWithAdjacency,
    LineStripWithAdjacency,
    TriangleListWithAdjacency,
    TriangleStripWithAdjacency,
    PatchList,  // For tessellation
};
```

### Rasterization State

```cpp
struct RasterizationState {
    EPolygonMode    polygonMode = EPolygonMode::Fill;
    ECullMode       cullMode = ECullMode::Back;
    EFrontFace      frontFace = EFrontFace::CounterClockwise;
    bool            depthClampEnable = false;
    bool            rasterizerDiscardEnable = false;
    bool            depthBiasEnable = false;
    f32             depthBiasConstantFactor = 0.0f;
    f32             depthBiasClamp = 0.0f;
    f32             depthBiasSlopeFactor = 0.0f;
    f32             lineWidth = 1.0f;
    bool            conservativeRasterization = false;
};

enum class EPolygonMode : u8 {
    Fill,
    Line,
    Point,
};

enum class ECullMode : u8 {
    None,
    Front,
    Back,
    FrontAndBack,
};

enum class EFrontFace : u8 {
    CounterClockwise,
    Clockwise,
};
```

### Depth/Stencil State

```cpp
struct DepthStencilState {
    bool            depthTestEnable = true;
    bool            depthWriteEnable = true;
    ECompareOp      depthCompareOp = ECompareOp::Less;
    bool            depthBoundsTestEnable = false;
    f32             minDepthBounds = 0.0f;
    f32             maxDepthBounds = 1.0f;
    bool            stencilTestEnable = false;
    StencilOpState  front;
    StencilOpState  back;
};

struct StencilOpState {
    EStencilOp      failOp = EStencilOp::Keep;
    EStencilOp      passOp = EStencilOp::Keep;
    EStencilOp      depthFailOp = EStencilOp::Keep;
    ECompareOp      compareOp = ECompareOp::Always;
    u32             compareMask = 0xFF;
    u32             writeMask = 0xFF;
    u32             reference = 0;
};

enum class EStencilOp : u8 {
    Keep,
    Zero,
    Replace,
    IncrementClamp,
    DecrementClamp,
    Invert,
    IncrementWrap,
    DecrementWrap,
};
```

### Color Blend State

```cpp
struct ColorBlendAttachment {
    bool            blendEnable = false;
    EBlendFactor    srcColorBlendFactor = EBlendFactor::One;
    EBlendFactor    dstColorBlendFactor = EBlendFactor::Zero;
    EBlendOp        colorBlendOp = EBlendOp::Add;
    EBlendFactor    srcAlphaBlendFactor = EBlendFactor::One;
    EBlendFactor    dstAlphaBlendFactor = EBlendFactor::Zero;
    EBlendOp        alphaBlendOp = EBlendOp::Add;
    EColorMask      colorWriteMask = EColorMask::All;
};

enum class EBlendFactor : u8 {
    Zero,
    One,
    SrcColor,
    OneMinusSrcColor,
    DstColor,
    OneMinusDstColor,
    SrcAlpha,
    OneMinusSrcAlpha,
    DstAlpha,
    OneMinusDstAlpha,
    ConstantColor,
    OneMinusConstantColor,
    SrcAlphaSaturate,
    Src1Color,
    OneMinusSrc1Color,
    Src1Alpha,
    OneMinusSrc1Alpha,
};

enum class EBlendOp : u8 {
    Add,
    Subtract,
    ReverseSubtract,
    Min,
    Max,
};

enum class EColorMask : u8 {
    None  = 0,
    R     = 1 << 0,
    G     = 1 << 1,
    B     = 1 << 2,
    A     = 1 << 3,
    All   = R | G | B | A,
};

// Common blend states
namespace BlendStates {

inline ColorBlendAttachment Opaque() {
    return ColorBlendAttachment{};  // Defaults to no blending
}

inline ColorBlendAttachment AlphaBlend() {
    return ColorBlendAttachment{
        .blendEnable = true,
        .srcColorBlendFactor = EBlendFactor::SrcAlpha,
        .dstColorBlendFactor = EBlendFactor::OneMinusSrcAlpha,
        .colorBlendOp = EBlendOp::Add,
        .srcAlphaBlendFactor = EBlendFactor::One,
        .dstAlphaBlendFactor = EBlendFactor::OneMinusSrcAlpha,
        .alphaBlendOp = EBlendOp::Add,
    };
}

inline ColorBlendAttachment Additive() {
    return ColorBlendAttachment{
        .blendEnable = true,
        .srcColorBlendFactor = EBlendFactor::One,
        .dstColorBlendFactor = EBlendFactor::One,
        .colorBlendOp = EBlendOp::Add,
        .srcAlphaBlendFactor = EBlendFactor::One,
        .dstAlphaBlendFactor = EBlendFactor::One,
        .alphaBlendOp = EBlendOp::Add,
    };
}

inline ColorBlendAttachment Premultiplied() {
    return ColorBlendAttachment{
        .blendEnable = true,
        .srcColorBlendFactor = EBlendFactor::One,
        .dstColorBlendFactor = EBlendFactor::OneMinusSrcAlpha,
        .colorBlendOp = EBlendOp::Add,
        .srcAlphaBlendFactor = EBlendFactor::One,
        .dstAlphaBlendFactor = EBlendFactor::OneMinusSrcAlpha,
        .alphaBlendOp = EBlendOp::Add,
    };
}

} // namespace BlendStates
```

### Multisample State

```cpp
struct MultisampleState {
    ESampleCount    sampleCount = ESampleCount::Count1;
    bool            sampleShadingEnable = false;
    f32             minSampleShading = 1.0f;
    u32             sampleMask = 0xFFFFFFFF;
    bool            alphaToCoverageEnable = false;
    bool            alphaToOneEnable = false;
};
```

### Dynamic State

```cpp
enum class EDynamicState : u8 {
    Viewport,
    Scissor,
    LineWidth,
    DepthBias,
    BlendConstants,
    DepthBounds,
    StencilCompareMask,
    StencilWriteMask,
    StencilReference,
    CullMode,
    FrontFace,
    PrimitiveTopology,
    VertexInputBindingStride,
    DepthTestEnable,
    DepthWriteEnable,
    DepthCompareOp,
    DepthBoundsTestEnable,
    StencilTestEnable,
    StencilOp,
};

// Recommended dynamic states (always dynamic for flexibility)
constexpr std::array<EDynamicState, 2> DefaultDynamicStates = {
    EDynamicState::Viewport,
    EDynamicState::Scissor,
};

// Extended dynamic state for flexible pipelines
constexpr std::array<EDynamicState, 6> ExtendedDynamicStates = {
    EDynamicState::Viewport,
    EDynamicState::Scissor,
    EDynamicState::CullMode,
    EDynamicState::FrontFace,
    EDynamicState::DepthTestEnable,
    EDynamicState::DepthWriteEnable,
};
```

---

## Compute Pipeline

```cpp
struct ComputePipelineCreateInfo {
    ShaderHandle            computeShader;
    PipelineLayoutHandle    layout;
    const char*             debugName = nullptr;
    
    // Specialization constants (optional)
    std::span<const SpecializationConstant> specializations;
};

struct SpecializationConstant {
    u32         constantId;
    u32         offset;
    u32         size;
};

// Example compute pipeline creation
Expected<PipelineHandle> CreateComputePipeline(IDevice* device) {
    auto shader = device->CreateShader({
        .stage = EShaderStage::Compute,
        .code = LoadShaderBytecode("shaders/culling.comp.spv"),
        .entryPoint = "main",
    });
    
    if (!shader) return Unexpected(shader.error());
    
    return device->CreateComputePipeline({
        .computeShader = *shader,
        .layout = m_ComputeLayout,
        .debugName = "GPU Culling Pipeline",
    });
}
```

---

## Pipeline Layout

### Layout Configuration

```cpp
struct PipelineLayoutCreateInfo {
    std::span<const DescriptorSetLayoutHandle>  setLayouts;
    std::span<const PushConstantRange>          pushConstantRanges;
    const char*                                 debugName = nullptr;
};

struct PushConstantRange {
    EShaderStage    stageFlags;
    u32             offset;
    u32             size;
};

// Example layout creation
PipelineLayoutHandle CreateForwardPipelineLayout(IDevice* device) {
    // Descriptor set layouts
    auto globalLayout = device->CreateDescriptorSetLayout({
        .bindings = {
            { .binding = 0, .type = EDescriptorType::UniformBuffer, .count = 1, 
              .stages = EShaderStage::Vertex | EShaderStage::Pixel },  // Camera/view data
            { .binding = 1, .type = EDescriptorType::SampledTexture, .count = 1024, 
              .stages = EShaderStage::Pixel, .flags = EDescriptorBindingFlags::PartiallyBound },  // Bindless textures
        }
    }).value();
    
    auto materialLayout = device->CreateDescriptorSetLayout({
        .bindings = {
            { .binding = 0, .type = EDescriptorType::UniformBuffer, .count = 1,
              .stages = EShaderStage::Pixel },  // Material parameters
        }
    }).value();
    
    // Push constants for per-draw data
    PushConstantRange pushConstant{
        .stageFlags = EShaderStage::Vertex,
        .offset = 0,
        .size = sizeof(DrawPushConstants),  // Transform, material index
    };
    
    return device->CreatePipelineLayout({
        .setLayouts = { globalLayout, materialLayout },
        .pushConstantRanges = { pushConstant },
        .debugName = "Forward Pipeline Layout",
    }).value();
}
```

---

## Shader Stages

```cpp
enum class EShaderStage : u32 {
    None            = 0,
    Vertex          = 1 << 0,
    TessControl     = 1 << 1,   // Hull shader (DX12)
    TessEvaluation  = 1 << 2,   // Domain shader (DX12)
    Geometry        = 1 << 3,
    Pixel           = 1 << 4,   // Fragment shader (Vulkan)
    Compute         = 1 << 5,
    
    // Mesh shading pipeline
    Task            = 1 << 6,   // Amplification shader (DX12)
    Mesh            = 1 << 7,
    
    // Ray tracing
    RayGeneration   = 1 << 8,
    AnyHit          = 1 << 9,
    ClosestHit      = 1 << 10,
    Miss            = 1 << 11,
    Intersection    = 1 << 12,
    Callable        = 1 << 13,
    
    AllGraphics     = Vertex | TessControl | TessEvaluation | Geometry | Pixel,
    All             = 0xFFFFFFFF,
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EShaderStage)
```

---

## Shader Module

```cpp
struct ShaderCreateInfo {
    EShaderStage                stage;
    std::span<const u8>         code;           // SPIR-V or DXIL bytecode
    const char*                 entryPoint = "main";
    const char*                 debugName = nullptr;
    
    // Specialization constants
    std::span<const SpecializationConstant>     specializations;
    const void*                                 specializationData = nullptr;
};

// Shader creation
Expected<ShaderHandle> LoadVertexShader(IDevice* device, const std::filesystem::path& path) {
    auto bytecode = LoadBinaryFile(path);
    if (!bytecode) {
        return Unexpected(std::format("Failed to load shader: {}", path.string()));
    }
    
    return device->CreateShader({
        .stage = EShaderStage::Vertex,
        .code = *bytecode,
        .entryPoint = "main",
        .debugName = path.filename().string().c_str(),
    });
}
```

---

## Pipeline Cache

### Caching System

```cpp
class PipelineCache {
public:
    void Initialize(IDevice* device, const std::filesystem::path& cachePath) {
        m_Device = device;
        m_CachePath = cachePath;
        
        // Load existing cache from disk
        if (std::filesystem::exists(cachePath)) {
            auto data = LoadBinaryFile(cachePath);
            if (data) {
                m_CacheData = std::move(*data);
                InitializeFromData();
            }
        }
    }
    
    void SaveToDisk() {
        // Serialize pipeline cache to disk
        auto data = SerializeCache();
        SaveBinaryFile(m_CachePath, data);
    }
    
    [[nodiscard]] PipelineHandle GetOrCreate(const GraphicsPipelineCreateInfo& info) {
        // Generate hash from pipeline configuration
        u64 hash = HashPipelineInfo(info);
        
        // Check cache
        auto it = m_GraphicsPipelines.find(hash);
        if (it != m_GraphicsPipelines.end()) {
            return it->second;
        }
        
        // Create new pipeline
        auto result = m_Device->CreateGraphicsPipeline(info);
        if (result) {
            m_GraphicsPipelines[hash] = *result;
            return *result;
        }
        
        return PipelineHandle{};
    }
    
    [[nodiscard]] PipelineHandle GetOrCreate(const ComputePipelineCreateInfo& info) {
        u64 hash = HashPipelineInfo(info);
        
        auto it = m_ComputePipelines.find(hash);
        if (it != m_ComputePipelines.end()) {
            return it->second;
        }
        
        auto result = m_Device->CreateComputePipeline(info);
        if (result) {
            m_ComputePipelines[hash] = *result;
            return *result;
        }
        
        return PipelineHandle{};
    }

private:
    IDevice*                                m_Device = nullptr;
    std::filesystem::path                   m_CachePath;
    std::vector<u8>                         m_CacheData;
    std::unordered_map<u64, PipelineHandle> m_GraphicsPipelines;
    std::unordered_map<u64, PipelineHandle> m_ComputePipelines;
};
```

---

## Common Pipeline Configurations

```cpp
namespace PipelineConfigs {

// Opaque geometry (deferred GBuffer)
inline GraphicsPipelineCreateInfo GBuffer() {
    return GraphicsPipelineCreateInfo{
        .rasterization = {
            .cullMode = ECullMode::Back,
            .frontFace = EFrontFace::CounterClockwise,
        },
        .depthStencil = {
            .depthTestEnable = true,
            .depthWriteEnable = true,
            .depthCompareOp = ECompareOp::Less,
        },
        .colorBlendAttachments = { 
            BlendStates::Opaque(),  // Albedo
            BlendStates::Opaque(),  // Normal
            BlendStates::Opaque(),  // Material
        },
        .dynamicStates = DefaultDynamicStates,
    };
}

// Shadow map
inline GraphicsPipelineCreateInfo ShadowMap() {
    return GraphicsPipelineCreateInfo{
        .rasterization = {
            .cullMode = ECullMode::Front,  // Reduce peter-panning
            .depthBiasEnable = true,
            .depthBiasConstantFactor = 1.25f,
            .depthBiasSlopeFactor = 1.75f,
        },
        .depthStencil = {
            .depthTestEnable = true,
            .depthWriteEnable = true,
            .depthCompareOp = ECompareOp::Less,
        },
        .colorBlendAttachments = {},  // No color attachments
        .dynamicStates = DefaultDynamicStates,
    };
}

// Full-screen quad (post-processing)
inline GraphicsPipelineCreateInfo FullScreen() {
    return GraphicsPipelineCreateInfo{
        .topology = EPrimitiveTopology::TriangleList,
        .rasterization = {
            .cullMode = ECullMode::None,
        },
        .depthStencil = {
            .depthTestEnable = false,
            .depthWriteEnable = false,
        },
        .colorBlendAttachments = { BlendStates::Opaque() },
        .dynamicStates = DefaultDynamicStates,
    };
}

// Transparent geometry
inline GraphicsPipelineCreateInfo Transparent() {
    return GraphicsPipelineCreateInfo{
        .rasterization = {
            .cullMode = ECullMode::None,  // Render both sides
        },
        .depthStencil = {
            .depthTestEnable = true,
            .depthWriteEnable = false,  // Don't write depth
            .depthCompareOp = ECompareOp::Less,
        },
        .colorBlendAttachments = { BlendStates::AlphaBlend() },
        .dynamicStates = DefaultDynamicStates,
    };
}

// Wireframe debug
inline GraphicsPipelineCreateInfo Wireframe() {
    return GraphicsPipelineCreateInfo{
        .rasterization = {
            .polygonMode = EPolygonMode::Line,
            .cullMode = ECullMode::None,
            .lineWidth = 1.0f,
        },
        .depthStencil = {
            .depthTestEnable = true,
            .depthWriteEnable = false,
        },
        .colorBlendAttachments = { BlendStates::Opaque() },
        .dynamicStates = DefaultDynamicStates,
    };
}

} // namespace PipelineConfigs
```

---

## Backend Implementation

### DirectX 12

```cpp
namespace dx12 {

PipelineHandle DeviceDX12::CreateGraphicsPipeline(const GraphicsPipelineCreateInfo& info) {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    
    // Shaders
    if (info.vertexShader.IsValid()) {
        auto* shader = m_Shaders.Get(info.vertexShader);
        desc.VS = { shader->bytecode.data(), shader->bytecode.size() };
    }
    if (info.pixelShader.IsValid()) {
        auto* shader = m_Shaders.Get(info.pixelShader);
        desc.PS = { shader->bytecode.data(), shader->bytecode.size() };
    }
    // ... other shader stages
    
    // Input layout
    std::vector<D3D12_INPUT_ELEMENT_DESC> inputElements;
    for (const auto& attr : info.vertexAttributes) {
        inputElements.push_back({
            .SemanticName = GetSemanticName(attr.location),
            .SemanticIndex = GetSemanticIndex(attr.location),
            .Format = ToDXGIFormat(attr.format),
            .InputSlot = attr.binding,
            .AlignedByteOffset = attr.offset,
            .InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
        });
    }
    desc.InputLayout = { inputElements.data(), static_cast<UINT>(inputElements.size()) };
    
    // Rasterizer state
    desc.RasterizerState = {
        .FillMode = ToD3D12FillMode(info.rasterization.polygonMode),
        .CullMode = ToD3D12CullMode(info.rasterization.cullMode),
        .FrontCounterClockwise = info.rasterization.frontFace == EFrontFace::CounterClockwise,
        .DepthBias = static_cast<INT>(info.rasterization.depthBiasConstantFactor),
        .DepthBiasClamp = info.rasterization.depthBiasClamp,
        .SlopeScaledDepthBias = info.rasterization.depthBiasSlopeFactor,
        .DepthClipEnable = !info.rasterization.depthClampEnable,
        .ConservativeRaster = info.rasterization.conservativeRasterization 
            ? D3D12_CONSERVATIVE_RASTERIZATION_MODE_ON 
            : D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF,
    };
    
    // ... depth/stencil, blend state, etc.
    
    ComPtr<ID3D12PipelineState> pso;
    HRESULT hr = m_Device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
    
    if (FAILED(hr)) {
        return PipelineHandle{};
    }
    
    return m_Pipelines.Insert(PipelineDX12{
        .pso = std::move(pso),
        .type = EPipelineType::Graphics,
    });
}

} // namespace dx12
```

### Vulkan

```cpp
namespace vk {

PipelineHandle DeviceVk::CreateGraphicsPipeline(const GraphicsPipelineCreateInfo& info) {
    // Shader stages
    std::vector<VkPipelineShaderStageCreateInfo> shaderStages;
    
    if (info.vertexShader.IsValid()) {
        auto* shader = m_Shaders.Get(info.vertexShader);
        shaderStages.push_back({
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = shader->module,
            .pName = shader->entryPoint.c_str(),
        });
    }
    // ... other shader stages
    
    // Vertex input
    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    // ... convert from RHI types
    
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = static_cast<u32>(bindings.size());
    vertexInput.pVertexBindingDescriptions = bindings.data();
    vertexInput.vertexAttributeDescriptionCount = static_cast<u32>(attributes.size());
    vertexInput.pVertexAttributeDescriptions = attributes.data();
    
    // Dynamic rendering (no render pass needed)
    VkPipelineRenderingCreateInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    renderingInfo.colorAttachmentCount = static_cast<u32>(info.colorFormats.size());
    std::vector<VkFormat> colorFormats;
    for (auto fmt : info.colorFormats) {
        colorFormats.push_back(ToVkFormat(fmt));
    }
    renderingInfo.pColorAttachmentFormats = colorFormats.data();
    renderingInfo.depthAttachmentFormat = ToVkFormat(info.depthStencilFormat);
    
    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.pNext = &renderingInfo;
    // ... fill remaining fields
    
    VkPipeline pipeline;
    VkResult result = vkCreateGraphicsPipelines(m_Device, m_PipelineCache, 1, &pipelineInfo, nullptr, &pipeline);
    
    if (result != VK_SUCCESS) {
        return PipelineHandle{};
    }
    
    return m_Pipelines.Insert(PipelineVk{
        .pipeline = pipeline,
        .type = EPipelineType::Graphics,
    });
}

} // namespace vk
```

---

## Best Practices

### Do's

1. **Cache pipelines** - PSO creation is expensive, cache aggressively
2. **Use dynamic state** - Viewport/scissor should always be dynamic
3. **Pre-compile pipelines** - Create during loading, not during gameplay
4. **Hash configurations** - Use consistent hashing for cache lookups
5. **Serialize to disk** - Save pipeline cache between runs

### Don'ts

1. **Don't create per-frame** - Pipeline creation causes hitches
2. **Don't use too many variants** - Combinatorial explosion is real
3. **Don't ignore validation errors** - Fix them before shipping
4. **Don't forget dynamic state** - Static viewport breaks resizing
5. **Don't mix incompatible layouts** - All sets must match

---

## Next Steps

Continue to [05-synchronization.md](05-synchronization.md) to learn about GPU synchronization primitives.
