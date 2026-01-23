# Shader System

## Overview

The shader system handles compilation, caching, and reflection of shaders for both DX12 (DXIL) and Vulkan (SPIR-V). A unified HLSL source with cross-compilation provides the best developer experience.

---

## Architecture

```

                        Shader Pipeline                                  
                                                                          
  Source Files (HLSL)                                                    
                                                                         
                                                                         
  
                DirectX Shader Compiler (DXC)                         
                              
       DXIL Output                  SPIR-V Output                 
       (DX12)                       (Vulkan)                      
                              
  
                                                                        
                                                                        
                                  
     Reflection                            Reflection               
     (DXIL)                                (SPIRV-Cross)            
                                  
                                                                        
                                                                        
   
                      Shader Cache (Disk + Memory)                    
   

```

---

## Shader Compilation

### Shader Compiler Interface

```cpp
enum class EShaderStage : u8 {
    Vertex      = 1 << 0,
    Hull        = 1 << 1,
    Domain      = 1 << 2,
    Geometry    = 1 << 3,
    Pixel       = 1 << 4,
    Compute     = 1 << 5,
    
    // Mesh shading
    Amplification = 1 << 6,
    Mesh          = 1 << 7,
    
    // Ray tracing
    RayGeneration   = 1 << 8,
    Miss            = 1 << 9,
    ClosestHit      = 1 << 10,
    AnyHit          = 1 << 11,
    Intersection    = 1 << 12,
    Callable        = 1 << 13,
    
    All         = 0xFF,
    AllGraphics = Vertex | Hull | Domain | Geometry | Pixel,
};

LUMINE_DEFINE_ENUM_FLAG_OPERATORS(EShaderStage)

enum class EShaderModel : u8 {
    SM_6_0,     // Wave intrinsics
    SM_6_1,     // View instancing, barycentrics
    SM_6_2,     // Float16, denorm modes
    SM_6_3,     // Ray tracing
    SM_6_4,     // Integer dot product, sampler feedback
    SM_6_5,     // Ray query, mesh shaders
    SM_6_6,     // Dynamic resources, 64-bit atomics
    SM_6_7,     // Shader model 6.7
};

struct ShaderDefine {
    std::string     name;
    std::string     value;
};

struct ShaderCompileInfo {
    std::string_view                source;         // HLSL source code
    std::string_view                entryPoint;     // e.g., "main"
    EShaderStage                    stage;
    EShaderModel                    shaderModel = EShaderModel::SM_6_5;
    std::span<const ShaderDefine>   defines;
    std::span<const std::string>    includePaths;
    bool                            debugInfo = false;
    bool                            optimize = true;
    const char*                     fileName = nullptr;  // For error messages
};

struct ShaderCompileResult {
    std::vector<u8>                 bytecode;
    std::string                     errors;
    std::string                     warnings;
    bool                            success = false;
};
```

### DXC Compiler Wrapper

