#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr uint32_t WindowWidth = 960;
constexpr uint32_t WindowHeight = 720;
constexpr uint32_t TriangleCount = 16;

VkSampleCountFlagBits readSampleCount() {
    std::cout << "Samples per pixel (1, 2, 4, 8, 16, or 32): " << std::flush;
    int count = 0;
    if (!(std::cin >> count)) {
        throw std::runtime_error("Failed to read the requested MSAA sample count.");
    }

    switch (count) {
    case 1: return VK_SAMPLE_COUNT_1_BIT;
    case 2: return VK_SAMPLE_COUNT_2_BIT;
    case 4: return VK_SAMPLE_COUNT_4_BIT;
    case 8: return VK_SAMPLE_COUNT_8_BIT;
    case 16: return VK_SAMPLE_COUNT_16_BIT;
    case 32: return VK_SAMPLE_COUNT_32_BIT;
    default:
        throw std::runtime_error("Invalid MSAA sample count. Enter 1, 2, 4, 8, 16, or 32.");
    }
}

int32_t readFragmentCoordinate(const char* name) {
    std::cout << name << ": " << std::flush;
    int32_t coordinate = 0;
    if (!(std::cin >> coordinate)) {
        throw std::runtime_error(std::string("Failed to read ") + name + ".");
    }
    return coordinate;
}

struct FragmentParameters {
    uint32_t sampleCount;
    int32_t fragX;
    int32_t fragY;
	int32_t coverageMethod;
    int32_t startIterValue;
};

static_assert(sizeof(FragmentParameters) == 5 * sizeof(uint32_t));

void checkVk(VkResult result, const char* operation) {
    if (result != VK_SUCCESS) {
        throw std::runtime_error(std::string(operation) + " failed with VkResult " +
                                 std::to_string(result));
    }
}

struct QueueFamilies {
    std::optional<uint32_t> graphics;
    std::optional<uint32_t> present;

    bool complete() const { return graphics.has_value() && present.has_value(); }
};

struct SwapchainSupport {
    VkSurfaceCapabilitiesKHR capabilities{};
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
};

class TriangleGrid {
public:
    void run() {
        sampleCount_ = readSampleCount();
        fragX_ = readFragmentCoordinate("frag_x");
        fragY_ = readFragmentCoordinate("frag_y");
        coverageMethod_ = readFragmentCoordinate("coverageMethod");
        startIterValue_ = readFragmentCoordinate("startIterValue");

        initWindow();
        try {
            initVulkan();
            mainLoop();
        } catch (...) {
            cleanupVulkan();
            glfwDestroyWindow(window_);
            glfwTerminate();
            throw;
        }
        cleanupVulkan();
        glfwDestroyWindow(window_);
        glfwTerminate();
    }

private:
    GLFWwindow* window_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkSampleCountFlagBits sampleCount_ = VK_SAMPLE_COUNT_2_BIT;
    int32_t fragX_ = 0;
    int32_t fragY_ = 0;
	int32_t coverageMethod_ = 0;
    int32_t startIterValue_ = 0;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkQueue presentQueue_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchainFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D swapchainExtent_{};
    std::vector<VkImage> swapchainImages_;
    std::vector<VkImageView> swapchainImageViews_;
    VkImage multisampleImage_ = VK_NULL_HANDLE;
    VkDeviceMemory multisampleImageMemory_ = VK_NULL_HANDLE;
    VkImageView multisampleImageView_ = VK_NULL_HANDLE;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> framebuffers_;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer_ = VK_NULL_HANDLE;
    VkSemaphore imageAvailable_ = VK_NULL_HANDLE;
    std::vector<VkSemaphore> renderFinished_;
    VkFence inFlight_ = VK_NULL_HANDLE;
    bool framebufferResized_ = false;

