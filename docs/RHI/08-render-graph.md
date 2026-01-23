# Render Graph / Frame Graph

## Overview

The Render Graph (also known as Frame Graph) is a high-level abstraction that declares all render passes and their dependencies for a frame. It automatically handles resource barriers, transient resource allocation, and optimal execution ordering.

---

## Architecture

```

                           Render Graph System                           
                                                                          
  
                            Setup Phase                                
    Declare passes  Declare resources  Declare dependencies         
  
                                                                         
  
                           Compile Phase                               
    Cull unused passes  Build execution order  Allocate resources   
    Calculate barriers  Merge compatible passes  Optimize           
  
                                                                         
  
                          Execute Phase                                
    Issue barriers  Execute passes  Present                         
  

```

---

## Resource Declaration

### Virtual Resources

```cpp
// Resources are virtual until the graph is compiled
struct RenderGraphResourceTag {};
using RGResourceHandle = Handle<RenderGraphResourceTag>;

struct RGBufferHandle : RGResourceHandle {};
struct RGTextureHandle : RGResourceHandle {};

struct RGTextureDesc {
    u32             width = 0;
    u32             height = 0;
    u32             depth = 1;
    u32             mipLevels = 1;
    u32             arrayLayers = 1;
    EFormat         format = EFormat::RGBA8_UNORM;
    ESampleCount    samples = ESampleCount::x1;
    ETextureUsage   usage = ETextureUsage::RenderTarget;
    const char*     name = nullptr;
};

struct RGBufferDesc {
    u64             size = 0;
    EBufferUsage    usage = EBufferUsage::Storage;
    const char*     name = nullptr;
};

// Resource import/export for external resources
struct RGTextureImportInfo {
    TextureHandle   texture;
    EResourceState  initialState;
    EResourceState  finalState;     // State after frame completes
};
```

---

## Pass Declaration

### Pass Types and Interface

```cpp
enum class ERenderGraphPassType : u8 {
    Graphics,       // Rasterization pass
    Compute,        // Compute dispatch
    Copy,           // Transfer/copy operations
    AsyncCompute,   // Runs on async compute queue
    Present,        // Swapchain presentation
};

enum class ERenderGraphResourceAccess : u8 {
    Read,           // Read-only access
    Write,          // Write-only access
    ReadWrite,      // Read-write access
};

class RenderGraphPassBuilder {
public:
    // Texture operations
    RGTextureHandle CreateTexture(const RGTextureDesc& desc);
    RGTextureHandle Read(RGTextureHandle texture, EResourceState state = EResourceState::ShaderRead);
    RGTextureHandle Write(RGTextureHandle texture, EResourceState state = EResourceState::RenderTarget);
    RGTextureHandle ReadWrite(RGTextureHandle texture);
    
    // Render target setup
    void SetRenderTarget(u32 index, RGTextureHandle texture, 
                         const ClearValue& clear = {});
    void SetDepthStencil(RGTextureHandle texture, 
                         const ClearValue& clear = {});
    
    // Buffer operations
    RGBufferHandle CreateBuffer(const RGBufferDesc& desc);
    RGBufferHandle Read(RGBufferHandle buffer, EResourceState state = EResourceState::ConstantBuffer);
    RGBufferHandle Write(RGBufferHandle buffer, EResourceState state = EResourceState::UnorderedAccess);
    
    // External resources
    RGTextureHandle Import(const RGTextureImportInfo& info);
    RGBufferHandle Import(BufferHandle buffer, EResourceState state);
    
    // Pass configuration
    void SetAsyncCompute(bool async);
    void SetViewport(const Viewport& viewport);
    
private:
    struct ResourceUsage {
        RGResourceHandle    handle;
        ERenderGraphResourceAccess access;
        EResourceState      state;
    };
    
    std::vector<ResourceUsage>  m_ResourceUsages;
    ERenderGraphPassType        m_Type = ERenderGraphPassType::Graphics;
    RenderPassConfig            m_RenderPassConfig;
};
```