```cpp
class ShaderCompiler {
public:
    void Initialize() {
        // Load DXC library
        DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&m_Compiler));
        DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&m_Utils));
        DxcCreateInstance(CLSID_DxcLibrary, IID_PPV_ARGS(&m_Library));
        
        // Create include handler
        m_Utils->CreateDefaultIncludeHandler(&m_IncludeHandler);
    }
    
    [[nodiscard]] ShaderCompileResult CompileToSpirV(const ShaderCompileInfo& info) {
        return CompileInternal(info, true);
    }
    
    [[nodiscard]] ShaderCompileResult CompileToDxil(const ShaderCompileInfo& info) {
        return CompileInternal(info, false);
    }

private:
    [[nodiscard]] ShaderCompileResult CompileInternal(const ShaderCompileInfo& info, 
                                                       bool spirv) {
        ShaderCompileResult result;
        
        // Build arguments
        std::vector<LPCWSTR> args;
        
        // Entry point
        std::wstring entryPointW = ToWide(info.entryPoint);
        args.push_back(L"-E");
        args.push_back(entryPointW.c_str());
        
        // Target profile
        std::wstring profile = GetTargetProfile(info.stage, info.shaderModel);
        args.push_back(L"-T");
        args.push_back(profile.c_str());
        
        // SPIR-V output for Vulkan
        if (spirv) {
            args.push_back(L"-spirv");
            args.push_back(L"-fspv-target-env=vulkan1.3");
            args.push_back(L"-fvk-use-dx-layout");
            args.push_back(L"-fvk-use-dx-position-w");
        }
        
        // Optimization
        if (info.optimize) {
            args.push_back(L"-O3");
        } else {
            args.push_back(L"-Od");
        }
        
        // Debug info
        if (info.debugInfo) {
            args.push_back(L"-Zi");
            args.push_back(L"-Qembed_debug");
        }
        
        // Additional flags
        args.push_back(L"-HV");
        args.push_back(L"2021");  // HLSL 2021
        args.push_back(L"-enable-16bit-types");
        
        // Defines
        std::vector<std::wstring> defineStrs;
        for (const auto& define : info.defines) {
            defineStrs.push_back(L"-D" + ToWide(define.name + "=" + define.value));
            args.push_back(defineStrs.back().c_str());
        }
        
        // Include paths
        for (const auto& path : info.includePaths) {
            args.push_back(L"-I");
            defineStrs.push_back(ToWide(path));
            args.push_back(defineStrs.back().c_str());
        }
        
        // Create source blob
        ComPtr<IDxcBlobEncoding> sourceBlob;
        m_Utils->CreateBlob(info.source.data(), 
                           static_cast<u32>(info.source.size()),
                           CP_UTF8, &sourceBlob);
        
        DxcBuffer sourceBuffer{};
        sourceBuffer.Ptr = sourceBlob->GetBufferPointer();
        sourceBuffer.Size = sourceBlob->GetBufferSize();
        sourceBuffer.Encoding = 0;
        
        // Compile
        ComPtr<IDxcResult> compileResult;
        m_Compiler->Compile(&sourceBuffer, args.data(), 
                            static_cast<u32>(args.size()),
                            m_IncludeHandler.Get(),
                            IID_PPV_ARGS(&compileResult));
        
        // Check status
        HRESULT status;
        compileResult->GetStatus(&status);
        result.success = SUCCEEDED(status);
        
        // Get errors/warnings
        ComPtr<IDxcBlobUtf8> errors;
        compileResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
        if (errors && errors->GetStringLength() > 0) {
            result.errors = errors->GetStringPointer();
        }
        
        // Get bytecode
        if (result.success) {
            ComPtr<IDxcBlob> bytecode;
            compileResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&bytecode), nullptr);
            result.bytecode.resize(bytecode->GetBufferSize());
            std::memcpy(result.bytecode.data(), bytecode->GetBufferPointer(),
                       bytecode->GetBufferSize());
        }
        
        return result;
    }
    
    [[nodiscard]] std::wstring GetTargetProfile(EShaderStage stage, EShaderModel sm) {
        const wchar_t* stageStr = nullptr;
        switch (stage) {
            case EShaderStage::Vertex:   stageStr = L"vs"; break;
            case EShaderStage::Hull:     stageStr = L"hs"; break;
            case EShaderStage::Domain:   stageStr = L"ds"; break;
            case EShaderStage::Geometry: stageStr = L"gs"; break;
            case EShaderStage::Pixel:    stageStr = L"ps"; break;
            case EShaderStage::Compute:  stageStr = L"cs"; break;
            case EShaderStage::Mesh:     stageStr = L"ms"; break;
            case EShaderStage::Amplification: stageStr = L"as"; break;
            default: stageStr = L"lib"; break;
        }
        
        const wchar_t* smStr = nullptr;
        switch (sm) {
            case EShaderModel::SM_6_0: smStr = L"6_0"; break;
            case EShaderModel::SM_6_5: smStr = L"6_5"; break;
            case EShaderModel::SM_6_6: smStr = L"6_6"; break;
            default: smStr = L"6_5"; break;
        }
        
        return std::wstring(stageStr) + L"_" + smStr;
    }
    
    ComPtr<IDxcCompiler3>       m_Compiler;
    ComPtr<IDxcUtils>           m_Utils;
    ComPtr<IDxcLibrary>         m_Library;
    ComPtr<IDxcIncludeHandler>  m_IncludeHandler;
};
```