    void initWindow() {
        if (!glfwInit()) throw std::runtime_error("Failed to initialize GLFW.");
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
        window_ = glfwCreateWindow(WindowWidth, WindowHeight, "Vulkan Triangle Grid", nullptr, nullptr);
        if (!window_) {
            glfwTerminate();
            throw std::runtime_error("Failed to create the GLFW window.");
        }
        glfwSetWindowUserPointer(window_, this);
        glfwSetFramebufferSizeCallback(window_, framebufferResizeCallback);
    }

    static void framebufferResizeCallback(GLFWwindow* window, int, int) {
        auto* application = static_cast<TriangleGrid*>(glfwGetWindowUserPointer(window));
        application->framebufferResized_ = true;
    }

    void initVulkan() {
        createInstance();
        checkVk(glfwCreateWindowSurface(instance_, window_, nullptr, &surface_),
                "Creating the window surface");
        selectPhysicalDevice();
        createLogicalDevice();
        createSwapchain();
        createImageViews();
        createMultisampleColorAttachment();
        createRenderPass();
        createGraphicsPipeline();
        createFramebuffers();
        createCommandPool();
        createCommandBuffer();
        createSyncObjects();
        createRenderFinishedSemaphores();
    }

    void createInstance() {
        VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        appInfo.pApplicationName = "Vulkan Triangle Grid";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "No Engine";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_0;

        uint32_t extensionCount = 0;
        const char** extensions = glfwGetRequiredInstanceExtensions(&extensionCount);
        if (!extensions || extensionCount == 0) {
            throw std::runtime_error("GLFW did not provide the required Vulkan instance extensions.");
        }
        VkInstanceCreateInfo createInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = extensionCount;
        createInfo.ppEnabledExtensionNames = extensions;
        checkVk(vkCreateInstance(&createInfo, nullptr, &instance_), "Creating the Vulkan instance");
    }