---

## Render Graph Class

### Core Interface

```cpp
class RenderGraph {
public:
    void BeginFrame();
    void EndFrame();
    
    // Import external resources
    RGTextureHandle ImportTexture(TextureHandle texture, 
                                  EResourceState currentState,
                                  EResourceState finalState = EResourceState::Present);
    RGBufferHandle ImportBuffer(BufferHandle buffer, EResourceState currentState);
    
    // Add render passes
    template<typename SetupFunc, typename ExecuteFunc>
    void AddPass(std::string_view name, 
                 ERenderGraphPassType type,
                 SetupFunc&& setup, 
                 ExecuteFunc&& execute);
    
    // Compile and execute
    void Compile();
    void Execute(ICommandList* cmd);
    
    // Access compiled resources
    [[nodiscard]] TextureHandle GetTexture(RGTextureHandle handle) const;
    [[nodiscard]] BufferHandle GetBuffer(RGBufferHandle handle) const;

private:
    struct PassData {
        std::string                             name;
        ERenderGraphPassType                    type;
        std::vector<RGResourceHandle>           reads;
        std::vector<RGResourceHandle>           writes;
        std::function<void(ICommandList*)>      execute;
        u32                                     refCount = 0;
        bool                                    hasSideEffects = false;
    };
    
    struct ResourceData {
        std::variant<RGTextureDesc, RGBufferDesc>   desc;
        std::variant<TextureHandle, BufferHandle>   physical;
        u32                                         firstWrite = ~0u;
        u32                                         lastRead = ~0u;
        bool                                        imported = false;
        EResourceState                              currentState;
    };
    
    std::vector<PassData>       m_Passes;
    std::vector<ResourceData>   m_Resources;
    std::vector<u32>            m_ExecutionOrder;
    IDevice*                    m_Device = nullptr;
};
```

---

## Usage Example

### Deferred Rendering Pipeline