---

## Shader Reflection

### Reflection Data

```cpp
struct ShaderResourceBinding {
    std::string         name;
    EDescriptorType     type;
    u32                 set;
    u32                 binding;
    u32                 count;
    EShaderStage        stages;
};

struct ShaderPushConstant {
    std::string         name;
    u32                 offset;
    u32                 size;
    EShaderStage        stages;
};

struct ShaderVertexAttribute {
    std::string         semantic;
    u32                 location;
    EFormat             format;
    u32                 offset;
};

struct ShaderReflection {
    std::vector<ShaderResourceBinding>  resources;
    std::vector<ShaderPushConstant>     pushConstants;
    std::vector<ShaderVertexAttribute>  inputAttributes;
    std::vector<ShaderVertexAttribute>  outputAttributes;
    uint3                               computeWorkGroupSize = {1, 1, 1};
};

// Extract reflection from SPIR-V using spirv-cross
ShaderReflection ReflectSpirV(std::span<const u32> spirv) {
    spirv_cross::Compiler compiler(spirv.data(), spirv.size());
    spirv_cross::ShaderResources resources = compiler.get_shader_resources();
    
    ShaderReflection reflection;
    
    // Uniform buffers
    for (const auto& ubo : resources.uniform_buffers) {
        reflection.resources.push_back({
            .name = ubo.name,
            .type = EDescriptorType::UniformBuffer,
            .set = compiler.get_decoration(ubo.id, spv::DecorationDescriptorSet),
            .binding = compiler.get_decoration(ubo.id, spv::DecorationBinding),
            .count = 1,
        });
    }
    
    // Storage buffers
    for (const auto& ssbo : resources.storage_buffers) {
        reflection.resources.push_back({
            .name = ssbo.name,
            .type = EDescriptorType::StorageBuffer,
            .set = compiler.get_decoration(ssbo.id, spv::DecorationDescriptorSet),
            .binding = compiler.get_decoration(ssbo.id, spv::DecorationBinding),
            .count = 1,
        });
    }
    
    // Sampled images
    for (const auto& image : resources.sampled_images) {
        reflection.resources.push_back({
            .name = image.name,
            .type = EDescriptorType::CombinedImageSampler,
            .set = compiler.get_decoration(image.id, spv::DecorationDescriptorSet),
            .binding = compiler.get_decoration(image.id, spv::DecorationBinding),
            .count = GetArraySize(compiler, image),
        });
    }
    
    // Push constants
    if (!resources.push_constant_buffers.empty()) {
        auto& pc = resources.push_constant_buffers[0];
        auto& type = compiler.get_type(pc.base_type_id);
        
        reflection.pushConstants.push_back({
            .name = pc.name,
            .offset = 0,
            .size = static_cast<u32>(compiler.get_declared_struct_size(type)),
        });
    }
    
    return reflection;
}
```

---

## Shader Cache

### Cache Implementation

