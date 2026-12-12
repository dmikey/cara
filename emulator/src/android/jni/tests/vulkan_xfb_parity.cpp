// Private device component test. Data and shader binaries are external files.
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Path = std::filesystem::path;
using Bytes = std::vector<char>;
constexpr uint32_t Width = 128;
constexpr uint32_t Words = 22;
constexpr uint32_t BatchCorners = 3072;

void Require(bool yes, const char* what) {
    if (!yes)
        throw std::runtime_error(what);
}

void Check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) {
        std::fprintf(stderr, "%s: Vulkan result %d\n", what, result);
        throw std::runtime_error(what);
    }
}

Bytes Read(const Path& path, size_t limit, bool exact = true) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    Require(size > 0 && size_t(size) <= limit && (!exact || size_t(size) == limit), "Input extent");
    Bytes bytes(static_cast<size_t>(size));
    file.seekg(0);
    Require(bool(file.read(bytes.data(), bytes.size())), "Read input");
    return bytes;
}

struct Buffer {
    VkBuffer handle{};
    VkDeviceMemory memory{};
    VkDeviceSize bytes{};
};

struct Image {
    VkImage handle{};
    VkImageView view{};
};

class Runner {
public:
    ~Runner() {
        // A timed-out diagnostic exits as an owned process. Its in-flight
        // objects cannot be destroyed or waited on again safely here.
        if (pending)
            return;
        for (auto action = cleanup.rbegin(); action != cleanup.rend(); ++action)
            (*action)();
    }