```cpp
void SetupDeferredPipeline(RenderGraph& graph, FrameContext& frame) {
    // Import swapchain backbuffer
    RGTextureHandle backbuffer = graph.ImportTexture(
        frame.swapchainTexture,
        EResourceState::Present,
        EResourceState::Present
    );
    
    // Declare GBuffer textures (transient)
    RGTextureHandle gbufferAlbedo, gbufferNormal, gbufferDepth;
    
    // GBuffer Pass
    graph.AddPass("GBuffer", ERenderGraphPassType::Graphics,
        [&](RenderGraphPassBuilder& builder) {
            gbufferAlbedo = builder.CreateTexture({
                .width = frame.width, .height = frame.height,
                .format = EFormat::RGBA8_UNORM,
                .usage = ETextureUsage::RenderTarget | ETextureUsage::Sampled,
                .name = "GBuffer Albedo"
            });
            gbufferNormal = builder.CreateTexture({
                .width = frame.width, .height = frame.height,
                .format = EFormat::RGB10A2_UNORM,
                .usage = ETextureUsage::RenderTarget | ETextureUsage::Sampled,
                .name = "GBuffer Normal"
            });
            gbufferDepth = builder.CreateTexture({
                .width = frame.width, .height = frame.height,
                .format = EFormat::D32_FLOAT,
                .usage = ETextureUsage::DepthStencil | ETextureUsage::Sampled,
                .name = "GBuffer Depth"
            });
            
            builder.SetRenderTarget(0, gbufferAlbedo, { .color = {0, 0, 0, 1} });
            builder.SetRenderTarget(1, gbufferNormal, { .color = {0.5f, 0.5f, 1.0f, 0} });
            builder.SetDepthStencil(gbufferDepth, { .depth = 0.0f, .stencil = 0 });
        },
        [&](ICommandList* cmd, const RenderGraphContext& ctx) {
            cmd->SetPipeline(frame.gbufferPipeline);
            cmd->SetVertexBuffer(0, frame.meshBuffer);
            cmd->SetIndexBuffer(frame.indexBuffer, EIndexType::U32);
            cmd->BindDescriptorSet(0, frame.globalDescriptors);
            
            for (const auto& draw : frame.drawCalls) {
                cmd->PushConstants(EShaderStage::Vertex | EShaderStage::Pixel,
                    0, sizeof(draw.pushConstants), &draw.pushConstants);
                cmd->DrawIndexed(draw.indexCount, 1, draw.indexOffset, 0, 0);
            }
        });
    
    // SSAO Pass (reads depth, writes AO texture)
    RGTextureHandle aoTexture;
    graph.AddPass("SSAO", ERenderGraphPassType::Compute,
        [&](RenderGraphPassBuilder& builder) {
            builder.Read(gbufferDepth, EResourceState::NonPixelShader);
            builder.Read(gbufferNormal, EResourceState::NonPixelShader);
            
            aoTexture = builder.CreateTexture({
                .width = frame.width / 2, .height = frame.height / 2,
                .format = EFormat::R8_UNORM,
                .usage = ETextureUsage::Storage | ETextureUsage::Sampled,
                .name = "SSAO"
            });
            builder.Write(aoTexture, EResourceState::UnorderedAccess);
        },
        [&](ICommandList* cmd, const RenderGraphContext& ctx) {
            cmd->SetPipeline(frame.ssaoPipeline);
            cmd->BindDescriptorSet(0, frame.ssaoDescriptors);
            cmd->Dispatch((frame.width / 2 + 7) / 8, (frame.height / 2 + 7) / 8, 1);
        });
    
    // Lighting Pass (deferred shading)
    RGTextureHandle hdrColor;
    graph.AddPass("Lighting", ERenderGraphPassType::Graphics,
        [&](RenderGraphPassBuilder& builder) {
            builder.Read(gbufferAlbedo, EResourceState::ShaderRead);
            builder.Read(gbufferNormal, EResourceState::ShaderRead);
            builder.Read(gbufferDepth, EResourceState::ShaderRead);
            builder.Read(aoTexture, EResourceState::ShaderRead);
            
            hdrColor = builder.CreateTexture({
                .width = frame.width, .height = frame.height,
                .format = EFormat::RGBA16_FLOAT,
                .usage = ETextureUsage::RenderTarget | ETextureUsage::Sampled,
                .name = "HDR Color"
            });
            builder.SetRenderTarget(0, hdrColor);
        },
        [&](ICommandList* cmd, const RenderGraphContext& ctx) {
            cmd->SetPipeline(frame.deferredLightingPipeline);
            cmd->BindDescriptorSet(0, frame.lightingDescriptors);
            cmd->Draw(3, 1, 0, 0);  // Fullscreen triangle
        });
    
    // Tonemapping (final output)
    graph.AddPass("Tonemap", ERenderGraphPassType::Graphics,
        [&](RenderGraphPassBuilder& builder) {
            builder.Read(hdrColor, EResourceState::ShaderRead);
            builder.Write(backbuffer, EResourceState::RenderTarget);
            builder.SetRenderTarget(0, backbuffer);
        },
        [&](ICommandList* cmd, const RenderGraphContext& ctx) {
            cmd->SetPipeline(frame.tonemapPipeline);
            cmd->BindDescriptorSet(0, frame.tonemapDescriptors);
            cmd->Draw(3, 1, 0, 0);
        });
}
```

---

## Compilation

### Pass Culling

```cpp
void RenderGraph::CullUnusedPasses() {
    // Mark passes with side effects (writes to imported resources)
    for (auto& pass : m_Passes) {
        for (auto writeHandle : pass.writes) {
            if (m_Resources[writeHandle.index].imported) {
                pass.hasSideEffects = true;
                break;
            }
        }
    }
    
    // Backwards propagate reference counts
    for (i32 i = static_cast<i32>(m_Passes.size()) - 1; i >= 0; --i) {
        auto& pass = m_Passes[i];
        
        if (pass.hasSideEffects || pass.refCount > 0) {
            // This pass is needed, increment ref count on passes that produce its inputs
            for (auto readHandle : pass.reads) {
                auto& resource = m_Resources[readHandle.index];
                if (resource.firstWrite != ~0u) {
                    m_Passes[resource.firstWrite].refCount++;
                }
            }
        }
    }
    
    // Passes with refCount == 0 and no side effects are culled
}
```