```cpp
class ShaderCache {
public:
    void Initialize(const std::filesystem::path& cacheDir) {
        m_CacheDir = cacheDir;
        std::filesystem::create_directories(cacheDir);
        LoadCacheIndex();
    }
    
    struct CacheKey {
        std::string         sourceHash;     // Hash of source + defines
        EShaderStage        stage;
        bool                spirv;          // SPIR-V or DXIL
        EShaderModel        shaderModel;
    };
    
    [[nodiscard]] std::optional<std::vector<u8>> Get(const CacheKey& key) {
        std::string keyStr = MakeKeyString(key);
        
        // Check memory cache
        {
            std::shared_lock lock(m_Mutex);
            auto it = m_MemoryCache.find(keyStr);
            if (it != m_MemoryCache.end()) {
                return it->second;
            }
        }
        
        // Check disk cache
        std::filesystem::path filePath = m_CacheDir / (keyStr + ".bin");
        if (std::filesystem::exists(filePath)) {
            auto data = ReadBinaryFile(filePath);
            
            // Populate memory cache
            {
                std::unique_lock lock(m_Mutex);
                m_MemoryCache[keyStr] = data;
            }
            
            return data;
        }
        
        return std::nullopt;
    }
    
    void Put(const CacheKey& key, std::span<const u8> bytecode) {
        std::string keyStr = MakeKeyString(key);
        
        // Store in memory
        {
            std::unique_lock lock(m_Mutex);
            m_MemoryCache[keyStr] = std::vector<u8>(bytecode.begin(), bytecode.end());
        }
        
        // Store on disk
        std::filesystem::path filePath = m_CacheDir / (keyStr + ".bin");
        WriteBinaryFile(filePath, bytecode);
    }
    
    [[nodiscard]] static std::string HashSource(std::string_view source,
                                                std::span<const ShaderDefine> defines) {
        // Use SHA-256 or xxHash for speed
        XXH64_state_t state;
        XXH64_reset(&state, 0);
        XXH64_update(&state, source.data(), source.size());
        
        for (const auto& define : defines) {
            XXH64_update(&state, define.name.data(), define.name.size());
            XXH64_update(&state, define.value.data(), define.value.size());
        }
        
        u64 hash = XXH64_digest(&state);
        
        // Convert to hex string
        char buf[17];
        snprintf(buf, sizeof(buf), "%016llx", hash);
        return buf;
    }

private:
    std::filesystem::path                           m_CacheDir;
    std::shared_mutex                               m_Mutex;
    std::unordered_map<std::string, std::vector<u8>> m_MemoryCache;
};
```

---

## Shader Library

### Unified Shader Management

```cpp
struct ShaderVariant {
    std::vector<ShaderDefine>   defines;
    std::vector<u8>             spirv;
    std::vector<u8>             dxil;
    ShaderReflection            reflection;
};

struct ShaderModuleTag {};
using ShaderModuleHandle = Handle<ShaderModuleTag>;

class ShaderLibrary {
public:
    void Initialize(IDevice* device, const std::filesystem::path& shaderDir) {
        m_Device = device;
        m_ShaderDir = shaderDir;
        m_Compiler.Initialize();
        m_Cache.Initialize(shaderDir / "cache");
    }
    
    [[nodiscard]] ShaderModuleHandle LoadShader(const std::string& name,
                                                EShaderStage stage,
                                                std::span<const ShaderDefine> defines = {}) {
        std::string sourceFile = (m_ShaderDir / (name + ".hlsl")).string();
        std::string source = ReadTextFile(sourceFile);
        
        // Check cache
        std::string hash = ShaderCache::HashSource(source, defines);
        ShaderCache::CacheKey key{
            .sourceHash = hash,
            .stage = stage,
            .spirv = (m_Device->GetBackendType() == EBackendType::Vulkan),
            .shaderModel = EShaderModel::SM_6_5,
        };
        
        std::vector<u8> bytecode;
        
        if (auto cached = m_Cache.Get(key)) {
            bytecode = std::move(*cached);
        } else {
            // Compile
            ShaderCompileInfo info{
                .source = source,
                .entryPoint = "main",
                .stage = stage,
                .defines = defines,
                .fileName = sourceFile.c_str(),
            };
            
            ShaderCompileResult result = key.spirv 
                ? m_Compiler.CompileToSpirV(info)
                : m_Compiler.CompileToDxil(info);
            
            if (!result.success) {
                LUMINE_ERROR("Shader compilation failed: {}", result.errors);
                return ShaderModuleHandle{};
            }
            
            bytecode = std::move(result.bytecode);
            m_Cache.Put(key, bytecode);
        }
        
        // Create shader module
        return m_Device->CreateShaderModule({
            .bytecode = bytecode,
            .stage = stage,
            .entryPoint = "main",
        }).value();
    }
    
    void ReloadShaders() {
        // Watch for file changes in development
        for (const auto& [name, modules] : m_LoadedShaders) {
            // Recompile and recreate modules
        }
    }

private:
    IDevice*                    m_Device = nullptr;
    std::filesystem::path       m_ShaderDir;
    ShaderCompiler              m_Compiler;
    ShaderCache                 m_Cache;
    std::unordered_map<std::string, std::vector<ShaderModuleHandle>> m_LoadedShaders;
};
```

