# Swapchain Management

## Overview

The swapchain manages the presentation of rendered frames to the display. It handles image acquisition, synchronization with the display's refresh rate, and supports features like HDR, variable refresh rate (VRR), and resize handling.

---

## Architecture

```

                        Swapchain Lifecycle                              
                                                                          
                           
     Acquire      Render       Present                  
     Image             To Image          Image                    
                           
                                                                        
                                                                        
                                          
    Wait for                              Queue for                 
    Semaphore                             Display                   
                                          
                                                                          
  Frame 0  Frame 1  Frame 2  Frame 0 (Triple Buffering)        

```

---

## Swapchain Interface

### Configuration

```cpp
enum class EPresentMode : u8 {
    Immediate,          // No VSync, may tear
    VSync,              // Wait for VBlank (FIFO)
    VSyncRelaxed,       // VSync but can tear if late (FIFO_RELAXED)
    Mailbox,            // Triple buffer, low latency
    AdaptiveSync,       // Variable refresh rate (FreeSync/G-Sync)
};

enum class EColorSpace : u8 {
    sRGB,               // Standard SDR
    sRGB_Linear,        // Linear sRGB
    HDR10,              // BT.2020 with PQ transfer
    scRGB,              // Linear, extended range
    DolbyVision,        // Dolby Vision HDR
};

struct SwapchainCreateInfo {
    void*           windowHandle = nullptr;     // Platform window handle
    u32             width = 0;
    u32             height = 0;
    u32             bufferCount = 3;            // Double or triple buffering
    EFormat         format = EFormat::BGRA8_UNORM_SRGB;
    EColorSpace     colorSpace = EColorSpace::sRGB;
    EPresentMode    presentMode = EPresentMode::Mailbox;
    bool            allowTearing = false;       // For VRR
    const char*     debugName = nullptr;
};

struct SwapchainTag {};
using SwapchainHandle = Handle<SwapchainTag>;
```

### Swapchain Class

```cpp
class ISwapchain {
public:
    virtual ~ISwapchain() = default;
    
    // Acquire next image to render to
    // Returns UINT32_MAX if resize needed
    [[nodiscard]] virtual u32 AcquireNextImage(SemaphoreHandle signalSemaphore,
                                                u64 timeout = UINT64_MAX) = 0;
    
    // Present the rendered image
    [[nodiscard]] virtual bool Present(SemaphoreHandle waitSemaphore) = 0;
    
    // Resize the swapchain (call after window resize)
    virtual void Resize(u32 width, u32 height) = 0;
    
    // Get current backbuffer
    [[nodiscard]] virtual TextureHandle GetCurrentImage() const = 0;
    [[nodiscard]] virtual u32 GetCurrentImageIndex() const = 0;
    
    // Get all backbuffer images
    [[nodiscard]] virtual std::span<const TextureHandle> GetImages() const = 0;
    
    // Properties
    [[nodiscard]] virtual u32 GetWidth() const = 0;
    [[nodiscard]] virtual u32 GetHeight() const = 0;
    [[nodiscard]] virtual EFormat GetFormat() const = 0;
    [[nodiscard]] virtual u32 GetImageCount() const = 0;
    
    // HDR support
    [[nodiscard]] virtual bool SupportsHDR() const = 0;
    [[nodiscard]] virtual EColorSpace GetColorSpace() const = 0;
    virtual void SetHDRMetadata(const HDRMetadata& metadata) = 0;
};
```

---

## HDR Support

### HDR Metadata

```cpp
struct HDRMetadata {
    // Display primaries (normalized xy chromaticity)
    float2  redPrimary = { 0.680f, 0.320f };
    float2  greenPrimary = { 0.265f, 0.690f };
    float2  bluePrimary = { 0.150f, 0.060f };
    float2  whitePoint = { 0.3127f, 0.3290f };  // D65
    
    // Luminance range (nits)
    float   maxLuminance = 1000.0f;
    float   minLuminance = 0.001f;
    float   maxContentLightLevel = 1000.0f;
    float   maxFrameAverageLightLevel = 400.0f;
};

// Check HDR capability
bool IsHDRSupported(IDevice* device, void* windowHandle) {
    auto caps = device->QuerySwapchainCapabilities(windowHandle);
    for (auto colorSpace : caps.supportedColorSpaces) {
        if (colorSpace == EColorSpace::HDR10 || colorSpace == EColorSpace::scRGB) {
            return true;
        }
    }
    return false;
}
```

---

## Frame Pacing