### Barrier Calculation

```cpp
struct BarrierBatch {
    std::vector<TextureBarrier>     textureBarriers;
    std::vector<BufferBarrier>      bufferBarriers;
};

void RenderGraph::CalculateBarriers() {
    for (u32 passIdx : m_ExecutionOrder) {
        auto& pass = m_Passes[passIdx];
        BarrierBatch barriers;
        
        for (auto& usage : pass.resourceUsages) {
            auto& resource = m_Resources[usage.handle.index];
            
            if (resource.currentState != usage.state) {
                if (std::holds_alternative<RGTextureDesc>(resource.desc)) {
                    barriers.textureBarriers.push_back({
                        .texture = std::get<TextureHandle>(resource.physical),
                        .oldState = resource.currentState,
                        .newState = usage.state,
                        .subresource = AllSubresources,
                    });
                } else {
                    barriers.bufferBarriers.push_back({
                        .buffer = std::get<BufferHandle>(resource.physical),
                        .oldState = resource.currentState,
                        .newState = usage.state,
                    });
                }
                resource.currentState = usage.state;
            }
        }
        
        m_BarrierBatches[passIdx] = std::move(barriers);
    }
}
```

### Transient Resource Allocation

```cpp
void RenderGraph::AllocateTransientResources() {
    // Calculate resource lifetimes
    for (u32 i = 0; i < m_Resources.size(); ++i) {
        auto& resource = m_Resources[i];
        if (resource.imported) continue;
        
        // Find first write and last read in execution order
        for (u32 orderIdx = 0; orderIdx < m_ExecutionOrder.size(); ++orderIdx) {
            u32 passIdx = m_ExecutionOrder[orderIdx];
            auto& pass = m_Passes[passIdx];
            
            for (auto handle : pass.writes) {
                if (handle.index == i && resource.firstWrite == ~0u) {
                    resource.firstWrite = orderIdx;
                }
            }
            for (auto handle : pass.reads) {
                if (handle.index == i) {
                    resource.lastRead = orderIdx;
                }
            }
        }
    }
    
    // Allocate from transient resource pool with aliasing
    for (u32 i = 0; i < m_Resources.size(); ++i) {
        auto& resource = m_Resources[i];
        if (resource.imported) continue;
        
        if (std::holds_alternative<RGTextureDesc>(resource.desc)) {
            auto& desc = std::get<RGTextureDesc>(resource.desc);
            resource.physical = m_TransientPool.AllocateTexture(
                desc, resource.firstWrite, resource.lastRead);
        } else {
            auto& desc = std::get<RGBufferDesc>(resource.desc);
            resource.physical = m_TransientPool.AllocateBuffer(
                desc, resource.firstWrite, resource.lastRead);
        }
    }
}
```

---

## Execution

### Graph Execution

```cpp
void RenderGraph::Execute(ICommandList* cmd) {
    for (u32 passIdx : m_ExecutionOrder) {
        auto& pass = m_Passes[passIdx];
        
        if (pass.refCount == 0 && !pass.hasSideEffects) {
            continue;  // Skip culled pass
        }
        
        // Issue barriers
        auto& barriers = m_BarrierBatches[passIdx];
        if (!barriers.textureBarriers.empty() || !barriers.bufferBarriers.empty()) {
            cmd->Barrier(barriers.textureBarriers, barriers.bufferBarriers);
        }
        
        // Begin debug region
        cmd->BeginDebugLabel(pass.name);
        
        // Begin render pass if graphics
        if (pass.type == ERenderGraphPassType::Graphics) {
            cmd->BeginRenderPass(pass.renderPassConfig);
        }
        
        // Execute user callback
        RenderGraphContext ctx{ this, passIdx };
        pass.execute(cmd, ctx);
        
        // End render pass
        if (pass.type == ERenderGraphPassType::Graphics) {
            cmd->EndRenderPass();
        }
        
        cmd->EndDebugLabel();
    }
}
```

