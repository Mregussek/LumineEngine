# Multi-Threaded Command Recording

## Overview

Modern graphics APIs allow recording commands on multiple threads simultaneously. This enables the CPU to scale draw call generation across cores, reducing frame time bottlenecks.

---

## Threading Model

```

                        Frame Threading Model                            
                                                                          
  Main Thread                                                             
   
   BeginFrame()  Dispatch Work  WaitForWorkers()  Submit()  EndFrame
   
                                                                         
                                                                         
            
    Worker 0       Worker 1       Worker 2       Worker N       
                    
   CmdList 0    CmdList 1    CmdList 2    CmdList N     
                    
    Record         Record         Record         Record         
    Shadow         Geometry       Geometry       Post-          
    Pass           Batch 1        Batch 2        Process        
            
                                                                          
  Submit Order: [CmdList 0]  [CmdList 1, CmdList 2]  [CmdList N]       

```

---

## Command Allocator Pool

### Per-Thread Allocation

```cpp
class CommandAllocatorPool {
public:
    void Initialize(IDevice* device, EQueueType queueType, u32 frameCount) {
        m_Device = device;
        m_QueueType = queueType;
        m_FrameCount = frameCount;
        m_FrameIndex = 0;
        
        // Pre-allocate for each frame
        m_FrameAllocators.resize(frameCount);
    }
    
    // Called per-thread to get an allocator for recording
    [[nodiscard]] ICommandAllocator* GetAllocator() {
        thread_local u32 t_ThreadId = s_NextThreadId.fetch_add(1);
        
        auto& frameData = m_FrameAllocators[m_FrameIndex];
        
        std::lock_guard lock(frameData.mutex);
        
        // Check if we have a free allocator for this thread
        if (t_ThreadId < frameData.allocators.size()) {
            auto& allocator = frameData.allocators[t_ThreadId];
            if (!allocator.inUse) {
                allocator.inUse = true;
                return allocator.allocator.get();
            }
        }
        
        // Create new allocator
        auto newAllocator = m_Device->CreateCommandAllocator(m_QueueType);
        
        if (t_ThreadId >= frameData.allocators.size()) {
            frameData.allocators.resize(t_ThreadId + 1);
        }
        
        frameData.allocators[t_ThreadId] = {
            .allocator = std::move(newAllocator),
            .inUse = true,
        };
        
        return frameData.allocators[t_ThreadId].allocator.get();
    }
    
    // Called at frame boundary to reset allocators
    void AdvanceFrame() {
        m_FrameIndex = (m_FrameIndex + 1) % m_FrameCount;
        
        auto& frameData = m_FrameAllocators[m_FrameIndex];
        std::lock_guard lock(frameData.mutex);
        
        for (auto& allocator : frameData.allocators) {
            if (allocator.allocator) {
                allocator.allocator->Reset();
                allocator.inUse = false;
            }
        }
    }

private:
    struct AllocatorEntry {
        std::unique_ptr<ICommandAllocator>  allocator;
        bool                                inUse = false;
    };
    
    struct FrameData {
        std::mutex                      mutex;
        std::vector<AllocatorEntry>     allocators;
    };
    
    IDevice*                    m_Device = nullptr;
    EQueueType                  m_QueueType;
    u32                         m_FrameCount = 0;
    u32                         m_FrameIndex = 0;
    std::vector<FrameData>      m_FrameAllocators;
    
    static inline std::atomic<u32> s_NextThreadId{0};
};
```

---

## Thread-Safe Command List Recording

### Recording Context