    QueueFamilies findQueueFamilies(VkPhysicalDevice device) const {
        QueueFamilies families;
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
        std::vector<VkQueueFamilyProperties> properties(count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, properties.data());
        for (uint32_t i = 0; i < count; ++i) {
            if (properties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) families.graphics = i;
            VkBool32 supportsPresent = VK_FALSE;
            checkVk(vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface_, &supportsPresent),
                    "Checking presentation support");
            if (supportsPresent) families.present = i;
            if (families.complete()) break;
        }
        return families;
    }

    bool hasSwapchainExtension(VkPhysicalDevice device) const {
        uint32_t count = 0;
        checkVk(vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr),
                "Enumerating device extensions");
        std::vector<VkExtensionProperties> extensions(count);
        checkVk(vkEnumerateDeviceExtensionProperties(device, nullptr, &count, extensions.data()),
                "Enumerating device extensions");
        return std::any_of(extensions.begin(), extensions.end(), [](const auto& extension) {
            return std::string(extension.extensionName) == VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        });
    }

    SwapchainSupport querySwapchainSupport(VkPhysicalDevice device) const {
        SwapchainSupport support;
        checkVk(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface_, &support.capabilities),
                "Querying surface capabilities");
        uint32_t count = 0;
        checkVk(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface_, &count, nullptr),
                "Querying surface formats");
        support.formats.resize(count);
        if (count) {
            checkVk(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface_, &count,
                                                         support.formats.data()),
                    "Querying surface formats");
        }
        count = 0;
        checkVk(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface_, &count, nullptr),
                "Querying present modes");
        support.presentModes.resize(count);
        if (count) {
            checkVk(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface_, &count,
                                                              support.presentModes.data()),
                    "Querying present modes");
        }
        return support;
    }

    VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats) const {
        for (const auto& format : formats) {
            if (format.format == VK_FORMAT_B8G8R8A8_SRGB &&
                format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) return format;
        }
        return formats.front();
    }

    bool supportsRequiredSamples(VkPhysicalDevice device, VkFormat format) const {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(device, &properties);
        if ((properties.limits.framebufferColorSampleCounts & sampleCount_) == 0) return false;

        VkImageFormatProperties imageProperties{};
        const VkResult result = vkGetPhysicalDeviceImageFormatProperties(
            device, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            0, &imageProperties);
        return result == VK_SUCCESS && (imageProperties.sampleCounts & sampleCount_) != 0;
    }

    void selectPhysicalDevice() {
        uint32_t count = 0;
        checkVk(vkEnumeratePhysicalDevices(instance_, &count, nullptr),
                "Enumerating Vulkan physical devices");
        if (count == 0) throw std::runtime_error("No Vulkan-capable GPU was found.");
        std::vector<VkPhysicalDevice> devices(count);
        checkVk(vkEnumeratePhysicalDevices(instance_, &count, devices.data()),
                "Enumerating Vulkan physical devices");

        bool foundCompatibleDevice = false;
        for (VkPhysicalDevice candidate : devices) {
            if (!findQueueFamilies(candidate).complete() || !hasSwapchainExtension(candidate)) continue;
            const SwapchainSupport support = querySwapchainSupport(candidate);
            if (support.formats.empty() || support.presentModes.empty()) continue;
            foundCompatibleDevice = true;
            if (supportsRequiredSamples(candidate, chooseSurfaceFormat(support.formats).format)) {
                physicalDevice_ = candidate;
                return;
            }
        }
        if (foundCompatibleDevice) {
            throw std::runtime_error(
                std::to_string(static_cast<uint32_t>(sampleCount_)) +
                "x multisampling is unavailable: no compatible Vulkan device supports the "
                "requested sample count for the swapchain color format.");
        }
        throw std::runtime_error(
            "No Vulkan device supports the required graphics, presentation, and swapchain features.");
    }

    void createLogicalDevice() {
        const QueueFamilies families = findQueueFamilies(physicalDevice_);
        const std::set<uint32_t> uniqueFamilies = {*families.graphics, *families.present};
        const float priority = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> queueInfos;
        for (uint32_t family : uniqueFamilies) {
            VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            queueInfo.queueFamilyIndex = family;
            queueInfo.queueCount = 1;
            queueInfo.pQueuePriorities = &priority;
            queueInfos.push_back(queueInfo);
        }
        const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkPhysicalDeviceFeatures features{};
        VkDeviceCreateInfo createInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size());
        createInfo.pQueueCreateInfos = queueInfos.data();
        createInfo.pEnabledFeatures = &features;
        createInfo.enabledExtensionCount = 1;
        createInfo.ppEnabledExtensionNames = extensions;
        checkVk(vkCreateDevice(physicalDevice_, &createInfo, nullptr, &device_),
                "Creating the logical device");
        vkGetDeviceQueue(device_, *families.graphics, 0, &graphicsQueue_);
        vkGetDeviceQueue(device_, *families.present, 0, &presentQueue_);
    }

    void createSwapchain() {
        const SwapchainSupport support = querySwapchainSupport(physicalDevice_);
        const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(support.formats);
        uint32_t imageCount = support.capabilities.minImageCount + 1;
        if (support.capabilities.maxImageCount &&
            imageCount > support.capabilities.maxImageCount) imageCount = support.capabilities.maxImageCount;

        VkExtent2D extent = support.capabilities.currentExtent;
        if (extent.width == UINT32_MAX) {
            int width = 0, height = 0;
            glfwGetFramebufferSize(window_, &width, &height);
            extent.width = std::clamp(static_cast<uint32_t>(width),
                                      support.capabilities.minImageExtent.width,
                                      support.capabilities.maxImageExtent.width);
            extent.height = std::clamp(static_cast<uint32_t>(height),
                                       support.capabilities.minImageExtent.height,
                                       support.capabilities.maxImageExtent.height);
        }

        const QueueFamilies families = findQueueFamilies(physicalDevice_);
        const uint32_t indices[] = {*families.graphics, *families.present};
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface_;
        info.minImageCount = imageCount;
        info.imageFormat = surfaceFormat.format;
        info.imageColorSpace = surfaceFormat.colorSpace;
        info.imageExtent = extent;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (families.graphics != families.present) {
            info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            info.queueFamilyIndexCount = 2;
            info.pQueueFamilyIndices = indices;
        } else {
            info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }
        info.preTransform = support.capabilities.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        info.clipped = VK_TRUE;
        checkVk(vkCreateSwapchainKHR(device_, &info, nullptr, &swapchain_), "Creating the swapchain");

        checkVk(vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount, nullptr),
                "Getting swapchain images");
        swapchainImages_.resize(imageCount);
        checkVk(vkGetSwapchainImagesKHR(device_, swapchain_, &imageCount, swapchainImages_.data()),
                "Getting swapchain images");
        swapchainFormat_ = surfaceFormat.format;
        swapchainExtent_ = extent;
    }

    VkImageView createImageView(VkImage image, VkFormat format) const {
        VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image = image;
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = format;
        info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        info.subresourceRange.levelCount = 1;
        info.subresourceRange.layerCount = 1;
        VkImageView view = VK_NULL_HANDLE;
        checkVk(vkCreateImageView(device_, &info, nullptr, &view), "Creating an image view");
        return view;
    }

    void createImageViews() {
        for (VkImage image : swapchainImages_) {
            swapchainImageViews_.push_back(createImageView(image, swapchainFormat_));
        }
    }

    uint32_t findMemoryType(uint32_t filter, VkMemoryPropertyFlags properties) const {
        VkPhysicalDeviceMemoryProperties memory{};
        vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memory);
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
            if ((filter & (1u << i)) &&
                (memory.memoryTypes[i].propertyFlags & properties) == properties) return i;
        }
        throw std::runtime_error("Failed to find compatible Vulkan memory for the multisample image.");
    }

    void createMultisampleColorAttachment() {
        if (sampleCount_ == VK_SAMPLE_COUNT_1_BIT) return;

        VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image.imageType = VK_IMAGE_TYPE_2D;
        image.extent = {swapchainExtent_.width, swapchainExtent_.height, 1};
        image.mipLevels = 1;
        image.arrayLayers = 1;
        image.format = swapchainFormat_;
        image.tiling = VK_IMAGE_TILING_OPTIMAL;
        image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        image.usage = VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        image.samples = sampleCount_;
        image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        checkVk(vkCreateImage(device_, &image, nullptr, &multisampleImage_),
                "Creating the 2x multisampled color image");
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device_, multisampleImage_, &requirements);
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = findMemoryType(requirements.memoryTypeBits,
                                                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        checkVk(vkAllocateMemory(device_, &allocation, nullptr, &multisampleImageMemory_),
                "Allocating multisampled color image memory");
        checkVk(vkBindImageMemory(device_, multisampleImage_, multisampleImageMemory_, 0),
                "Binding multisampled color image memory");
        multisampleImageView_ = createImageView(multisampleImage_, swapchainFormat_);
    }

    void createRenderPass() {
        VkAttachmentDescription color{};
        color.format = swapchainFormat_;
        color.samples = sampleCount_;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = sampleCount_ == VK_SAMPLE_COUNT_1_BIT
                            ? VK_ATTACHMENT_STORE_OP_STORE
                            : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = sampleCount_ == VK_SAMPLE_COUNT_1_BIT
                                ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
                                : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        std::vector<VkAttachmentDescription> attachments{color};
        VkAttachmentDescription resolve{};
        if (sampleCount_ != VK_SAMPLE_COUNT_1_BIT) {
            resolve.format = swapchainFormat_;
            resolve.samples = VK_SAMPLE_COUNT_1_BIT;
            resolve.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            resolve.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            resolve.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            resolve.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            resolve.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            resolve.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            attachments.push_back(resolve);
        }

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference resolveRef{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
        subpass.pResolveAttachments = sampleCount_ == VK_SAMPLE_COUNT_1_BIT ? nullptr : &resolveRef;
        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        info.attachmentCount = static_cast<uint32_t>(attachments.size());
        info.pAttachments = attachments.data();
        info.subpassCount = 1;
        info.pSubpasses = &subpass;
        info.dependencyCount = 1;
        info.pDependencies = &dependency;
        checkVk(vkCreateRenderPass(device_, &info, nullptr, &renderPass_), "Creating the render pass");
    }

    std::vector<char> readFile(const std::string& path) const {
        std::ifstream file(path, std::ios::ate | std::ios::binary);
        if (!file) throw std::runtime_error("Failed to open shader file: " + path);
        const auto size = static_cast<size_t>(file.tellg());
        std::vector<char> data(size);
        file.seekg(0);
        file.read(data.data(), static_cast<std::streamsize>(size));
        if (!file) throw std::runtime_error("Failed to read shader file: " + path);
        return data;
    }

    VkShaderModule createShaderModule(const std::vector<char>& code) const {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code.size();
        info.pCode = reinterpret_cast<const uint32_t*>(code.data());
        VkShaderModule module = VK_NULL_HANDLE;
        checkVk(vkCreateShaderModule(device_, &info, nullptr, &module), "Creating a shader module");
        return module;
    }

    void createGraphicsPipeline() {
        const auto vertexCode = readFile(std::string(SHADER_DIR) + "/triangle.vert.spv");
        const auto fragmentCode = readFile(std::string(SHADER_DIR) + "/triangle.frag.spv");
        const VkShaderModule vertex = createShaderModule(vertexCode);
        const VkShaderModule fragment = createShaderModule(fragmentCode);

        VkPipelineShaderStageCreateInfo vertexStage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        vertexStage.stage = VK_SHADER_STAGE_VERTEX_BIT;
        vertexStage.module = vertex;
        vertexStage.pName = "main";
        VkPipelineShaderStageCreateInfo fragmentStage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        fragmentStage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        fragmentStage.module = fragment;
        fragmentStage.pName = "main";
        const VkPipelineShaderStageCreateInfo stages[] = {vertexStage, fragmentStage};

        VkPipelineVertexInputStateCreateInfo vertexInput{
            VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{0, 0, static_cast<float>(swapchainExtent_.width),
                            static_cast<float>(swapchainExtent_.height), 0, 1};
        VkRect2D scissor{{0, 0}, swapchainExtent_};
        VkPipelineViewportStateCreateInfo viewportState{
            VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewportState.viewportCount = 1;
        viewportState.pViewports = &viewport;
        viewportState.scissorCount = 1;
        viewportState.pScissors = &scissor;
        VkPipelineRasterizationStateCreateInfo rasterizer{
            VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1;
        rasterizer.cullMode = VK_CULL_MODE_NONE;
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        VkPipelineMultisampleStateCreateInfo multisampling{
            VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisampling.rasterizationSamples = sampleCount_;
        VkPipelineColorBlendAttachmentState blendAttachment{};
        blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blending{
            VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blending.attachmentCount = 1;
        blending.pAttachments = &blendAttachment;
        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        VkPushConstantRange fragmentParametersRange{};
        fragmentParametersRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        fragmentParametersRange.offset = 0;
        fragmentParametersRange.size = sizeof(FragmentParameters);
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &fragmentParametersRange;
        checkVk(vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &pipelineLayout_),
                "Creating the pipeline layout");
        VkGraphicsPipelineCreateInfo pipelineInfo{
            VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = stages;
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &assembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pColorBlendState = &blending;
        pipelineInfo.layout = pipelineLayout_;
        pipelineInfo.renderPass = renderPass_;
        VkResult result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1,
                                                    &pipelineInfo, nullptr, &graphicsPipeline_);
        vkDestroyShaderModule(device_, fragment, nullptr);
        vkDestroyShaderModule(device_, vertex, nullptr);
        checkVk(result, "Creating the graphics pipeline");
    }

    void createFramebuffers() {
        for (VkImageView swapchainView : swapchainImageViews_) {
            std::vector<VkImageView> attachments;
            if (sampleCount_ == VK_SAMPLE_COUNT_1_BIT) {
                attachments.push_back(swapchainView);
            } else {
                attachments = {multisampleImageView_, swapchainView};
            }
            VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            info.renderPass = renderPass_;
            info.attachmentCount = static_cast<uint32_t>(attachments.size());
            info.pAttachments = attachments.data();
            info.width = swapchainExtent_.width;
            info.height = swapchainExtent_.height;
            info.layers = 1;
            VkFramebuffer framebuffer = VK_NULL_HANDLE;
            checkVk(vkCreateFramebuffer(device_, &info, nullptr, &framebuffer),
                    "Creating a framebuffer");
            framebuffers_.push_back(framebuffer);
        }
    }

    void createCommandPool() {
        const QueueFamilies families = findQueueFamilies(physicalDevice_);
        VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        info.queueFamilyIndex = *families.graphics;
        checkVk(vkCreateCommandPool(device_, &info, nullptr, &commandPool_), "Creating command pool");
    }

    void createCommandBuffer() {
        VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        info.commandPool = commandPool_;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        info.commandBufferCount = 1;
        checkVk(vkAllocateCommandBuffers(device_, &info, &commandBuffer_),
                "Allocating a command buffer");
    }

    void createSyncObjects() {
        VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        checkVk(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &imageAvailable_),
                "Creating image-available semaphore");
        checkVk(vkCreateFence(device_, &fenceInfo, nullptr, &inFlight_), "Creating frame fence");
    }

    void createRenderFinishedSemaphores() {
        VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        renderFinished_.resize(swapchainImages_.size(), VK_NULL_HANDLE);
        for (VkSemaphore& semaphore : renderFinished_) {
            checkVk(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore),
                    "Creating render-finished semaphore");
        }
    }

    void recordCommandBuffer(uint32_t imageIndex) {
        checkVk(vkResetCommandBuffer(commandBuffer_, 0), "Resetting the command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        checkVk(vkBeginCommandBuffer(commandBuffer_, &begin), "Beginning the command buffer");
        VkClearValue clear{};
        clear.color = {{0.035f, 0.045f, 0.065f, 1.0f}};
        VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        render.renderPass = renderPass_;
        render.framebuffer = framebuffers_[imageIndex];
        render.renderArea = {{0, 0}, swapchainExtent_};
        render.clearValueCount = 1;
        render.pClearValues = &clear;
        vkCmdBeginRenderPass(commandBuffer_, &render, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(commandBuffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline_);
        const FragmentParameters parameters{
            static_cast<uint32_t>(sampleCount_), fragX_, fragY_, coverageMethod_, startIterValue_
        };
        vkCmdPushConstants(commandBuffer_, pipelineLayout_, VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(parameters), &parameters);
        vkCmdDraw(commandBuffer_, 3, TriangleCount, 0, 0);
        vkCmdEndRenderPass(commandBuffer_);
        checkVk(vkEndCommandBuffer(commandBuffer_), "Ending the command buffer");
    }

    void drawFrame() {
        checkVk(vkWaitForFences(device_, 1, &inFlight_, VK_TRUE, UINT64_MAX),
                "Waiting for the previous frame");
        uint32_t imageIndex = 0;
        const VkResult acquire = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX,
                                                        imageAvailable_, VK_NULL_HANDLE, &imageIndex);
        if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
            recreateSwapchain();
            return;
        }
        if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) {
            checkVk(acquire, "Acquiring a swapchain image");
        }

        checkVk(vkResetFences(device_, 1, &inFlight_), "Resetting the frame fence");
        recordCommandBuffer(imageIndex);
        const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &imageAvailable_;
        submit.pWaitDstStageMask = &waitStage;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &commandBuffer_;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &renderFinished_[imageIndex];
        checkVk(vkQueueSubmit(graphicsQueue_, 1, &submit, inFlight_), "Submitting the draw command");

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &renderFinished_[imageIndex];
        present.swapchainCount = 1;
        present.pSwapchains = &swapchain_;
        present.pImageIndices = &imageIndex;
        const VkResult result = vkQueuePresentKHR(presentQueue_, &present);
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR &&
            result != VK_ERROR_OUT_OF_DATE_KHR) checkVk(result, "Presenting the swapchain image");
        if (framebufferResized_ || acquire == VK_SUBOPTIMAL_KHR ||
            result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR) {
            recreateSwapchain();
        }
    }

    void recreateSwapchain() {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_, &width, &height);
        while ((width == 0 || height == 0) && !glfwWindowShouldClose(window_)) {
            glfwWaitEvents();
            glfwGetFramebufferSize(window_, &width, &height);
        }
        if (glfwWindowShouldClose(window_)) return;

        checkVk(vkDeviceWaitIdle(device_), "Waiting before recreating the swapchain");
        checkVk(vkResetCommandBuffer(commandBuffer_, 0), "Resetting the command buffer for resize");
        destroySwapchainResources();
        createSwapchain();
        createImageViews();
        createMultisampleColorAttachment();
        createRenderPass();
        createGraphicsPipeline();
        createFramebuffers();
        createRenderFinishedSemaphores();
        framebufferResized_ = false;
    }

    void destroySwapchainResources() {
        for (VkFramebuffer framebuffer : framebuffers_) {
            vkDestroyFramebuffer(device_, framebuffer, nullptr);
        }
        framebuffers_.clear();
        if (graphicsPipeline_ != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, graphicsPipeline_, nullptr);
            graphicsPipeline_ = VK_NULL_HANDLE;
        }
        if (pipelineLayout_ != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
            pipelineLayout_ = VK_NULL_HANDLE;
        }
        if (renderPass_ != VK_NULL_HANDLE) {
            vkDestroyRenderPass(device_, renderPass_, nullptr);
            renderPass_ = VK_NULL_HANDLE;
        }
        if (multisampleImageView_ != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, multisampleImageView_, nullptr);
            multisampleImageView_ = VK_NULL_HANDLE;
        }
        if (multisampleImage_ != VK_NULL_HANDLE) {
            vkDestroyImage(device_, multisampleImage_, nullptr);
            multisampleImage_ = VK_NULL_HANDLE;
        }
        if (multisampleImageMemory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device_, multisampleImageMemory_, nullptr);
            multisampleImageMemory_ = VK_NULL_HANDLE;
        }
        for (VkImageView view : swapchainImageViews_) {
            vkDestroyImageView(device_, view, nullptr);
        }
        swapchainImageViews_.clear();
        swapchainImages_.clear();
        if (swapchain_ != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device_, swapchain_, nullptr);
            swapchain_ = VK_NULL_HANDLE;
        }
        for (VkSemaphore semaphore : renderFinished_) {
            if (semaphore != VK_NULL_HANDLE) vkDestroySemaphore(device_, semaphore, nullptr);
        }
        renderFinished_.clear();
    }

    void mainLoop() {
        while (!glfwWindowShouldClose(window_)) {
            glfwPollEvents();
            drawFrame();
        }
        checkVk(vkDeviceWaitIdle(device_), "Waiting for the Vulkan device to idle");
    }

    void cleanupVulkan() {
        if (device_ != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(device_);
            if (inFlight_ != VK_NULL_HANDLE) vkDestroyFence(device_, inFlight_, nullptr);
            if (imageAvailable_ != VK_NULL_HANDLE) vkDestroySemaphore(device_, imageAvailable_, nullptr);
            if (commandPool_ != VK_NULL_HANDLE) vkDestroyCommandPool(device_, commandPool_, nullptr);
            destroySwapchainResources();
            vkDestroyDevice(device_, nullptr);
            device_ = VK_NULL_HANDLE;
        }
        if (surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(instance_, surface_, nullptr);
            surface_ = VK_NULL_HANDLE;
        }
        if (instance_ != VK_NULL_HANDLE) {
            vkDestroyInstance(instance_, nullptr);
            instance_ = VK_NULL_HANDLE;
        }
    }
};

} // namespace

int main() {
    try {
        TriangleGrid application;
        application.run();
    } catch (const std::exception& error) {
        std::cerr << "Vulkan Triangle Grid error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