---

## Async Compute Integration

### Multi-Queue Scheduling

```cpp
struct AsyncComputePass {
    RGResourceHandle    outputResource;
    FenceHandle         fence;
    u64                 fenceValue;
};

void RenderGraph::ExecuteWithAsyncCompute(IQueue* graphicsQueue, IQueue* computeQueue) {
    std::vector<AsyncComputePass> pendingAsync;
    
    for (u32 passIdx : m_ExecutionOrder) {
        auto& pass = m_Passes[passIdx];
        
        if (pass.type == ERenderGraphPassType::AsyncCompute) {
            // Check if dependencies on graphics queue are satisfied
            WaitForGraphicsDependencies(computeQueue, pass);
            
            // Record and submit on compute queue
            auto cmdList = m_ComputeAllocator->GetCommandList();
            ExecutePass(cmdList, pass);
            
            AsyncComputePass asyncPass{
                .outputResource = pass.writes[0],
                .fence = m_ComputeFence,
                .fenceValue = m_ComputeFenceValue++,
            };
            
            computeQueue->Submit(cmdList, asyncPass.fence, asyncPass.fenceValue);
            pendingAsync.push_back(asyncPass);
        } else {
            // Wait for any async compute dependencies
            for (auto readHandle : pass.reads) {
                for (auto& async : pendingAsync) {
                    if (async.outputResource == readHandle) {
                        graphicsQueue->Wait(async.fence, async.fenceValue);
                    }
                }
            }
            
            // Execute on graphics queue
            ExecutePass(m_GraphicsCommandList, pass);
        }
    }
}
```

---

## Best Practices

### Do's

1. **Declare all resources upfront** - Enables optimal allocation
2. **Use transient resources** - Memory is reused across passes
3. **Mark imported resources** - Ensures proper final state
4. **Name passes and resources** - Invaluable for debugging
5. **Trust the barrier system** - Don't manually add barriers

### Don'ts

1. **Don't access resources outside passes** - Graph owns lifetime
2. **Don't retain RG handles across frames** - They're invalidated
3. **Don't create resources in execute** - Only in setup
4. **Don't skip compile step** - Required for correctness
5. **Don't manually track state** - Graph handles it

---

## Debug Visualization

```cpp
void RenderGraph::DumpGraphViz(std::ostream& out) const {
    out << "digraph RenderGraph {\n";
    out << "  rankdir=LR;\n";
    
    // Passes as boxes
    for (u32 i = 0; i < m_Passes.size(); ++i) {
        auto& pass = m_Passes[i];
        out << "  pass" << i << " [shape=box, label=\"" << pass.name << "\"];\n";
    }
    
    // Resources as ellipses
    for (u32 i = 0; i < m_Resources.size(); ++i) {
        auto& res = m_Resources[i];
        std::string name = std::holds_alternative<RGTextureDesc>(res.desc) 
            ? std::get<RGTextureDesc>(res.desc).name
            : std::get<RGBufferDesc>(res.desc).name;
        out << "  res" << i << " [shape=ellipse, label=\"" << name << "\"];\n";
    }
    
    // Edges
    for (u32 i = 0; i < m_Passes.size(); ++i) {
        auto& pass = m_Passes[i];
        for (auto write : pass.writes) {
            out << "  pass" << i << " -> res" << write.index << ";\n";
        }
        for (auto read : pass.reads) {
            out << "  res" << read.index << " -> pass" << i << ";\n";
        }
    }
    
    out << "}\n";
}
```

---

## Next Steps

Continue to [09-threading.md](09-threading.md) to learn about multi-threaded command recording.