    void Init() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Cara captured vertex oracle";
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo instance_info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        instance_info.pApplicationInfo = &app;
        Check(vkCreateInstance(&instance_info, nullptr, &instance), "Create instance");
        cleanup.push_back([=, this]{ vkDestroyInstance(instance, nullptr); });
        uint32_t count = 0;
        Check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Count physical devices");
        Require(count > 0 && count <= 16, "Vulkan device count");
        std::vector<VkPhysicalDevice> devices(count);
        Check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "Enumerate physical devices");
        for (auto candidate : devices) {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(candidate, &props);
            if (props.vendorID == 0x13B5 && std::strstr(props.deviceName, "G57")) {
                physical = candidate;
                properties = props;
                break;
            }
        }
        Require(physical != VK_NULL_HANDLE, "Expected physical Mali-G57");
        Require(properties.apiVersion >= VK_API_VERSION_1_1, "Vulkan 1.1 required for extension feature query");
        uint32_t extension_count = 0;
        Check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, nullptr),
              "Count device extensions");
        Require(extension_count <= 1024, "Device extension count");
        std::vector<VkExtensionProperties> extensions(extension_count);
        Check(vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, extensions.data()),
              "Enumerate device extensions");
        bool extension_found = false;
        for (const auto& extension : extensions)
            extension_found |= std::strcmp(extension.extensionName, VK_EXT_TRANSFORM_FEEDBACK_EXTENSION_NAME) == 0;
        Require(extension_found, "Vulkan transform feedback extension unavailable");
        VkPhysicalDeviceTransformFeedbackFeaturesEXT feedback_features{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &feedback_features;
        vkGetPhysicalDeviceFeatures2(physical, &features);
        Require(feedback_features.transformFeedback, "Vulkan transform feedback feature unavailable");
        VkPhysicalDeviceProperties2 properties2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
        properties2.pNext = &feedback_properties;
        vkGetPhysicalDeviceProperties2(physical, &properties2);
        Require(feedback_properties.maxTransformFeedbackBuffers >= 1 &&
                    feedback_properties.maxTransformFeedbackBufferDataStride >= Words * sizeof(uint32_t) &&
                    feedback_properties.maxTransformFeedbackBufferDataSize >= Words * sizeof(uint32_t),
                "Vulkan transform feedback limits");
        uint32_t families = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, nullptr);
        std::vector<VkQueueFamilyProperties> queues(families);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, queues.data());
        constexpr uint32_t required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        while (family < families && (queues[family].queueFlags & required) != required)
            ++family;
        Require(family < families && queues[family].queueCount, "Graphics plus compute queue");
        const float priority = 1;
        VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue_info.queueFamilyIndex = family;
        queue_info.queueCount = 1;
        queue_info.pQueuePriorities = &priority;
        VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        device_info.queueCreateInfoCount = 1;
        device_info.pQueueCreateInfos = &queue_info;
        const char* extension = VK_EXT_TRANSFORM_FEEDBACK_EXTENSION_NAME;
        device_info.enabledExtensionCount = 1;
        device_info.ppEnabledExtensionNames = &extension;
        feedback_features.geometryStreams = VK_FALSE;
        device_info.pNext = &feedback_features;
        Check(vkCreateDevice(physical, &device_info, nullptr, &device), "Create logical device");
        cleanup.push_back([=, this]{ vkDestroyDevice(device, nullptr); });
        bind_feedback = reinterpret_cast<PFN_vkCmdBindTransformFeedbackBuffersEXT>(
            vkGetDeviceProcAddr(device, "vkCmdBindTransformFeedbackBuffersEXT"));
        begin_feedback = reinterpret_cast<PFN_vkCmdBeginTransformFeedbackEXT>(
            vkGetDeviceProcAddr(device, "vkCmdBeginTransformFeedbackEXT"));
        end_feedback = reinterpret_cast<PFN_vkCmdEndTransformFeedbackEXT>(
            vkGetDeviceProcAddr(device, "vkCmdEndTransformFeedbackEXT"));
        Require(bind_feedback && begin_feedback && end_feedback, "Vulkan transform feedback entry points");
        vkGetDeviceQueue(device, family, 0, &queue);
        vkGetPhysicalDeviceMemoryProperties(physical, &memory_properties);
        VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = family;
        Check(vkCreateCommandPool(device, &pool_info, nullptr, &pool), "Create command pool");
        cleanup.push_back([=, this]{ vkDestroyCommandPool(device, pool, nullptr); });
        VkCommandBufferAllocateInfo command_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        command_info.commandPool = pool;
        command_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        command_info.commandBufferCount = 1;
        Check(vkAllocateCommandBuffers(device, &command_info, &command), "Allocate command buffer");
        VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        Check(vkCreateFence(device, &fence_info, nullptr, &fence), "Create fence");
        cleanup.push_back([=, this]{ vkDestroyFence(device, fence, nullptr); });
        timestamp_bits = queues[family].timestampValidBits;
        if (timestamp_bits > 0 && timestamp_bits <= 64 && properties.limits.timestampPeriod > 0) {
            VkQueryPoolCreateInfo timestamps{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            timestamps.queryType = VK_QUERY_TYPE_TIMESTAMP;
            timestamps.queryCount = 2;
            Check(vkCreateQueryPool(device, &timestamps, nullptr, &timer), "Create timestamp pool");
            cleanup.push_back([=, this]{ vkDestroyQueryPool(device, timer, nullptr); });
        }
        std::fprintf(stderr, "Mali Vulkan %u driver %u, queue timestamp bits %u\n",
                     properties.apiVersion, properties.driverVersion, queues[family].timestampValidBits);
    }

    Buffer MakeBuffer(VkDeviceSize bytes, VkBufferUsageFlags usage, const char* data = nullptr,
                      VkMemoryPropertyFlags memory_flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) {
        VkBufferCreateInfo create{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        create.size = bytes;
        create.usage = usage;
        Buffer buffer{};
        buffer.bytes = bytes;
        Check(vkCreateBuffer(device, &create, nullptr, &buffer.handle), "Create buffer");
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, buffer.handle, &req);
        try {
            buffer.memory = Allocate(req, memory_flags);
        } catch (...) {
            vkDestroyBuffer(device, buffer.handle, nullptr);
            throw;
        }
        cleanup.push_back([=, this]{
            vkDestroyBuffer(device, buffer.handle, nullptr);
            vkFreeMemory(device, buffer.memory, nullptr);
        });
        Check(vkBindBufferMemory(device, buffer.handle, buffer.memory, 0), "Bind buffer memory");
        if (data) {
            auto mapped = Map(buffer);
            std::memcpy(mapped, data, bytes);
            vkUnmapMemory(device, buffer.memory);
        }
        return buffer;
    }

    Image Upload(const Bytes& pixels, VkFormat format, uint32_t rows) {
        Image image{};
        VkImageCreateInfo create{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        create.imageType = VK_IMAGE_TYPE_2D;
        create.format = format;
        create.extent = {Width, rows, 1};
        create.mipLevels = 1;
        create.arrayLayers = 1;
        create.samples = VK_SAMPLE_COUNT_1_BIT;
        create.tiling = VK_IMAGE_TILING_OPTIMAL;
        create.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        Check(vkCreateImage(device, &create, nullptr, &image.handle), "Create input image");
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, image.handle, &req);
        VkDeviceMemory memory{};
        try {
            memory = Allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        } catch (...) {
            vkDestroyImage(device, image.handle, nullptr);
            throw;
        }
        cleanup.push_back([=, this]{
            vkDestroyImage(device, image.handle, nullptr);
            vkFreeMemory(device, memory, nullptr);
        });
        Check(vkBindImageMemory(device, image.handle, memory, 0), "Bind image memory");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = image.handle;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        Check(vkCreateImageView(device, &view, nullptr, &image.view), "Create input view");
        cleanup.push_back([=, this]{ vkDestroyImageView(device, image.view, nullptr); });
        const auto upload = MakeBuffer(pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, pixels.data());
        Begin();
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.image = image.handle;
        barrier.subresourceRange = view.subresourceRange;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = create.extent;
        vkCmdCopyBufferToImage(command, upload.handle, image.handle, barrier.newLayout, 1, &copy);
        barrier.oldLayout = barrier.newLayout;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        Submit();
        return image;
    }

    void Build(const Path& shaders, Buffer vs, Buffer layout_data, Buffer common, Buffer light, Image input,
               Image indices, Buffer intermediate) {
        constexpr std::array binding{
            VkDescriptorSetLayoutBinding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, Both, nullptr},
            VkDescriptorSetLayoutBinding{1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, Both, nullptr},
            VkDescriptorSetLayoutBinding{2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, Both, nullptr},
            VkDescriptorSetLayoutBinding{3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, Both, nullptr},
            VkDescriptorSetLayoutBinding{4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, Both, nullptr},
            VkDescriptorSetLayoutBinding{5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, Both, nullptr},
            VkDescriptorSetLayoutBinding{6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, Both, nullptr},
        };
        VkDescriptorSetLayoutCreateInfo descriptors{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        descriptors.bindingCount = binding.size();
        descriptors.pBindings = binding.data();
        VkDescriptorSetLayout set_layout{};
        Check(vkCreateDescriptorSetLayout(device, &descriptors, nullptr, &set_layout), "Create descriptor layout");
        cleanup.push_back([=, this]{ vkDestroyDescriptorSetLayout(device, set_layout, nullptr); });
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
                                             {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2},
                                             {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
        VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool_info.maxSets = 1;
        pool_info.poolSizeCount = std::size(sizes);
        pool_info.pPoolSizes = sizes;
        VkDescriptorPool descriptor_pool{};
        Check(vkCreateDescriptorPool(device, &pool_info, nullptr, &descriptor_pool), "Create descriptor pool");
        cleanup.push_back([=, this]{ vkDestroyDescriptorPool(device, descriptor_pool, nullptr); });
        VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool = descriptor_pool;
        allocate.descriptorSetCount = 1;
        allocate.pSetLayouts = &set_layout;
        Check(vkAllocateDescriptorSets(device, &allocate, &set), "Allocate descriptor set");
        VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        VkSampler sampler{};
        Check(vkCreateSampler(device, &sampler_info, nullptr, &sampler), "Create nearest sampler");
        cleanup.push_back([=, this]{ vkDestroySampler(device, sampler, nullptr); });
        const auto buf = [](Buffer b) { return VkDescriptorBufferInfo{b.handle, 0, b.bytes}; };
        const std::array buffers{buf(vs), buf(layout_data), buf(common), buf(light), buf(intermediate)};
        const VkDescriptorImageInfo images[] = {{sampler, input.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                {sampler, indices.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        std::array<VkWriteDescriptorSet, binding.size()> writes{};
        size_t b = 0, i = 0;
        for (size_t index = 0; index < binding.size(); ++index) {
            auto& write = writes[index];
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = set;
            write.dstBinding = binding[index].binding;
            write.descriptorCount = 1;
            write.descriptorType = binding[index].descriptorType;
            if (write.descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
                write.pImageInfo = &images[i++];
            else
                write.pBufferInfo = &buffers[b++];
        }
        vkUpdateDescriptorSets(device, writes.size(), writes.data(), 0, nullptr);
        VkPipelineLayoutCreateInfo pipeline_layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pipeline_layout.setLayoutCount = 1;
        pipeline_layout.pSetLayouts = &set_layout;
        Check(vkCreatePipelineLayout(device, &pipeline_layout, nullptr, &pipeline), "Create pipeline layout");
        cleanup.push_back([=, this]{ vkDestroyPipelineLayout(device, pipeline, nullptr); });

        VkComputePipelineCreateInfo compute_info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        compute_info.stage = Stage(shaders / "candidate.comp.spv", VK_SHADER_STAGE_COMPUTE_BIT);
        compute_info.layout = pipeline;
        Check(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compute_info, nullptr, &compute),
              "Create capture-backed compute pipeline");
        cleanup.push_back([=, this]{ vkDestroyPipeline(device, compute, nullptr); });
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        VkRenderPassCreateInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        render.subpassCount = 1;
        render.pSubpasses = &subpass;
        Check(vkCreateRenderPass(device, &render, nullptr, &render_pass), "Create diagnostic render pass");
        cleanup.push_back([=, this]{ vkDestroyRenderPass(device, render_pass, nullptr); });
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = render_pass;
        fb.width = fb.height = fb.layers = 1;
        Check(vkCreateFramebuffer(device, &fb, nullptr, &framebuffer), "Create diagnostic framebuffer");
        cleanup.push_back([=, this]{ vkDestroyFramebuffer(device, framebuffer, nullptr); });
        reference = Graphics(Stage(shaders / "reference.xfb.vert.spv", VK_SHADER_STAGE_VERTEX_BIT));
        gather = Graphics(Stage(shaders / "candidate.xfb.vert.spv", VK_SHADER_STAGE_VERTEX_BIT));
    }

    size_t Run(bool candidate, uint32_t sources, uint32_t corners, Buffer oracle, const Bytes& expected) {
        Require(oracle.bytes <= feedback_properties.maxTransformFeedbackBufferSize, "Oracle buffer size limit");
        // Initialize to an impossible uniform bit pattern to catch a missing store.
        std::memset(Map(oracle), 0xCB, oracle.bytes);
        vkUnmapMemory(device, oracle.memory);
        Begin();
        if (timer) {
            vkCmdResetQueryPool(command, timer, 0, 2);
            vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, timer, 0);
        }
        if (candidate) {
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, compute);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline, 0, 1, &set, 0, nullptr);
            vkCmdDispatch(command, (sources + 63) / 64, 1, 1);
            MemoryBarrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                          VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        }
        VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        render.renderPass = render_pass;
        render.framebuffer = framebuffer;
        render.renderArea.extent = {1, 1};
        vkCmdBeginRenderPass(command, &render, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, candidate ? gather : reference);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline, 0, 1, &set, 0, nullptr);
        for (uint32_t first = 0; first < corners; first += BatchCorners) {
            const uint32_t count = std::min(BatchCorners, corners - first);
            const VkDeviceSize offset = VkDeviceSize(first) * Words * sizeof(uint32_t);
            const VkDeviceSize bytes = VkDeviceSize(count) * Words * sizeof(uint32_t);
            bind_feedback(command, 0, 1, &oracle.handle, &offset, &bytes);
            begin_feedback(command, 0, 0, nullptr, nullptr);
            vkCmdDraw(command, count, 1, first, 0);
            end_feedback(command, 0, 0, nullptr, nullptr);
        }
        vkCmdEndRenderPass(command);
        if (timer)
            vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timer, 1);
        MemoryBarrier(VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT, VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT,
                      VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
        const auto start = std::chrono::steady_clock::now();
        Submit();
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start).count();
        std::fprintf(stderr, "%s oracle submit-to-fence %lld ns", candidate ? "Candidate" : "Control",
                     static_cast<long long>(elapsed));
        if (timer) {
            uint64_t stamps[2]{};
            Check(vkGetQueryPoolResults(device, timer, 0, 2, sizeof(stamps), stamps, sizeof(stamps[0]),
                                        VK_QUERY_RESULT_64_BIT), "Read completed timestamp pair");
            const uint64_t mask = timestamp_bits == 64 ? UINT64_MAX : (uint64_t{1} << timestamp_bits) - 1;
            const uint64_t ticks = (stamps[1] - stamps[0]) & mask;
            std::fprintf(stderr, ", device oracle span %.0f ns", double(ticks) * properties.limits.timestampPeriod);
        }
        std::fprintf(stderr, "\n");
        const auto* result = static_cast<const char*>(Map(oracle));
        size_t mismatches = 0;
        for (size_t offset = 0; offset < expected.size(); offset += sizeof(uint32_t))
            if (std::memcmp(result + offset, expected.data() + offset, sizeof(uint32_t)) != 0)
                ++mismatches;
        vkUnmapMemory(device, oracle.memory);
        return mismatches;
    }