### Frame Loop with Swapchain

```cpp
class FramePacer {
public:
    void Initialize(IDevice* device, ISwapchain* swapchain, u32 frameCount) {
        m_Device = device;
        m_Swapchain = swapchain;
        m_FrameCount = frameCount;
        m_FrameIndex = 0;
        
        // Create per-frame synchronization objects
        for (u32 i = 0; i < frameCount; ++i) {
            m_FrameData[i] = {
                .fence = device->CreateFence(0),
                .imageAvailable = device->CreateSemaphore(),
                .renderComplete = device->CreateSemaphore(),
                .fenceValue = 0,
            };
        }
    }
    
    void BeginFrame() {
        auto& frame = m_FrameData[m_FrameIndex];
        
        // Wait for this frame's previous work to complete
        m_Device->WaitForFence(frame.fence, frame.fenceValue);
        
        // Acquire next swapchain image
        u32 imageIndex = m_Swapchain->AcquireNextImage(frame.imageAvailable);
        
        if (imageIndex == UINT32_MAX) {
            // Swapchain needs resize
            HandleResize();
            imageIndex = m_Swapchain->AcquireNextImage(frame.imageAvailable);
        }
        
        frame.imageIndex = imageIndex;
    }
    
    void EndFrame(IQueue* queue, ICommandList* cmdList) {
        auto& frame = m_FrameData[m_FrameIndex];
        
        // Submit rendering work
        frame.fenceValue++;
        queue->Submit({
            .commandLists = { cmdList },
            .waitSemaphores = { { frame.imageAvailable, 0, EPipelineStage::ColorAttachmentOutput } },
            .signalSemaphores = { { frame.renderComplete, 0 } },
            .signalFence = frame.fence,
            .signalFenceValue = frame.fenceValue,
        });
        
        // Present
        if (!m_Swapchain->Present(frame.renderComplete)) {
            HandleResize();
        }
        
        m_FrameIndex = (m_FrameIndex + 1) % m_FrameCount;
    }
    
    [[nodiscard]] TextureHandle GetCurrentBackbuffer() const {
        return m_Swapchain->GetCurrentImage();
    }

private:
    void HandleResize() {
        m_Device->WaitIdle();
        
        // Query new window size
        auto [width, height] = GetWindowSize(m_WindowHandle);
        
        if (width > 0 && height > 0) {
            m_Swapchain->Resize(width, height);
        }
    }
    
    struct FrameData {
        FenceHandle         fence;
        SemaphoreHandle     imageAvailable;
        SemaphoreHandle     renderComplete;
        u64                 fenceValue = 0;
        u32                 imageIndex = 0;
    };
    
    IDevice*            m_Device = nullptr;
    ISwapchain*         m_Swapchain = nullptr;
    void*               m_WindowHandle = nullptr;
    u32                 m_FrameCount = 0;
    u32                 m_FrameIndex = 0;
    std::array<FrameData, 3> m_FrameData;
};
```

---

## Backend Implementation

### DirectX 12