```cpp
class ParallelCommandRecorder {
public:
    void Initialize(IDevice* device, u32 maxWorkers) {
        m_Device = device;
        m_AllocatorPool.Initialize(device, EQueueType::Graphics, 3);
        m_WorkerCount = maxWorkers;
    }
    
    struct RecordTask {
        std::function<void(ICommandList*)>  recordFunc;
        u32                                 sortKey;    // For ordering
        ERenderPassDependency               dependency;
    };
    
    void BeginFrame() {
        m_Tasks.clear();
        m_RecordedLists.clear();
    }
    
    // Thread-safe: add a task to be recorded
    void AddTask(RecordTask task) {
        std::lock_guard lock(m_TaskMutex);
        m_Tasks.push_back(std::move(task));
    }
    
    // Execute recording on worker threads
    void RecordParallel(ThreadPool& threadPool) {
        // Sort tasks by sort key for proper ordering
        std::sort(m_Tasks.begin(), m_Tasks.end(), 
            [](const auto& a, const auto& b) { return a.sortKey < b.sortKey; });
        
        // Prepare output storage
        m_RecordedLists.resize(m_Tasks.size());
        
        // Dispatch tasks to thread pool
        std::atomic<size_t> taskIndex{0};
        std::vector<std::future<void>> futures;
        
        for (u32 worker = 0; worker < m_WorkerCount; ++worker) {
            futures.push_back(threadPool.Submit([this, &taskIndex] {
                while (true) {
                    size_t idx = taskIndex.fetch_add(1);
                    if (idx >= m_Tasks.size()) break;
                    
                    // Get thread-local allocator
                    auto* allocator = m_AllocatorPool.GetAllocator();
                    auto cmdList = allocator->AllocateCommandList();
                    
                    cmdList->Begin();
                    m_Tasks[idx].recordFunc(cmdList.get());
                    cmdList->End();
                    
                    m_RecordedLists[idx] = std::move(cmdList);
                }
            }));
        }
        
        // Wait for all workers to complete
        for (auto& future : futures) {
            future.get();
        }
    }
    
    // Get recorded command lists in order
    [[nodiscard]] std::vector<ICommandList*> GetCommandLists() const {
        std::vector<ICommandList*> result;
        result.reserve(m_RecordedLists.size());
        for (const auto& cmd : m_RecordedLists) {
            result.push_back(cmd.get());
        }
        return result;
    }
    
    void EndFrame() {
        m_AllocatorPool.AdvanceFrame();
    }

private:
    IDevice*                                    m_Device = nullptr;
    CommandAllocatorPool                        m_AllocatorPool;
    u32                                         m_WorkerCount = 0;
    
    std::mutex                                  m_TaskMutex;
    std::vector<RecordTask>                     m_Tasks;
    std::vector<std::unique_ptr<ICommandList>>  m_RecordedLists;
};
```

---

## Parallel Draw Call Generation

### Scene Culling and Draw Call Generation

```cpp
struct DrawCall {
    MeshHandle          mesh;
    MaterialHandle      material;
    float4x4            transform;
    u32                 instanceId;
};

struct CullResult {
    std::vector<DrawCall>   visibleDraws;
    AABB                    boundingBox;
};

class ParallelCuller {
public:
    void CullScene(const Scene& scene, const Camera& camera, 
                   std::vector<CullResult>& results, ThreadPool& threadPool) {
        const u32 chunkSize = 256;
        const u32 objectCount = static_cast<u32>(scene.objects.size());
        const u32 chunkCount = (objectCount + chunkSize - 1) / chunkSize;
        
        results.resize(chunkCount);
        
        std::vector<std::future<void>> futures;
        
        for (u32 chunk = 0; chunk < chunkCount; ++chunk) {
            futures.push_back(threadPool.Submit([&, chunk] {
                const u32 start = chunk * chunkSize;
                const u32 end = std::min(start + chunkSize, objectCount);
                
                auto& result = results[chunk];
                result.visibleDraws.reserve(chunkSize);
                
                Frustum frustum = camera.GetFrustum();
                
                for (u32 i = start; i < end; ++i) {
                    const auto& obj = scene.objects[i];
                    
                    if (frustum.Intersects(obj.worldBounds)) {
                        result.visibleDraws.push_back({
                            .mesh = obj.mesh,
                            .material = obj.material,
                            .transform = obj.worldMatrix,
                            .instanceId = i,
                        });
                        result.boundingBox.Expand(obj.worldBounds);
                    }
                }
            }));
        }
        
        for (auto& future : futures) {
            future.get();
        }
    }
};
```