private:
    static constexpr auto Both = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_VERTEX_BIT;
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceTransformFeedbackPropertiesEXT feedback_properties{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_PROPERTIES_EXT};
    VkPhysicalDeviceMemoryProperties memory_properties{};
    PFN_vkCmdBindTransformFeedbackBuffersEXT bind_feedback{};
    PFN_vkCmdBeginTransformFeedbackEXT begin_feedback{};
    PFN_vkCmdEndTransformFeedbackEXT end_feedback{};
    VkDevice device{};
    VkQueue queue{};
    uint32_t family{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkFence fence{};
    VkQueryPool timer{};
    uint32_t timestamp_bits{};
    VkDescriptorSet set{};
    VkPipelineLayout pipeline{};
    VkRenderPass render_pass{};
    VkFramebuffer framebuffer{};
    VkPipeline compute{}, reference{}, gather{};
    bool pending = false;
    std::vector<std::function<void()>> cleanup;

    VkDeviceMemory Allocate(VkMemoryRequirements req, VkMemoryPropertyFlags flags) {
        for (uint32_t type = 0; type < memory_properties.memoryTypeCount; ++type) {
            if ((req.memoryTypeBits & (1u << type)) &&
                (memory_properties.memoryTypes[type].propertyFlags & flags) == flags) {
                VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                info.allocationSize = req.size;
                info.memoryTypeIndex = type;
                VkDeviceMemory result{};
                Check(vkAllocateMemory(device, &info, nullptr, &result), "Allocate compatible memory");
                return result;
            }
        }
        throw std::runtime_error("Compatible Vulkan memory unavailable");
    }

    void* Map(Buffer buffer) {
        void* mapped = nullptr;
        Check(vkMapMemory(device, buffer.memory, 0, buffer.bytes, 0, &mapped), "Map coherent buffer");
        return mapped;
    }

    VkPipelineShaderStageCreateInfo Stage(const Path& path, VkShaderStageFlagBits stage) {
        const auto bytes = Read(path, 512 * 1024, false);
        Require(bytes.size() % sizeof(uint32_t) == 0, "SPIR-V word extent");
        std::vector<uint32_t> words(bytes.size() / sizeof(uint32_t));
        std::memcpy(words.data(), bytes.data(), bytes.size());
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = bytes.size();
        info.pCode = words.data();
        VkShaderModule module{};
        Check(vkCreateShaderModule(device, &info, nullptr, &module), "Create shader module");
        cleanup.push_back([=, this]{ vkDestroyShaderModule(device, module, nullptr); });
        VkPipelineShaderStageCreateInfo result{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        result.stage = stage;
        result.module = module;
        result.pName = "main";
        return result;
    }

    VkPipeline Graphics(VkPipelineShaderStageCreateInfo stage) {
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.rasterizerDiscardEnable = VK_TRUE;
        raster.lineWidth = 1.f;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount = 1;
        info.pStages = &stage;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pRasterizationState = &raster;
        info.layout = pipeline;
        info.renderPass = render_pass;
        VkPipeline result{};
        Check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &result),
              "Create diagnostic vertex pipeline");
        cleanup.push_back([=, this]{ vkDestroyPipeline(device, result, nullptr); });
        return result;
    }

    void Begin() {
        Check(vkResetCommandBuffer(command, 0), "Reset command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(command, &begin), "Begin command buffer");
    }

    void Submit() {
        Check(vkEndCommandBuffer(command), "End command buffer");
        Check(vkResetFences(device, 1, &fence), "Reset fence");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        Check(vkQueueSubmit(queue, 1, &submit, fence), "Submit diagnostic commands");
        pending = true;
        Check(vkWaitForFences(device, 1, &fence, VK_TRUE, 10'000'000'000ull), "Wait for diagnostics");
        pending = false;
    }

    void MemoryBarrier(VkPipelineStageFlags source_stage, VkAccessFlags source,
                       VkPipelineStageFlags destination_stage, VkAccessFlags destination) {
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = source;
        barrier.dstAccessMask = destination;
        vkCmdPipelineBarrier(command, source_stage, destination_stage, 0, 1, &barrier,
                             0, nullptr, 0, nullptr);
    }
};

uint32_t Parse(const char* value, uint32_t limit) {
    size_t read = 0;
    const std::string text(value);
    const auto integer = std::stoul(text, &read);
    Require(read == text.size() && integer > 0 && integer <= limit, "Positive bounded shape field");
    return static_cast<uint32_t>(integer);
}
}

int main(int argc, char** argv) {
    try {
        Require(argc == 8, "Usage: vulkan_vertex_parity shaders draw sources corners input_rows index_rows gles_reference");
        const Path draw(argv[2]);
        const uint32_t sources = Parse(argv[3], 65535);
        const uint32_t corners = Parse(argv[4], 65535);
        const uint32_t input_rows = Parse(argv[5], 512);
        const uint32_t index_rows = Parse(argv[6], 1024);
        Require(corners % 3 == 0 && sources <= corners &&
                    (corners + Width - 1) / Width == index_rows, "Dense triangle shape");
        const auto expected = Read(argv[7], size_t(corners) * Words * sizeof(uint32_t));
        const auto packed = Read(draw / "input.bin", size_t(input_rows) * Width * 16);
        const auto indices = Read(draw / "indices.bin", size_t(index_rows) * Width * 2);
        const auto layout = Read(draw / "layout.bin", 256);
        const auto bools = Read(draw / "vs_bools.bin", 64);
        const auto ints = Read(draw / "vs_ints.bin", 64);
        const auto floats = Read(draw / "vs_floats.bin", 1536);
        const auto common = Read(draw / "common.bin", 288);
        const auto light = Read(draw / "light.bin", 1040);
        std::array<char, 1856> vs_uniforms{};
        for (size_t i = 0; i < 16; ++i)
            std::memcpy(vs_uniforms.data() + i * 16, bools.data() + i * 4, 4);
        std::memcpy(vs_uniforms.data() + 256, ints.data(), ints.size());
        std::memcpy(vs_uniforms.data() + 320, floats.data(), floats.size());
        std::array<char, 272> packed_layout{};
        std::memcpy(packed_layout.data(), layout.data(), layout.size());
        std::memcpy(packed_layout.data() + layout.size(), &sources, sizeof(sources));

        Runner runner;
        runner.Init();
        const auto input_image = runner.Upload(packed, VK_FORMAT_R32G32B32A32_UINT, input_rows);
        const auto index_image = runner.Upload(indices, VK_FORMAT_R16_UINT, index_rows);
        const auto vs_buffer = runner.MakeBuffer(vs_uniforms.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, vs_uniforms.data());
        const auto layout_buffer = runner.MakeBuffer(packed_layout.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, packed_layout.data());
        const auto common_buffer = runner.MakeBuffer(common.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, common.data());
        const auto light_buffer = runner.MakeBuffer(light.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, light.data());
        const auto intermediate = runner.MakeBuffer(size_t(sources) * 6 * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                    nullptr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        const auto oracle = runner.MakeBuffer(expected.size(), VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT);
        runner.Build(argv[1], vs_buffer, layout_buffer, common_buffer, light_buffer, input_image, index_image,
                     intermediate);
        const auto reference_mismatch = runner.Run(false, sources, corners, oracle, expected);
        const auto candidate_mismatch = runner.Run(true, sources, corners, oracle, expected);
        std::printf("{\"compared_words\":%zu,\"vulkan_reference_mismatch\":%zu,\"vulkan_candidate_mismatch\":%zu}\n",
                    expected.size() / sizeof(uint32_t), reference_mismatch, candidate_mismatch);
        Require(reference_mismatch == 0 && candidate_mismatch == 0, "Vulkan to GLES exact output parity");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