```cpp
namespace dx12 {

class SwapchainDX12 : public ISwapchain {
public:
    void Create(ID3D12Device* device, ID3D12CommandQueue* queue, 
                const SwapchainCreateInfo& info) {
        // Create DXGI swapchain
        ComPtr<IDXGIFactory4> factory;
        CreateDXGIFactory2(DXGI_CREATE_FACTORY_DEBUG, IID_PPV_ARGS(&factory));
        
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = info.width;
        desc.Height = info.height;
        desc.Format = ConvertFormat(info.format);
        desc.Stereo = FALSE;
        desc.SampleDesc = { 1, 0 };
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = info.bufferCount;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        desc.Flags = info.allowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        
        ComPtr<IDXGISwapChain1> swapchain1;
        factory->CreateSwapChainForHwnd(
            queue,
            static_cast<HWND>(info.windowHandle),
            &desc,
            nullptr, nullptr,
            &swapchain1);
        
        swapchain1.As(&m_Swapchain);
        
        // Get backbuffer textures
        CreateBackbufferViews(device);
        
        // Setup HDR if requested
        if (info.colorSpace != EColorSpace::sRGB) {
            SetColorSpace(info.colorSpace);
        }
    }
    
    u32 AcquireNextImage(SemaphoreHandle, u64) override {
        // DX12 doesn't need explicit acquire, just get current index
        return m_Swapchain->GetCurrentBackBufferIndex();
    }
    
    bool Present(SemaphoreHandle) override {
        UINT syncInterval = (m_PresentMode == EPresentMode::Immediate) ? 0 : 1;
        UINT flags = m_AllowTearing ? DXGI_PRESENT_ALLOW_TEARING : 0;
        
        HRESULT hr = m_Swapchain->Present(syncInterval, flags);
        return SUCCEEDED(hr);
    }
    
    void Resize(u32 width, u32 height) override {
        // Release old resources
        for (auto& image : m_BackbufferImages) {
            image.Reset();
        }
        
        HRESULT hr = m_Swapchain->ResizeBuffers(
            m_BufferCount,
            width, height,
            DXGI_FORMAT_UNKNOWN,  // Keep format
            m_AllowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
        
        if (SUCCEEDED(hr)) {
            CreateBackbufferViews(m_Device);
        }
    }
    
    void SetHDRMetadata(const HDRMetadata& metadata) override {
        DXGI_HDR_METADATA_HDR10 hdr10{};
        // Convert chromaticity to UINT16 (normalized to 50000)
        hdr10.RedPrimary[0] = static_cast<UINT16>(metadata.redPrimary.x * 50000);
        hdr10.RedPrimary[1] = static_cast<UINT16>(metadata.redPrimary.y * 50000);
        // ... similar for other primaries
        hdr10.MaxMasteringLuminance = static_cast<UINT>(metadata.maxLuminance * 10000);
        hdr10.MinMasteringLuminance = static_cast<UINT>(metadata.minLuminance * 10000);
        hdr10.MaxContentLightLevel = static_cast<UINT16>(metadata.maxContentLightLevel);
        hdr10.MaxFrameAverageLightLevel = static_cast<UINT16>(metadata.maxFrameAverageLightLevel);
        
        m_Swapchain->SetHDRMetaData(DXGI_HDR_METADATA_TYPE_HDR10, sizeof(hdr10), &hdr10);
    }

private:
    void SetColorSpace(EColorSpace colorSpace) {
        DXGI_COLOR_SPACE_TYPE dxgiColorSpace;
        switch (colorSpace) {
            case EColorSpace::sRGB:
                dxgiColorSpace = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
                break;
            case EColorSpace::HDR10:
                dxgiColorSpace = DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                break;
            case EColorSpace::scRGB:
                dxgiColorSpace = DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;
                break;
            default:
                dxgiColorSpace = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
        }
        
        ComPtr<IDXGISwapChain3> swapchain3;
        if (SUCCEEDED(m_Swapchain.As(&swapchain3))) {
            swapchain3->SetColorSpace1(dxgiColorSpace);
        }
    }
    
    ComPtr<IDXGISwapChain4>             m_Swapchain;
    ID3D12Device*                       m_Device = nullptr;
    std::vector<ComPtr<ID3D12Resource>> m_BackbufferImages;
    EPresentMode                        m_PresentMode = EPresentMode::Mailbox;
    bool                                m_AllowTearing = false;
    u32                                 m_BufferCount = 3;
};

} // namespace dx12
```

### Vulkan