---

## Thread Pool Implementation

### Simple Work-Stealing Thread Pool

```cpp
class ThreadPool {
public:
    explicit ThreadPool(u32 threadCount = 0) {
        if (threadCount == 0) {
            threadCount = std::thread::hardware_concurrency() - 1;
            threadCount = std::max(1u, threadCount);
        }
        
        m_Running = true;
        
        for (u32 i = 0; i < threadCount; ++i) {
            m_Workers.emplace_back([this] { WorkerLoop(); });
        }
    }
    
    ~ThreadPool() {
        Shutdown();
    }
    
    template<typename F>
    [[nodiscard]] std::future<void> Submit(F&& func) {
        auto task = std::make_shared<std::packaged_task<void()>>(std::forward<F>(func));
        auto future = task->get_future();
        
        {
            std::lock_guard lock(m_Mutex);
            m_Tasks.emplace([task]() { (*task)(); });
        }
        m_Condition.notify_one();
        
        return future;
    }
    
    void Shutdown() {
        {
            std::lock_guard lock(m_Mutex);
            m_Running = false;
        }
        m_Condition.notify_all();
        
        for (auto& worker : m_Workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
        m_Workers.clear();
    }
    
    [[nodiscard]] u32 GetWorkerCount() const { return static_cast<u32>(m_Workers.size()); }

private:
    void WorkerLoop() {
        while (true) {
            std::function<void()> task;
            
            {
                std::unique_lock lock(m_Mutex);
                m_Condition.wait(lock, [this] { 
                    return !m_Running || !m_Tasks.empty(); 
                });
                
                if (!m_Running && m_Tasks.empty()) {
                    return;
                }
                
                task = std::move(m_Tasks.front());
                m_Tasks.pop();
            }
            
            task();
        }
    }
    
    std::vector<std::thread>            m_Workers;
    std::queue<std::function<void()>>   m_Tasks;
    std::mutex                          m_Mutex;
    std::condition_variable             m_Condition;
    bool                                m_Running = false;
};
```

---

## Multi-Threaded Resource Updates

### Staging Buffer Ring

```cpp
class StagingBufferRing {
public:
    void Initialize(IDevice* device, u64 size, u32 frameCount) {
        m_Device = device;
        m_FrameSize = size;
        m_FrameCount = frameCount;
        
        m_Buffer = device->CreateBuffer({
            .size = size * frameCount,
            .usage = EBufferUsage::TransferSrc,
            .memoryType = EMemoryType::Upload,
            .debugName = "Staging Ring Buffer",
        }).value();
        
        m_MappedPtr = device->MapBuffer(m_Buffer);
    }
    
    struct Allocation {
        BufferHandle    buffer;
        u64             offset;
        void*           cpuPtr;
    };
    
    // Thread-safe allocation
    [[nodiscard]] std::optional<Allocation> Allocate(u64 size, u64 alignment = 256) {
        std::lock_guard lock(m_Mutex);
        
        // Align offset
        m_CurrentOffset = (m_CurrentOffset + alignment - 1) & ~(alignment - 1);
        
        u64 frameStart = m_FrameIndex * m_FrameSize;
        u64 frameEnd = frameStart + m_FrameSize;
        
        if (m_CurrentOffset + size > frameEnd) {
            return std::nullopt;  // Out of space for this frame
        }
        
        Allocation result{
            .buffer = m_Buffer,
            .offset = m_CurrentOffset,
            .cpuPtr = static_cast<u8*>(m_MappedPtr) + m_CurrentOffset,
        };
        
        m_CurrentOffset += size;
        return result;
    }
    
    void AdvanceFrame() {
        std::lock_guard lock(m_Mutex);
        m_FrameIndex = (m_FrameIndex + 1) % m_FrameCount;
        m_CurrentOffset = m_FrameIndex * m_FrameSize;
    }

private:
    IDevice*        m_Device = nullptr;
    BufferHandle    m_Buffer;
    void*           m_MappedPtr = nullptr;
    u64             m_FrameSize = 0;
    u32             m_FrameCount = 0;
    u32             m_FrameIndex = 0;
    u64             m_CurrentOffset = 0;
    std::mutex      m_Mutex;
};
```

