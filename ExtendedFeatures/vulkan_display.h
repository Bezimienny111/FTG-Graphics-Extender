#pragma once
// Included only by renderer.cpp. No import-library dependency on the Vulkan runtime.
#define VK_USE_PLATFORM_WIN32_KHR
#define VK_NO_PROTOTYPES
#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#define VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL 0
#include <vulkan/vulkan.hpp>
#include <stdexcept>
#include <execution>
#include "ftgCompute.h"
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace Video {
class VulkanDisplay {
    using Usage = vk::ImageUsageFlagBits;
    using Layout = vk::ImageLayout;
    using Stage = vk::PipelineStageFlagBits;
    using Access = vk::AccessFlagBits;
    static constexpr auto rgb565 = vk::Format::eR5G6B5UnormPack16;

    std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)> runtime{nullptr, FreeLibrary};
    vk::UniqueInstance instance;
    vk::UniqueSurfaceKHR surface;
    vk::PhysicalDevice gpu;
    vk::UniqueDevice device;
    vk::Queue queue;
    vk::Extent2D size;
    vk::UniqueDeviceMemory uploadMemory, imageMemory;
    vk::UniqueBuffer upload;
    vk::UniqueImage source;
    bool computeAllowed = false, filtering = false;
    DWORD lastMap = 0, lastZones = 0, lastOriginal = 0;
    UINT originalBytes = 0;
    vk::UniqueDeviceMemory inputMemory;
    vk::UniqueBuffer localInput;
    vk::CommandBuffer transfer;
    vk::BufferCopy ranges[5]{};
    UINT rangeCount = 0;
    bool pending = false;
    // At most four filter blocks and four wrapped rectangles of the locked frame.
    struct Upload {
        BYTE* dst;
        const BYTE* src;
        UINT bytes, rows, dstPitch, srcPitch;
    };
    Upload uploads[8]{};
    UINT uploadCount = 0;
    bool windLoaded = false;
    vk::UniqueDeviceMemory filteredMemory;
    vk::UniqueBuffer filtered;
    vk::UniqueDescriptorSetLayout bindings;
    vk::UniqueDescriptorPool descriptors;
    vk::DescriptorSet descriptor;
    vk::UniquePipelineLayout pipelineLayout;
    vk::UniquePipeline pipeline;
    BYTE* mapped{};
    vk::UniqueSemaphore acquired;
    vk::UniqueFence finished;
    vk::UniqueCommandPool pool;
    vk::UniqueSwapchainKHR swap;
    std::vector<vk::UniqueSemaphore> ready;
    std::vector<vk::CommandBuffer> commands;
    bool refresh = false;
    bool failed = false;
    Log log{};

    void Connect(HWND window) {
        runtime.reset(LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
        const auto proc = runtime ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(
            GetProcAddress(runtime.get(), "vkGetInstanceProcAddr")) : nullptr;
        if (!proc) throw std::runtime_error("32-bit Vulkan loader unavailable");
        VULKAN_HPP_DEFAULT_DISPATCHER.init(proc);
        vk::ApplicationInfo app("FTG Graphics Extender", 1, nullptr, 0, VK_API_VERSION_1_0);
        const char* extensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        instance = vk::createInstanceUnique(vk::InstanceCreateInfo({}, &app, 0, nullptr, 2, extensions));
        VULKAN_HPP_DEFAULT_DISPATCHER.init(*instance);
        surface = instance->createWin32SurfaceKHRUnique({{}, GetModuleHandleW(nullptr), window});
        for (auto candidate : instance->enumeratePhysicalDevices()) {
            if (!(candidate.getFormatProperties(rgb565).optimalTilingFeatures & vk::FormatFeatureFlagBits::eBlitSrc))
                continue;
            const auto families = candidate.getQueueFamilyProperties();
            for (UINT i = 0; i < families.size(); ++i) {
                if (!(families[i].queueFlags & vk::QueueFlagBits::eGraphics) ||
                    !candidate.getSurfaceSupportKHR(i, *surface)) continue;
                gpu = candidate;
                computeAllowed = !(size.width & 1) && bool(families[i].queueFlags & vk::QueueFlagBits::eCompute);
                const float priority = 1;
                vk::DeviceQueueCreateInfo queueInfo({}, i, 1, &priority);
                const char* extension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
                device = gpu.createDeviceUnique(vk::DeviceCreateInfo({}, 1, &queueInfo, 0, nullptr, 1, &extension));
                VULKAN_HPP_DEFAULT_DISPATCHER.init(*device);
                queue = device->getQueue(i, 0);
                pool = device->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, i});
                log("Vulkan GPU: %s", gpu.getProperties().deviceName.data());
                return;
            }
        }
        throw std::runtime_error("no graphics queue with Win32 presentation and RGB565 blits");
    }

    vk::UniqueDeviceMemory Allocate(vk::MemoryRequirements needs, vk::MemoryPropertyFlags flags) {
        const auto memory = gpu.getMemoryProperties();
        for (UINT i = 0; i < memory.memoryTypeCount; ++i) {
            if ((needs.memoryTypeBits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags)
                return device->allocateMemoryUnique({needs.size, i});
        }
        throw std::runtime_error("no compatible Vulkan memory type");
    }

    // The filter repeatedly reads the same map, masks and wind tile. On a
    // discrete card keep these reads on the GPU side of the PCIe link.
    void CreateLocalInput(vk::DeviceSize capacity) {
        if (gpu.getProperties().deviceType != vk::PhysicalDeviceType::eDiscreteGpu) return;
        try {
            auto input = device->createBufferUnique({{}, capacity, vk::BufferUsageFlagBits::eTransferDst |
                                                                  vk::BufferUsageFlagBits::eStorageBuffer});
            auto memory = Allocate(device->getBufferMemoryRequirements(*input), vk::MemoryPropertyFlagBits::eDeviceLocal);
            transfer = device->allocateCommandBuffers({*pool, vk::CommandBufferLevel::ePrimary, 1}).front();
            device->bindBufferMemory(*input, *memory, 0);
            localInput = std::move(input);
            inputMemory = std::move(memory);
        } catch (const std::exception& error) {
            log("Vulkan: direct host input fallback (%s)", error.what());
        }
    }

    void CreateFilter(vk::DeviceSize bytes, vk::DeviceSize capacity) {
        using Type = vk::DescriptorType;
        constexpr auto storage = Type::eStorageBuffer;
        constexpr auto compute = vk::ShaderStageFlagBits::eCompute;
        filtered = device->createBufferUnique({{}, bytes, vk::BufferUsageFlagBits::eStorageBuffer |
                                                           vk::BufferUsageFlagBits::eTransferSrc});
        filteredMemory = Allocate(device->getBufferMemoryRequirements(*filtered), vk::MemoryPropertyFlagBits::eDeviceLocal);
        device->bindBufferMemory(*filtered, *filteredMemory, 0);
        const vk::DescriptorSetLayoutBinding entries[] = {{0, storage, 1, compute}, {1, storage, 1, compute}};
        bindings = device->createDescriptorSetLayoutUnique({{}, 2, entries});
        pipelineLayout = device->createPipelineLayoutUnique({{}, 1, &*bindings});
        const vk::DescriptorPoolSize slots(storage, 2);
        descriptors = device->createDescriptorPoolUnique({{}, 1, 1, &slots});
        descriptor = device->allocateDescriptorSets({*descriptors, 1, &*bindings}).front();
        CreateLocalInput(capacity);
        const vk::DescriptorBufferInfo input(localInput ? *localInput : *upload, 0, VK_WHOLE_SIZE);
        const vk::DescriptorBufferInfo output(*filtered, 0, VK_WHOLE_SIZE);
        const vk::WriteDescriptorSet writes[] = {
            {descriptor, 0, 0, 1, storage, nullptr, &input}, {descriptor, 1, 0, 1, storage, nullptr, &output}
        };
        device->updateDescriptorSets(writes, {});
        auto shader = device->createShaderModuleUnique({{}, sizeof(ftgCompute), ftgCompute});
        const vk::PipelineShaderStageCreateInfo stage({}, compute, *shader, "main");
        pipeline = device->createComputePipelineUnique({}, {{}, stage, *pipelineLayout}).value;
    }

    void CreateUpload(vk::DeviceSize capacity) {
        vk::BufferUsageFlags usage = vk::BufferUsageFlagBits::eTransferSrc;
        if (computeAllowed) usage |= vk::BufferUsageFlagBits::eStorageBuffer;
        upload = device->createBufferUnique({{}, capacity, usage});
        uploadMemory = Allocate(device->getBufferMemoryRequirements(*upload),
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
        device->bindBufferMemory(*upload, *uploadMemory, 0);
        mapped = static_cast<BYTE*>(device->mapMemory(*uploadMemory, 0, capacity));
    }

    void CreateFrame() {
        const vk::DeviceSize bytes = vk::DeviceSize(size.width) * size.height * 2;
        const vk::DeviceSize referenceSize =
            vk::DeviceSize(size.width + 128 + ZoneStride(size.width + 128)) * (size.height + 128) * 2 + 4 + windBytes;
        const auto limit = gpu.getProperties().limits.maxStorageBufferRange;
        const auto required = sizeof(MapParams) + bytes + referenceSize;
        if (required > limit) computeAllowed = false;
        const auto extra = vk::DeviceSize(size.width + 128) * (size.height + 128) * 2;
        if (computeAllowed && gpuComposite && required + extra <= limit) originalBytes = static_cast<UINT>(extra);
        auto capacity = sizeof(MapParams) + bytes + (computeAllowed ? referenceSize + originalBytes : 0);
        try {
            CreateUpload(capacity);
        } catch (const std::exception&) {
            if (!originalBytes) throw;
            // Keep the smaller filter path if the extra mapped snapshot does not fit on x86.
            upload.reset();
            uploadMemory.reset();
            capacity -= originalBytes;
            originalBytes = 0;
            CreateUpload(capacity);
        }
        if (computeAllowed) {
            try { CreateFilter(bytes, capacity); }
            catch (const std::exception& error) { log("Vulkan map filters unavailable: %s", error.what()); }
        } else log("Vulkan map filters unavailable for this queue or resolution");
        source = device->createImageUnique({{}, vk::ImageType::e2D, rgb565, {size.width, size.height, 1},
            1, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal, Usage::eTransferSrc | Usage::eTransferDst});
        imageMemory = Allocate(device->getImageMemoryRequirements(*source), vk::MemoryPropertyFlagBits::eDeviceLocal);
        device->bindImageMemory(*source, *imageMemory, 0);
        acquired = device->createSemaphoreUnique({});
        finished = device->createFenceUnique({vk::FenceCreateFlagBits::eSignaled});
    }

    void Record(vk::CommandBuffer cmd, vk::Image dest, vk::Extent2D extent, bool useFilter) {
        constexpr vk::ImageSubresourceLayers layer(vk::ImageAspectFlagBits::eColor, 0, 0, 1);
        constexpr vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
        const auto barrier = [&](vk::Image image, Layout from, Layout to, vk::AccessFlags before,
                                 vk::AccessFlags after, vk::PipelineStageFlags src, vk::PipelineStageFlags dst) {
            vk::ImageMemoryBarrier change(before, after, from, to, VK_QUEUE_FAMILY_IGNORED,
                                          VK_QUEUE_FAMILY_IGNORED, image, range);
            cmd.pipelineBarrier(src, dst, {}, {}, {}, change);
        };
        cmd.begin(vk::CommandBufferBeginInfo{vk::CommandBufferUsageFlagBits::eSimultaneousUse});
        barrier(*source, Layout::eUndefined, Layout::eTransferDstOptimal, {}, Access::eTransferWrite,
                Stage::eTransfer, Stage::eTransfer);
        if (useFilter) {
            if (localInput) {
                // Finish uploads and prior reads of the filtered output before dispatch.
                vk::MemoryBarrier visible(Access::eTransferWrite, Access::eShaderRead);
                cmd.pipelineBarrier(Stage::eTransfer, Stage::eComputeShader, {}, visible, {}, {});
            }
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *pipelineLayout, 0, descriptor, {});
            cmd.dispatch((size.width + 15) / 16, (size.height + 7) / 8, 1);
            vk::MemoryBarrier done(Access::eShaderWrite, Access::eTransferRead);
            cmd.pipelineBarrier(Stage::eComputeShader, Stage::eTransfer, {}, done, {}, {});
        }
        vk::BufferImageCopy copy(useFilter ? 0 : sizeof(MapParams), 0, 0, layer, {}, {size.width, size.height, 1});
        cmd.copyBufferToImage(useFilter ? *filtered : *upload, *source, Layout::eTransferDstOptimal, copy);
        barrier(*source, Layout::eTransferDstOptimal, Layout::eTransferSrcOptimal, Access::eTransferWrite,
                Access::eTransferRead, Stage::eTransfer, Stage::eTransfer);
        barrier(dest, Layout::eUndefined, Layout::eTransferDstOptimal, {}, Access::eTransferWrite,
                Stage::eTransfer, Stage::eTransfer);
        vk::ImageBlit region;
        region.srcSubresource = region.dstSubresource = layer;
        region.srcOffsets[1] = vk::Offset3D(int(size.width), int(size.height), 1);
        region.dstOffsets[1] = vk::Offset3D(int(extent.width), int(extent.height), 1);
        cmd.blitImage(*source, Layout::eTransferSrcOptimal, dest, Layout::eTransferDstOptimal,
                      region, vk::Filter::eNearest);
        barrier(dest, Layout::eTransferDstOptimal, Layout::ePresentSrcKHR, Access::eTransferWrite,
                {}, Stage::eTransfer, Stage::eBottomOfPipe);
        cmd.end();
    }

    bool Rebuild() {
        const auto caps = gpu.getSurfaceCapabilitiesKHR(*surface);
        auto extent = caps.currentExtent;
        if (extent.width == UINT32_MAX) extent = size;
        if (!extent.width || !extent.height) return false;
        const auto formats = gpu.getSurfaceFormatsKHR(*surface);
        const auto format = std::find_if(formats.begin(), formats.end(), [&](const auto& f) {
            return (f.format == vk::Format::eB8G8R8A8Unorm || f.format == vk::Format::eR8G8B8A8Unorm) &&
                (gpu.getFormatProperties(f.format).optimalTilingFeatures & vk::FormatFeatureFlagBits::eBlitDst);
        });
        if (format == formats.end() || !(caps.supportedUsageFlags & Usage::eTransferDst))
            throw std::runtime_error("no compatible Vulkan swapchain format");
        device->waitIdle();
        if (!commands.empty()) device->freeCommandBuffers(*pool, commands);
        commands.clear();
        ready.clear();
        const auto modes = gpu.getSurfacePresentModesKHR(*surface);
        const bool mailbox = preferMailbox &&
            std::find(modes.begin(), modes.end(), vk::PresentModeKHR::eMailbox) != modes.end();
        vk::SwapchainCreateInfoKHR info({}, *surface, std::max(3u, caps.minImageCount),
            format->format, format->colorSpace, extent, 1, Usage::eTransferDst);
        if (caps.maxImageCount) info.minImageCount = std::min(info.minImageCount, caps.maxImageCount);
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
        info.presentMode = mailbox ? vk::PresentModeKHR::eMailbox : vk::PresentModeKHR::eFifo;
        info.clipped = true;
        info.oldSwapchain = swap.get();
        swap = device->createSwapchainKHRUnique(info);
        const auto images = device->getSwapchainImagesKHR(*swap);
        log("Vulkan: %s, %zu swapchain images", mailbox ? "Mailbox" : "FIFO", images.size());
        commands = device->allocateCommandBuffers({*pool, vk::CommandBufferLevel::ePrimary, UINT(images.size()) * (pipeline ? 2u : 1u)});
        for (size_t i = 0; i < images.size(); ++i) {
            ready.push_back(device->createSemaphoreUnique({}));
            Record(commands[i], images[i], extent, false);
            if (pipeline) Record(commands[i + images.size()], images[i], extent, true);
        }
        refresh = false;
        return true;
    }

public:
    ~VulkanDisplay() {
        if (device) {
            (void)VULKAN_HPP_DEFAULT_DISPATCHER.vkDeviceWaitIdle(*device);
            if (mapped) device->unmapMemory(*uploadMemory);
        }
    }

    HRESULT Start(HWND window, UINT width, UINT height, Log logger) {
        log = logger;
        try {
            size = vk::Extent2D(width, height);
            Connect(window);
            CreateFrame();
            if (pipeline) {
                weatherWidth = width + 128;
                weatherHeight = height + 128;
                canComposite = originalBytes != 0;
                log("Vulkan map composition: %s, input: %s", canComposite ? "GPU" : "CPU",
                    localInput ? "device local" : "host");
            }
            return Rebuild() ? S_OK : E_FAIL;
        } catch (const std::exception& error) {
            log("Vulkan startup: %s", error.what());
            return E_FAIL;
        }
    }

private:
    void StageBlock(UINT offset, const void* src, UINT bytes) {
        uploads[uploadCount++] = {mapped + offset, static_cast<const BYTE*>(src), bytes, 1, bytes, bytes};
        if (localInput) ranges[rangeCount++] = vk::BufferCopy(offset, offset, (bytes + 3u) & ~3u);
    }

    void StageMap(const Filter& filter) {
        auto p = filter.params;
        p.screenWidth = size.width;
        p.screenHeight = size.height;
        const UINT frameEnd = sizeof(p) + size.width * size.height * 2;
        const UINT windStart = frameEnd + originalBytes;
        const UINT mapStart = windStart + windBytes;
        p.offset = (mapStart - sizeof(p)) / 4;
        std::memcpy(mapped, &p, sizeof(p));
        // The frame itself is populated by Copy before submission.
        rangeCount = 1;
        ranges[0] = vk::BufferCopy(0, 0, frameEnd);
        if (filter.wind && !windLoaded) {
            StageBlock(windStart, filter.wind, windBytes);
            windLoaded = true;
        }
        if (filtering && lastMap == filter.generation) return;
        const UINT bytes = p.width * p.height * 2;
        if (filter.original && (!filtering || lastOriginal != filter.originalGeneration)) {
            StageBlock(frameEnd, filter.original, bytes);
            if (performanceLog) ++timing.originalUploads;
            lastOriginal = filter.originalGeneration;
        }
        StageBlock(mapStart, filter.reference, bytes);
        if (filter.zones && (!filtering || lastZones != filter.zoneGeneration)) {
            StageBlock(mapStart + ((bytes + 3u) & ~3u), filter.zones, filter.Stride() * p.height * 2);
            if (performanceLog) ++timing.zoneUploads;
            lastZones = filter.zoneGeneration;
        }
        lastMap = filter.generation;
    }

    void SubmitTransfer(vk::PipelineStageFlags stage) {
        transfer.reset();
        transfer.begin(vk::CommandBufferBeginInfo{vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
        // Only overwrite the input when the previous compute pass has finished reading.
        transfer.pipelineBarrier(Stage::eComputeShader, Stage::eTransfer, {}, {}, {}, {});
        transfer.copyBuffer(*upload, *localInput, rangeCount, ranges);
        transfer.end();
        const vk::SubmitInfo copy(1, &*acquired, &stage, 1, &transfer);
        queue.submit(copy, *finished);
        pending = false;
    }

public:
    HRESULT BeginFrame(const Filter& filter) {
        if (failed) return E_FAIL;
        try {
            // One reusable upload buffer. Wait for its transfer before overwriting it.
            const auto waitStart = performanceLog ? MapTiming::Now() : 0;
            const auto result = device->waitForFences(*finished, true, 100000000);
            if (performanceLog) timing.fence.Add(MapTiming::Now() - waitStart);
            if (result != vk::Result::eSuccess) return S_FALSE;
            uploadCount = 0;
            const bool enabled = pipeline && filter.Fits(size.width, size.height);
            if (pending) {
                // An out-of-date or timed-out acquisition skipped the previous upload.
                filtering = windLoaded = pending = false;
            }
            if (enabled) {
                StageMap(filter);
                pending = bool(localInput);
            }
            filtering = enabled;
            return S_OK;
        } catch (const std::exception&) {
            failed = true;
            return E_FAIL;
        }
    }

    void Copy(UINT x, UINT y, UINT width, UINT height, const BYTE* src, UINT pitch) {
        BYTE* dst = mapped + sizeof(MapParams) + (size.width * y + x) * 2;
        uploads[uploadCount++] = {dst, src, width * 2, height, size.width * 2, pitch};
    }

    // Finish all reads while DirectDraw still holds the frame lock. Divide each
    // large block into disjoint ranges and join just once before submission.
    void FlushUploads() {
        const UINT parts = size.width * size.height >= 1920u * 1080u ? 4u : 1u;
        auto copy = [&](UINT part) {
            for (UINT n = 0; n < uploadCount; ++n) {
                const auto& u = uploads[n];
                if (u.dstPitch == u.bytes && u.srcPitch == u.bytes) {
                    const UINT bytes = u.bytes * u.rows;
                    const UINT chunk = (bytes / parts) & ~63u;
                    const UINT begin = chunk * part;
                    const UINT end = part + 1 == parts ? bytes : begin + chunk;
                    if (end > begin) std::memcpy(u.dst + begin, u.src + begin, end - begin);
                } else {
                    const UINT end = u.rows * (part + 1) / parts;
                    for (UINT y = u.rows * part / parts; y < end; ++y)
                        std::memcpy(u.dst + y * u.dstPitch, u.src + y * u.srcPitch, u.bytes);
                }
            }
        };
        if (parts == 1) return copy(0);
        constexpr UINT indices[] = {0, 1, 2, 3};
        std::for_each(std::execution::par, std::begin(indices), std::end(indices), copy);
    }

    HRESULT Present() {
        try {
            if (refresh && !Rebuild()) return S_FALSE;
            const auto start = performanceLog ? MapTiming::Now() : 0;
            const auto image = device->acquireNextImageKHR(*swap, 100000000, *acquired);
            if (performanceLog) timing.acquire.Add(MapTiming::Now() - start);
            if (image.result == vk::Result::eTimeout || image.result == vk::Result::eNotReady) return S_FALSE;
            const UINT i = image.value;
            vk::PipelineStageFlags stage = Stage::eTransfer;
            const auto& draw = commands[filtering ? i + ready.size() : i];
            device->resetFences(*finished);
            if (filtering && localInput) {
                // The CPU may reuse upload memory as soon as the transfer completes.
                // Compute and presentation remain ordered on the same queue.
                SubmitTransfer(stage);
                queue.submit(vk::SubmitInfo(0, nullptr, nullptr, 1, &draw, 1, &*ready[i]));
            } else {
                queue.submit(vk::SubmitInfo(1, &*acquired, &stage, 1, &draw, 1, &*ready[i]), *finished);
            }
            const auto result = queue.presentKHR(vk::PresentInfoKHR(1, &*ready[i], 1, &*swap, &i));
            refresh = result == vk::Result::eSuboptimalKHR || image.result == vk::Result::eSuboptimalKHR;
            return S_OK;
        } catch (const vk::OutOfDateKHRError&) {
            refresh = true;
            return S_FALSE;
        } catch (const std::exception& error) {
            failed = true;
            log("Vulkan presentation: %s", error.what());
            return E_FAIL;
        }
    }
};
}