```cpp
namespace vk {

class SwapchainVk : public ISwapchain {
public:
    void Create(VkDevice device, VkPhysicalDevice physDevice, VkSurfaceKHR surface,
                const SwapchainCreateInfo& info) {
        m_Device = device;
        m_Surface = surface;
        
        // Query surface capabilities
        VkSurfaceCapabilitiesKHR caps;
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physDevice, surface, &caps);
        
        // Choose format
        VkSurfaceFormatKHR surfaceFormat = ChooseSurfaceFormat(physDevice, info);
        m_Format = surfaceFormat.format;
        
        // Choose present mode
        VkPresentModeKHR presentMode = ChoosePresentMode(physDevice, info.presentMode);
        
        // Create swapchain
        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = surface;
        createInfo.minImageCount = info.bufferCount;
        createInfo.imageFormat = surfaceFormat.format;
        createInfo.imageColorSpace = surfaceFormat.colorSpace;
        createInfo.imageExtent = { info.width, info.height };
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.preTransform = caps.currentTransform;
        createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createInfo.presentMode = presentMode;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = m_Swapchain;  // For resize
        
        vkCreateSwapchainKHR(device, &createInfo, nullptr, &m_Swapchain);
        
        // Get images
        u32 imageCount;
        vkGetSwapchainImagesKHR(device, m_Swapchain, &imageCount, nullptr);
        m_Images.resize(imageCount);
        vkGetSwapchainImagesKHR(device, m_Swapchain, &imageCount, m_Images.data());
        
        // Create image views
        CreateImageViews();
    }
    
    u32 AcquireNextImage(SemaphoreHandle signalSemaphore, u64 timeout) override {
        VkSemaphore semaphore = GetVkSemaphore(signalSemaphore);
        
        VkResult result = vkAcquireNextImageKHR(
            m_Device, m_Swapchain, timeout, semaphore, VK_NULL_HANDLE, &m_CurrentImageIndex);
        
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
            return UINT32_MAX;  // Need resize
        }
        
        return m_CurrentImageIndex;
    }
    
    bool Present(SemaphoreHandle waitSemaphore) override {
        VkSemaphore semaphore = GetVkSemaphore(waitSemaphore);
        
        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &semaphore;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &m_Swapchain;
        presentInfo.pImageIndices = &m_CurrentImageIndex;
        
        VkResult result = vkQueuePresentKHR(m_PresentQueue, &presentInfo);
        
        return result != VK_ERROR_OUT_OF_DATE_KHR;
    }
    
    void Resize(u32 width, u32 height) override {
        vkDeviceWaitIdle(m_Device);
        
        // Destroy old image views
        for (auto view : m_ImageViews) {
            vkDestroyImageView(m_Device, view, nullptr);
        }
        
        // Store old swapchain for recreation
        VkSwapchainKHR oldSwapchain = m_Swapchain;
        
        // Recreate with new size
        SwapchainCreateInfo info = m_CreateInfo;
        info.width = width;
        info.height = height;
        Create(m_Device, m_PhysicalDevice, m_Surface, info);
        
        // Destroy old swapchain
        vkDestroySwapchainKHR(m_Device, oldSwapchain, nullptr);
    }
    
    void SetHDRMetadata(const HDRMetadata& metadata) override {
        VkHdrMetadataEXT hdrMetadata{};
        hdrMetadata.sType = VK_STRUCTURE_TYPE_HDR_METADATA_EXT;
        hdrMetadata.displayPrimaryRed = { metadata.redPrimary.x, metadata.redPrimary.y };
        hdrMetadata.displayPrimaryGreen = { metadata.greenPrimary.x, metadata.greenPrimary.y };
        hdrMetadata.displayPrimaryBlue = { metadata.bluePrimary.x, metadata.bluePrimary.y };
        hdrMetadata.whitePoint = { metadata.whitePoint.x, metadata.whitePoint.y };
        hdrMetadata.maxLuminance = metadata.maxLuminance;
        hdrMetadata.minLuminance = metadata.minLuminance;
        hdrMetadata.maxContentLightLevel = metadata.maxContentLightLevel;
        hdrMetadata.maxFrameAverageLightLevel = metadata.maxFrameAverageLightLevel;
        
        auto vkSetHdrMetadataEXT = (PFN_vkSetHdrMetadataEXT)
            vkGetDeviceProcAddr(m_Device, "vkSetHdrMetadataEXT");
        if (vkSetHdrMetadataEXT) {
            vkSetHdrMetadataEXT(m_Device, 1, &m_Swapchain, &hdrMetadata);
        }
    }

private:
    VkDevice                    m_Device = VK_NULL_HANDLE;
    VkPhysicalDevice            m_PhysicalDevice = VK_NULL_HANDLE;
    VkSurfaceKHR                m_Surface = VK_NULL_HANDLE;
    VkSwapchainKHR              m_Swapchain = VK_NULL_HANDLE;
    VkQueue                     m_PresentQueue = VK_NULL_HANDLE;
    VkFormat                    m_Format;
    std::vector<VkImage>        m_Images;
    std::vector<VkImageView>    m_ImageViews;
    u32                         m_CurrentImageIndex = 0;
    SwapchainCreateInfo         m_CreateInfo;
};

} // namespace vk
```

---

## Best Practices

### Do's

1. **Use triple buffering** - Best balance of latency and smoothness
2. **Handle resize gracefully** - Wait for GPU idle before resizing
3. **Use Mailbox present mode** - Low latency without tearing
4. **Query HDR support** - Enable when display supports it
5. **Use SRGB formats** - Correct gamma for SDR displays

### Don'ts

1. **Don't present on wrong queue** - Use the present-capable queue
2. **Don't skip acquire semaphore** - Required for synchronization
3. **Don't render to stale images** - Always use current index
4. **Don't resize every frame** - Batch size changes
5. **Don't ignore present failures** - May indicate resize needed

---

## Next Steps

Continue to [11-shader-system.md](11-shader-system.md) to learn about shader compilation.