---

## Backend Considerations

### DirectX 12

```cpp
namespace dx12 {

// DX12 command lists and allocators must be externally synchronized
class CommandListDX12 {
    // Each command list is bound to a specific allocator
    // Allocators must be reset only after GPU completes
    ComPtr<ID3D12GraphicsCommandList>   m_CmdList;
    ComPtr<ID3D12CommandAllocator>      m_Allocator;
    
    // For multi-threaded recording, use bundles for repeated commands
    // ExecuteBundle() is the only thread-safe command
};

// Command queue submission must be serialized
class QueueDX12 {
    std::mutex                  m_SubmitMutex;
    ComPtr<ID3D12CommandQueue>  m_Queue;
    
    void Submit(std::span<ID3D12CommandList*> cmdLists) {
        std::lock_guard lock(m_SubmitMutex);
        m_Queue->ExecuteCommandLists(
            static_cast<UINT>(cmdLists.size()),
            cmdLists.data());
    }
};

} // namespace dx12
```

### Vulkan

```cpp
namespace vk {

// Vulkan requires explicit synchronization for command pools
class CommandPoolVk {
    // One pool per thread per queue family
    VkCommandPool   m_Pool = VK_NULL_HANDLE;
    std::thread::id m_OwnerThread;
    
    void Reset() {
        assert(std::this_thread::get_id() == m_OwnerThread);
        vkResetCommandPool(m_Device, m_Pool, 0);
    }
    
    VkCommandBuffer Allocate() {
        assert(std::this_thread::get_id() == m_OwnerThread);
        // ... allocate from pool
    }
};

// Queue submission in Vulkan is NOT thread-safe by default
class QueueVk {
    VkQueue     m_Queue = VK_NULL_HANDLE;
    std::mutex  m_Mutex;
    
    void Submit(const VkSubmitInfo& submit, VkFence fence) {
        std::lock_guard lock(m_Mutex);
        vkQueueSubmit(m_Queue, 1, &submit, fence);
    }
};

} // namespace vk
```

---

## Best Practices

### Do's

1. **Use one command allocator per thread** - Avoids contention
2. **Batch small command lists** - Reduce submission overhead
3. **Sort draw calls before recording** - Enables consistent ordering
4. **Use atomic counters for work distribution** - Lock-free scaling
5. **Pre-allocate thread-local storage** - Reduce allocation in hot path

### Don'ts

1. **Don't share command lists across threads** - Not thread-safe
2. **Don't forget to reset allocators** - Memory grows unbounded
3. **Don't over-parallelize** - Overhead can exceed benefit
4. **Don't ignore queue submission serialization** - Causes corruption
5. **Don't record trivial work in parallel** - Use single thread for small batches

---

## Performance Considerations

```cpp
// Rule of thumb: parallelize when:
// - More than ~1000 draw calls
// - CPU is the bottleneck (not GPU-bound)
// - Complex per-draw setup (materials, bindings)

constexpr u32 MinDrawsForParallelRecord = 1000;
constexpr u32 OptimalBatchSize = 256;  // Draws per command list

bool ShouldParallelRecord(u32 drawCount, u32 workerCount) {
    if (drawCount < MinDrawsForParallelRecord) return false;
    if (workerCount < 2) return false;
    return true;
}
```

---

## Next Steps

Continue to [10-swapchain.md](10-swapchain.md) to learn about swapchain management.
