#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#define TAG "VulkanRenderer"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

namespace {
void vkcheck(VkResult r, const char* name) {
    if (r != VK_SUCCESS) throw std::runtime_error(std::string(name) + " failed: " + std::to_string((int)r));
}

struct Vertex { float p[3], n[3]; };
struct Push { float mvp[16], model[16]; };
static_assert(sizeof(Push) == 128);

void mul(const float* a, const float* b, float* o) {
    float t[16]{};
    for (int c=0;c<4;c++) for (int r=0;r<4;r++) for (int k=0;k<4;k++)
        t[c*4+r] += a[k*4+r] * b[c*4+k];
    std::memcpy(o,t,sizeof(t));
}
void matrices(float time, float aspect, Push& p) {
    float cy=std::cos(time*.62f), sy=std::sin(time*.62f);
    float cx=std::cos(time*.31f), sx=std::sin(time*.31f);
    const float ry[16]={cy,0,-sy,0, 0,1,0,0, sy,0,cy,0, 0,0,0,1};
    const float rx[16]={1,0,0,0, 0,cx,sx,0, 0,-sx,cx,0, 0,0,0,1};
    mul(ry,rx,p.model);
    float view[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,-5.2f,1};
    float projection[16]{};
    const float nearZ=.1f, farZ=100.f;
    const float f=1.f/std::tan(22.5f*.01745329252f);
    projection[0]=f/std::max(aspect,.01f);
    projection[5]=-f;
    projection[10]=farZ/(nearZ-farZ);
    projection[11]=-1.f;
    projection[14]=(farZ*nearZ)/(nearZ-farZ);
    float vm[16];
    mul(view,p.model,vm);
    mul(projection,vm,p.mvp);
}

std::vector<Vertex> cube() {
    std::vector<Vertex> out;
    out.reserve(36);
    auto face=[&](std::array<float,3> a, std::array<float,3> b,
                  std::array<float,3> c, std::array<float,3> d,
                  std::array<float,3> n) {
        const std::array<std::array<float,3>,6> pts={a,b,c,a,c,d};
        for (const auto& p:pts) {
            Vertex v{};
            std::copy(p.begin(),p.end(),v.p);
            std::copy(n.begin(),n.end(),v.n);
            out.push_back(v);
        }
    };
    face({-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1},{0,0,1});
    face({1,-1,-1},{-1,-1,-1},{-1,1,-1},{1,1,-1},{0,0,-1});
    face({1,-1,1},{1,-1,-1},{1,1,-1},{1,1,1},{1,0,0});
    face({-1,-1,-1},{-1,-1,1},{-1,1,1},{-1,1,-1},{-1,0,0});
    face({-1,1,1},{1,1,1},{1,1,-1},{-1,1,-1},{0,1,0});
    face({-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1},{0,-1,0});
    return out;
}

std::vector<uint32_t> shader(AAssetManager* manager, const char* file) {
    AAsset* asset=AAssetManager_open(manager,file,AASSET_MODE_BUFFER);
    if (!asset) throw std::runtime_error(std::string("Missing shader: ")+file);
    const off_t len=AAsset_getLength(asset);
    if (len<=0 || len%4) { AAsset_close(asset); throw std::runtime_error("Invalid SPIR-V length"); }
    std::vector<uint32_t> code((size_t)len/4);
    int got=AAsset_read(asset,code.data(),(size_t)len);
    AAsset_close(asset);
    if (got!=len) throw std::runtime_error("Could not read SPIR-V asset");
    return code;
}

class Renderer {
public:
    Renderer(ANativeWindow* w,AAssetManager* a):window(w),assets(a){}
    ~Renderer(){ stop(); cleanup(); if(window) ANativeWindow_release(window); }