---

## Common Shader Patterns

### Include System

```hlsl
// Common.hlsli - Shared definitions
#ifndef COMMON_HLSLI
#define COMMON_HLSLI

// Types
typedef float2 vec2;
typedef float3 vec3;
typedef float4 vec4;
typedef float4x4 mat4;

// Constants
static const float PI = 3.14159265359;
static const float EPSILON = 1e-6;

// Bindless resources
Texture2D<float4> g_Textures[]          : register(t0, space0);
SamplerState g_Samplers[]               : register(s0, space0);
ByteAddressBuffer g_Buffers[]           : register(t0, space1);

// Frame data (set 1)
cbuffer FrameData : register(b0, space1) {
    mat4    g_ViewMatrix;
    mat4    g_ProjMatrix;
    mat4    g_ViewProjMatrix;
    mat4    g_InvViewProjMatrix;
    vec4    g_CameraPosition;
    vec4    g_ScreenSize;       // xy = size, zw = 1/size
    float   g_Time;
    float   g_DeltaTime;
    uint    g_FrameIndex;
    uint    _pad0;
};

#endif // COMMON_HLSLI
```

### Cross-Platform Macros

```hlsl
// Platform.hlsli - Platform abstraction
#ifndef PLATFORM_HLSLI
#define PLATFORM_HLSLI

#ifdef __spirv__
    #define VULKAN 1
    #define PUSH_CONSTANT [[vk::push_constant]]
    #define LOCATION(x) [[vk::location(x)]]
#else
    #define DX12 1
    #define PUSH_CONSTANT
    #define LOCATION(x)
#endif

// Texture sampling helpers
float4 SampleBindless(uint texIndex, uint samplerIndex, float2 uv) {
    return g_Textures[texIndex].Sample(g_Samplers[samplerIndex], uv);
}

float4 SampleBindlessLevel(uint texIndex, uint samplerIndex, float2 uv, float lod) {
    return g_Textures[texIndex].SampleLevel(g_Samplers[samplerIndex], uv, lod);
}

#endif // PLATFORM_HLSLI
```

---

## Best Practices

### Do's

1. **Use HLSL as single source** - DXC compiles to both DXIL and SPIR-V
2. **Cache compiled shaders** - Compilation is expensive
3. **Use shader model 6.5+** - Modern features and optimizations
4. **Include debug info in development** - Essential for debugging
5. **Validate SPIR-V** - Use spirv-val in debug builds

### Don'ts

1. **Don't recompile every frame** - Cache aggressively
2. **Don't ignore shader warnings** - Often indicate real issues
3. **Don't use legacy HLSL** - Prefer modern HLSL 2021
4. **Don't hardcode binding numbers** - Use reflection
5. **Don't skip optimization** - Release shaders should be optimized

---

## Next Steps

Continue to [12-best-practices.md](12-best-practices.md) for performance guidelines.