    std::string init() {
        instanceSurface();
        chooseDevice();
        createDevice();
        makeSwapchain();
        makeCommandPool();
        makeVertexBuffer();
        makeSync();
        return "VULKAN ACTIVE\n"+deviceName+"\nAPI "+std::to_string(VK_VERSION_MAJOR(apiVersion))+"."
            +std::to_string(VK_VERSION_MINOR(apiVersion))+" · "+std::to_string(extent.width)
            +" × "+std::to_string(extent.height);
    }
    void start() { running=true; worker=std::thread([this]{loop();}); }
    void resize(){ resizePending=true; }
    void stop() {
        running=false;
        if(worker.joinable()) worker.join();
        if(device) vkDeviceWaitIdle(device);
    }

private:
    ANativeWindow* window=nullptr;
    AAssetManager* assets=nullptr;
    std::atomic<bool> running{false},resizePending{false};
    std::thread worker;
    VkInstance instance=VK_NULL_HANDLE;
    VkSurfaceKHR surface=VK_NULL_HANDLE;
    VkPhysicalDevice gpu=VK_NULL_HANDLE;
    VkDevice device=VK_NULL_HANDLE;
    VkQueue queue=VK_NULL_HANDLE;
    uint32_t queueFamily=0,apiVersion=VK_API_VERSION_1_0;
    std::string deviceName;

    VkSwapchainKHR swapchain=VK_NULL_HANDLE;
    VkFormat colorFormat=VK_FORMAT_UNDEFINED,depthFormat=VK_FORMAT_D32_SFLOAT;
    VkExtent2D extent{};
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> framebuffers;
    VkImage depthImage=VK_NULL_HANDLE;
    VkDeviceMemory depthMemory=VK_NULL_HANDLE;
    VkImageView depthView=VK_NULL_HANDLE;
    VkRenderPass renderPass=VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout=VK_NULL_HANDLE;
    VkPipeline pipeline=VK_NULL_HANDLE;

    VkCommandPool commandPool=VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer=VK_NULL_HANDLE;
    VkBuffer vertexBuffer=VK_NULL_HANDLE;
    VkDeviceMemory vertexMemory=VK_NULL_HANDLE;
    uint32_t vertexCount=0;
    VkSemaphore acquired=VK_NULL_HANDLE,rendered=VK_NULL_HANDLE;
    VkFence fence=VK_NULL_HANDLE;
    std::chrono::steady_clock::time_point startTime=std::chrono::steady_clock::now();

    uint32_t memoryType(uint32_t bits,VkMemoryPropertyFlags flags) {
        VkPhysicalDeviceMemoryProperties p{};
        vkGetPhysicalDeviceMemoryProperties(gpu,&p);
        for(uint32_t i=0;i<p.memoryTypeCount;i++)
            if((bits&(1u<<i)) && (p.memoryTypes[i].propertyFlags&flags)==flags) return i;
        throw std::runtime_error("No compatible Vulkan memory type");
    }

    void instanceSurface() {
        const char* exts[]={VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="Vulkan Renderer Host";
        app.applicationVersion=VK_MAKE_VERSION(0,2,0);
        app.pEngineName="Independent Vulkan PBR renderer";
        app.engineVersion=VK_MAKE_VERSION(0,1,0);
        app.apiVersion=VK_API_VERSION_1_0;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo=&app; ci.enabledExtensionCount=2; ci.ppEnabledExtensionNames=exts;
        vkcheck(vkCreateInstance(&ci,nullptr,&instance),"vkCreateInstance");
        auto createSurface=(PFN_vkCreateAndroidSurfaceKHR)vkGetInstanceProcAddr(instance,"vkCreateAndroidSurfaceKHR");
        if(!createSurface) throw std::runtime_error("VK_KHR_android_surface unavailable");
        VkAndroidSurfaceCreateInfoKHR si{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
        si.window=window;
        vkcheck(createSurface(instance,&si,nullptr,&surface),"vkCreateAndroidSurfaceKHR");
    }

    bool swapchainExtension(VkPhysicalDevice d) {
        uint32_t n=0; vkEnumerateDeviceExtensionProperties(d,nullptr,&n,nullptr);
        std::vector<VkExtensionProperties> e(n);
        vkEnumerateDeviceExtensionProperties(d,nullptr,&n,e.data());
        return std::any_of(e.begin(),e.end(),[](const auto& x){
            return std::strcmp(x.extensionName,VK_KHR_SWAPCHAIN_EXTENSION_NAME)==0;
        });
    }

    void chooseDevice() {
        uint32_t n=0;
        vkcheck(vkEnumeratePhysicalDevices(instance,&n,nullptr),"vkEnumeratePhysicalDevices");
        if(!n) throw std::runtime_error("No Vulkan GPU found");
        std::vector<VkPhysicalDevice> list(n);
        vkcheck(vkEnumeratePhysicalDevices(instance,&n,list.data()),"vkEnumeratePhysicalDevices");
        for(auto d:list) {
            if(!swapchainExtension(d)) continue;
            uint32_t qn=0; vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,nullptr);
            std::vector<VkQueueFamilyProperties> qs(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,qs.data());
            for(uint32_t i=0;i<qn;i++) {
                VkBool32 present=VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(d,i,surface,&present);
                if((qs[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)&&present) {
                    gpu=d; queueFamily=i;
                    VkPhysicalDeviceProperties p{}; vkGetPhysicalDeviceProperties(d,&p);
                    deviceName=p.deviceName; apiVersion=p.apiVersion;
                    return;
                }
            }
        }
        throw std::runtime_error("No graphics/present queue with VK_KHR_swapchain");
    }

    void createDevice() {
        float priority=1.f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex=queueFamily; qi.queueCount=1; qi.pQueuePriorities=&priority;
        const char* exts[]={VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkPhysicalDeviceFeatures features{};
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount=1; ci.pQueueCreateInfos=&qi;
        ci.enabledExtensionCount=1; ci.ppEnabledExtensionNames=exts; ci.pEnabledFeatures=&features;
        vkcheck(vkCreateDevice(gpu,&ci,nullptr,&device),"vkCreateDevice");
        vkGetDeviceQueue(device,queueFamily,0,&queue);
    }

    VkCompositeAlphaFlagBitsKHR alphaMode(VkCompositeAlphaFlagsKHR supported) {
        const VkCompositeAlphaFlagBitsKHR choices[]={VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR};
        for(auto v:choices) if(supported&v) return v;
        return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    }

    void createSwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        vkcheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu,surface,&caps),"surface capabilities");
        uint32_t n=0;
        vkcheck(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&n,nullptr),"surface formats");
        if(!n) throw std::runtime_error("Surface exposes no swapchain formats");
        std::vector<VkSurfaceFormatKHR> formats(n);
        vkcheck(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&n,formats.data()),"surface formats");
        VkSurfaceFormatKHR chosen=formats[0];
        for(auto f:formats) if(f.format==VK_FORMAT_B8G8R8A8_UNORM
                && f.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR){chosen=f;break;}
        colorFormat=chosen.format;
        if(caps.currentExtent.width!=UINT32_MAX) extent=caps.currentExtent;
        else {
            uint32_t w=(uint32_t)std::max(1,ANativeWindow_getWidth(window));
            uint32_t h=(uint32_t)std::max(1,ANativeWindow_getHeight(window));
            extent.width=std::clamp(w,caps.minImageExtent.width,caps.maxImageExtent.width);
            extent.height=std::clamp(h,caps.minImageExtent.height,caps.maxImageExtent.height);
        }
        uint32_t count=std::max(caps.minImageCount+1,2u);
        if(caps.maxImageCount) count=std::min(count,caps.maxImageCount);
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface=surface; ci.minImageCount=count; ci.imageFormat=chosen.format;
        ci.imageColorSpace=chosen.colorSpace; ci.imageExtent=extent;
        ci.imageArrayLayers=1; ci.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        ci.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE; ci.preTransform=caps.currentTransform;
        ci.compositeAlpha=alphaMode(caps.supportedCompositeAlpha);
        ci.presentMode=VK_PRESENT_MODE_FIFO_KHR; ci.clipped=VK_TRUE;
        vkcheck(vkCreateSwapchainKHR(device,&ci,nullptr,&swapchain),"vkCreateSwapchainKHR");
        uint32_t actual=0;
        vkcheck(vkGetSwapchainImagesKHR(device,swapchain,&actual,nullptr),"swapchain images");
        images.resize(actual);
        vkcheck(vkGetSwapchainImagesKHR(device,swapchain,&actual,images.data()),"swapchain images");
    }

    void imageView(VkImage image,VkFormat format,VkImageAspectFlags aspect,VkImageView* result) {
        VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        ci.image=image; ci.viewType=VK_IMAGE_VIEW_TYPE_2D; ci.format=format;
        ci.subresourceRange.aspectMask=aspect; ci.subresourceRange.levelCount=1;
        ci.subresourceRange.layerCount=1;
        vkcheck(vkCreateImageView(device,&ci,nullptr,result),"vkCreateImageView");
    }

    void createDepth() {
        const VkFormat candidates[]={VK_FORMAT_D32_SFLOAT,VK_FORMAT_D24_UNORM_S8_UINT,VK_FORMAT_D16_UNORM};
        bool found=false;
        for(auto f:candidates) {
            VkFormatProperties p{}; vkGetPhysicalDeviceFormatProperties(gpu,f,&p);
            if(p.optimalTilingFeatures&VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
                depthFormat=f; found=true; break;
            }
        }
        if(!found) throw std::runtime_error("No supported depth-buffer format");
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D; ci.extent={extent.width,extent.height,1};
        ci.mipLevels=1; ci.arrayLayers=1; ci.format=depthFormat;
        ci.tiling=VK_IMAGE_TILING_OPTIMAL; ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        ci.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        vkcheck(vkCreateImage(device,&ci,nullptr,&depthImage),"depth image");
        VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device,depthImage,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size; ai.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkcheck(vkAllocateMemory(device,&ai,nullptr,&depthMemory),"depth memory");
        vkcheck(vkBindImageMemory(device,depthImage,depthMemory,0),"bind depth memory");
        VkImageAspectFlags aspect=VK_IMAGE_ASPECT_DEPTH_BIT;
        if(depthFormat==VK_FORMAT_D24_UNORM_S8_UINT) aspect|=VK_IMAGE_ASPECT_STENCIL_BIT;
        imageView(depthImage,depthFormat,aspect,&depthView);
    }

    void createRenderPass() {
        VkAttachmentDescription at[2]{};
        at[0].format=colorFormat; at[0].samples=VK_SAMPLE_COUNT_1_BIT;
        at[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; at[0].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        at[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[0].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED; at[0].finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        at[1].format=depthFormat; at[1].samples=VK_SAMPLE_COUNT_1_BIT;
        at[1].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; at[1].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[1].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        at[1].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        at[1].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        at[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference color{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depth{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{}; sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount=1; sub.pColorAttachments=&color; sub.pDepthStencilAttachment=&depth;
        VkSubpassDependency dep{}; dep.srcSubpass=VK_SUBPASS_EXTERNAL; dep.dstSubpass=0;
        dep.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstStageMask=dep.srcStageMask;
        dep.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ci.attachmentCount=2; ci.pAttachments=at; ci.subpassCount=1; ci.pSubpasses=&sub;
        ci.dependencyCount=1; ci.pDependencies=&dep;
        vkcheck(vkCreateRenderPass(device,&ci,nullptr,&renderPass),"vkCreateRenderPass");
    }

    VkShaderModule shaderModule(const char* name) {
        auto code=shader(assets,name);
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize=code.size()*sizeof(uint32_t); ci.pCode=code.data();
        VkShaderModule module=VK_NULL_HANDLE;
        vkcheck(vkCreateShaderModule(device,&ci,nullptr,&module),"vkCreateShaderModule");
        return module;
    }

    void createPipeline() {
        VkShaderModule vs=shaderModule("vulkan/cube.vert.spv");
        VkShaderModule fs=VK_NULL_HANDLE;
        try { fs=shaderModule("vulkan/cube.frag.spv"); }
        catch(...) { vkDestroyShaderModule(device,vs,nullptr); throw; }
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT; stages[0].module=vs; stages[0].pName="main";
        stages[1]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module=fs; stages[1].pName="main";

        VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attr[2]={
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,p)},
            {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,n)}
        };
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount=1; vi.pVertexBindingDescriptions=&binding;
        vi.vertexAttributeDescriptionCount=2; vi.pVertexAttributeDescriptions=attr;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount=1; vp.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode=VK_POLYGON_MODE_FILL; rs.cullMode=VK_CULL_MODE_NONE;
        rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth=1.f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=VK_TRUE; ds.depthWriteEnable=VK_TRUE; ds.depthCompareOp=VK_COMPARE_OP_LESS;
        ds.minDepthBounds=0.f; ds.maxDepthBounds=1.f;
        VkPipelineColorBlendAttachmentState blend{}; blend.colorWriteMask=0xF;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1; cb.pAttachments=&blend;
        const VkDynamicState dynStates[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount=2; dyn.pDynamicStates=dynStates;
        VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};
        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.pushConstantRangeCount=1; layout.pPushConstantRanges=&push;
        vkcheck(vkCreatePipelineLayout(device,&layout,nullptr,&pipelineLayout),"pipeline layout");
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount=2; ci.pStages=stages; ci.pVertexInputState=&vi; ci.pInputAssemblyState=&ia;
        ci.pViewportState=&vp; ci.pRasterizationState=&rs; ci.pMultisampleState=&ms;
        ci.pDepthStencilState=&ds; ci.pColorBlendState=&cb; ci.pDynamicState=&dyn;
        ci.layout=pipelineLayout; ci.renderPass=renderPass; ci.subpass=0;
        VkResult result=vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline);
        vkDestroyShaderModule(device,vs,nullptr); vkDestroyShaderModule(device,fs,nullptr);
        vkcheck(result,"vkCreateGraphicsPipelines");
    }

    void createFramebuffers() {
        framebuffers.resize(views.size());
        for(size_t i=0;i<views.size();i++) {
            VkImageView at[]={views[i],depthView};
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            ci.renderPass=renderPass; ci.attachmentCount=2; ci.pAttachments=at;
            ci.width=extent.width; ci.height=extent.height; ci.layers=1;
            vkcheck(vkCreateFramebuffer(device,&ci,nullptr,&framebuffers[i]),"vkCreateFramebuffer");
        }
    }

    void makeSwapchain() {
        createSwapchain();
        views.resize(images.size());
        for(size_t i=0;i<images.size();i++) imageView(images[i],colorFormat,VK_IMAGE_ASPECT_COLOR_BIT,&views[i]);
        createDepth(); createRenderPass(); createPipeline(); createFramebuffers();
    }

    void destroySwapchain() {
        for(auto f:framebuffers) if(f) vkDestroyFramebuffer(device,f,nullptr);
        framebuffers.clear();
        if(pipeline) vkDestroyPipeline(device,pipeline,nullptr); pipeline=VK_NULL_HANDLE;
        if(pipelineLayout) vkDestroyPipelineLayout(device,pipelineLayout,nullptr); pipelineLayout=VK_NULL_HANDLE;
        if(renderPass) vkDestroyRenderPass(device,renderPass,nullptr); renderPass=VK_NULL_HANDLE;
        if(depthView) vkDestroyImageView(device,depthView,nullptr); depthView=VK_NULL_HANDLE;
        if(depthImage) vkDestroyImage(device,depthImage,nullptr); depthImage=VK_NULL_HANDLE;
        if(depthMemory) vkFreeMemory(device,depthMemory,nullptr); depthMemory=VK_NULL_HANDLE;
        for(auto v:views) if(v) vkDestroyImageView(device,v,nullptr);
        views.clear(); images.clear();
        if(swapchain) vkDestroySwapchainKHR(device,swapchain,nullptr); swapchain=VK_NULL_HANDLE;
    }

    void makeCommandPool() {
        VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        ci.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; ci.queueFamilyIndex=queueFamily;
        vkcheck(vkCreateCommandPool(device,&ci,nullptr,&commandPool),"command pool");
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool=commandPool; ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount=1;
        vkcheck(vkAllocateCommandBuffers(device,&ai,&commandBuffer),"allocate command buffer");
    }

    void makeVertexBuffer() {
        auto vertices=cube(); vertexCount=(uint32_t)vertices.size();
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=vertices.size()*sizeof(Vertex); bi.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        vkcheck(vkCreateBuffer(device,&bi,nullptr,&vertexBuffer),"vertex buffer");
        VkMemoryRequirements req{}; vkGetBufferMemoryRequirements(device,vertexBuffer,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        ai.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkcheck(vkAllocateMemory(device,&ai,nullptr,&vertexMemory),"vertex memory");
        vkcheck(vkBindBufferMemory(device,vertexBuffer,vertexMemory,0),"bind vertex memory");
        void* data=nullptr;
        vkcheck(vkMapMemory(device,vertexMemory,0,bi.size,0,&data),"map vertex memory");
        std::memcpy(data,vertices.data(),(size_t)bi.size);
        vkUnmapMemory(device,vertexMemory);
    }

    void makeSync() {
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkcheck(vkCreateSemaphore(device,&si,nullptr,&acquired),"acquire semaphore");
        vkcheck(vkCreateSemaphore(device,&si,nullptr,&rendered),"render semaphore");
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fi.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        vkcheck(vkCreateFence(device,&fi,nullptr,&fence),"frame fence");
    }

    void record(uint32_t index) {
        vkcheck(vkResetCommandBuffer(commandBuffer,0),"reset command buffer");
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkcheck(vkBeginCommandBuffer(commandBuffer,&bi),"begin command buffer");
        VkClearValue clear[2]{};
        clear[0].color={{.035f,.047f,.070f,1.f}};
        clear[1].depthStencil={1.f,0};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=renderPass; rp.framebuffer=framebuffers[index];
        rp.renderArea.extent=extent; rp.clearValueCount=2; rp.pClearValues=clear;
        vkCmdBeginRenderPass(commandBuffer,&rp,VK_SUBPASS_CONTENTS_INLINE);
        // Fit the camera into a centered 16:9 viewport. This keeps the cube's
        // projected proportions stable on ultra-wide phone displays.
        constexpr float outputAspect=16.0f/9.0f;
        uint32_t viewWidth=extent.width, viewHeight=extent.height;
        if ((float)extent.width/(float)extent.height > outputAspect) {
            viewWidth=std::max(1u,(uint32_t)((float)extent.height*outputAspect));
        } else {
            viewHeight=std::max(1u,(uint32_t)((float)extent.width/outputAspect));
        }
        const uint32_t viewX=(extent.width-viewWidth)/2;
        const uint32_t viewY=(extent.height-viewHeight)/2;
        VkViewport viewport{(float)viewX,(float)viewY,(float)viewWidth,(float)viewHeight,0,1};
        VkRect2D scissor{{(int32_t)viewX,(int32_t)viewY},{viewWidth,viewHeight}};
        vkCmdSetViewport(commandBuffer,0,1,&viewport); vkCmdSetScissor(commandBuffer,0,1,&scissor);
        vkCmdBindPipeline(commandBuffer,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        VkDeviceSize offset=0;
        vkCmdBindVertexBuffers(commandBuffer,0,1,&vertexBuffer,&offset);
        float t=std::chrono::duration<float>(std::chrono::steady_clock::now()-startTime).count();
        Push p{}; matrices(t,(float)viewWidth/(float)viewHeight,p);
        vkCmdPushConstants(commandBuffer,pipelineLayout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(p),&p);
        vkCmdDraw(commandBuffer,vertexCount,1,0,0);
        vkCmdEndRenderPass(commandBuffer);
        vkcheck(vkEndCommandBuffer(commandBuffer),"end command buffer");
    }

    void draw() {
        vkcheck(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX),"wait frame fence");
        uint32_t index=0;
        VkResult ar=vkAcquireNextImageKHR(device,swapchain,UINT64_MAX,acquired,VK_NULL_HANDLE,&index);
        if(ar==VK_ERROR_OUT_OF_DATE_KHR||ar==VK_SUBOPTIMAL_KHR){resizePending=true;return;}
        vkcheck(ar,"acquire swapchain image");
        record(index);
        vkcheck(vkResetFences(device,1,&fence),"reset frame fence");
        VkPipelineStageFlags wait=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.waitSemaphoreCount=1; si.pWaitSemaphores=&acquired; si.pWaitDstStageMask=&wait;
        si.commandBufferCount=1; si.pCommandBuffers=&commandBuffer;
        si.signalSemaphoreCount=1; si.pSignalSemaphores=&rendered;
        vkcheck(vkQueueSubmit(queue,1,&si,fence),"submit draw");
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount=1; pi.pWaitSemaphores=&rendered;
        pi.swapchainCount=1; pi.pSwapchains=&swapchain; pi.pImageIndices=&index;
        VkResult pr=vkQueuePresentKHR(queue,&pi);
        if(pr==VK_ERROR_OUT_OF_DATE_KHR||pr==VK_SUBOPTIMAL_KHR) resizePending=true;
        else vkcheck(pr,"present image");
        vkQueueWaitIdle(queue);
    }

    void recreate() {
        vkDeviceWaitIdle(device);
        destroySwapchain();
        makeSwapchain();
        LOGI("Swapchain resized to %u x %u",extent.width,extent.height);
    }

    void loop() {
        while(running) {
            try {
                if(resizePending.exchange(false)) recreate();
                draw();
            } catch(const std::exception& e) {
                LOGE("Vulkan render stopped: %s",e.what());
                running=false;
            }
        }
        if(device) vkDeviceWaitIdle(device);
    }

    void cleanup() {
        if(device) {
            vkDeviceWaitIdle(device);
            destroySwapchain();
            if(fence) vkDestroyFence(device,fence,nullptr);
            if(acquired) vkDestroySemaphore(device,acquired,nullptr);
            if(rendered) vkDestroySemaphore(device,rendered,nullptr);
            if(vertexBuffer) vkDestroyBuffer(device,vertexBuffer,nullptr);
            if(vertexMemory) vkFreeMemory(device,vertexMemory,nullptr);
            if(commandPool) vkDestroyCommandPool(device,commandPool,nullptr);
            vkDestroyDevice(device,nullptr); device=VK_NULL_HANDLE;
        }
        if(instance&&surface) vkDestroySurfaceKHR(instance,surface,nullptr);
        if(instance) vkDestroyInstance(instance,nullptr);
    }
};

std::mutex gMutex;
std::unique_ptr<Renderer> gRenderer;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_bobdoors_rendererhost_NativeVulkan_start(JNIEnv* env,jclass,jobject surface,jobject assets) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(gRenderer){gRenderer->stop();gRenderer.reset();}
    ANativeWindow* window=ANativeWindow_fromSurface(env,surface);
    if(!window) return env->NewStringUTF("Could not obtain ANativeWindow");
    AAssetManager* manager=AAssetManager_fromJava(env,assets);
    if(!manager){ANativeWindow_release(window);return env->NewStringUTF("Could not obtain AssetManager");}
    try {
        gRenderer=std::make_unique<Renderer>(window,manager);
        std::string status=gRenderer->init();
        gRenderer->start();
        LOGI("%s",status.c_str());
        return env->NewStringUTF(status.c_str());
    } catch(const std::exception& e) {
        LOGE("Initialization failed: %s",e.what());
        gRenderer.reset();
        return env->NewStringUTF((std::string("Vulkan initialization failed\n")+e.what()).c_str());
    }
}
extern "C" JNIEXPORT void JNICALL
Java_com_bobdoors_rendererhost_NativeVulkan_resize(JNIEnv*,jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(gRenderer) gRenderer->resize();
}
extern "C" JNIEXPORT void JNICALL
Java_com_bobdoors_rendererhost_NativeVulkan_stop(JNIEnv*,jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(gRenderer){gRenderer->stop();gRenderer.reset();}
}
