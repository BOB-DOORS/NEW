#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#include <vulkan/vulkan.h>
#include "InstanceScene.h"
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
#include <utility>
#include <vector>

#define TAG "VulkanRenderer"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

constexpr uint32_t SHADOW_SIZE = 1536;

namespace {
void vkcheck(VkResult r, const char* name) {
    if (r != VK_SUCCESS) throw std::runtime_error(std::string(name) + " failed: " + std::to_string((int)r));
}

using instance_scene::Vertex;
struct Push { uint32_t modelIndex; };
struct ShadowPush { float lightMvp[16]; };
struct SkyPush { float cameraRight[4],cameraUp[4],cameraForward[4],lens[4],sunDirection[4]; };
static_assert(sizeof(SkyPush)==80);
struct SceneUniform {
    float viewProjection[16];
    float cubeModel[16];
    float lightViewProjection[16];
    float cameraPosition[4];
};
static_assert(sizeof(SceneUniform) == 208);

void mul(const float* a, const float* b, float* o) {
    float t[16]{};
    for (int col=0;col<4;col++) for (int row=0;row<4;row++) for (int k=0;k<4;k++)
        t[col*4+row] += a[k*4+row] * b[col*4+k];
    std::memcpy(o,t,sizeof(t));
}
std::array<float,3> normalize3(std::array<float,3> v) {
    float d=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if(d<1e-6f) return {0,1,0};
    return {v[0]/d,v[1]/d,v[2]/d};
}
std::array<float,3> cross3(const std::array<float,3>& a,const std::array<float,3>& b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
float dot3(const std::array<float,3>& a,const std::array<float,3>& b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
void lookAt(const std::array<float,3>& eye,const std::array<float,3>& center,
            const std::array<float,3>& up,float* m) {
    const auto f=normalize3({center[0]-eye[0],center[1]-eye[1],center[2]-eye[2]});
    const auto s=normalize3(cross3(f,up));
    const auto u=cross3(s,f);
    const float values[16]={
        s[0],u[0],-f[0],0,
        s[1],u[1],-f[1],0,
        s[2],u[2],-f[2],0,
        -dot3(s,eye),-dot3(u,eye),dot3(f,eye),1
    };
    std::memcpy(m,values,sizeof(values));
}
void makeScene(float aspect,const instance_scene::Bounds& bounds,
               SceneUniform& scene,float* lightMvp,SkyPush& sky,float time,
               float orbitYaw,float orbitPitch,float cameraZoom) {
    const float radius=std::max(bounds.radius,1.0f);
    const auto& center=bounds.center;
    const float model[16]={
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };
    std::memcpy(scene.cubeModel,model,sizeof(model));
    const float verticalTan=std::tan(22.5f*0.01745329252f);
    const float safeAspect=std::max(aspect,0.01f);
    const float horizontalTan=verticalTan*safeAspect;
    const float limitingTan=std::min(verticalTan,horizontalTan);
    const float fitDistance=radius*1.12f/std::sin(std::atan(limitingTan));
    const float baseYaw=std::atan2(0.55f,0.68f);
    const float basePitch=std::atan2(0.43f,std::sqrt(0.55f*0.55f+0.68f*0.68f));
    const float yaw=baseYaw+orbitYaw;
    const float pitch=std::clamp(basePitch+orbitPitch,-1.40f,1.40f);
    const float cp=std::cos(pitch);
    const auto direction=normalize3({std::sin(yaw)*cp,std::sin(pitch),std::cos(yaw)*cp});
    const float cameraDistance=fitDistance*std::clamp(cameraZoom,0.25f,4.0f);
    const std::array<float,3> camera={
        center[0]+direction[0]*cameraDistance,
        center[1]+direction[1]*cameraDistance,
        center[2]+direction[2]*cameraDistance
    };
    const std::array<float,3> target=center;
    const auto forward=normalize3({target[0]-camera[0],target[1]-camera[1],target[2]-camera[2]});
    const auto right=normalize3(cross3(forward,{0.0f,1.0f,0.0f}));
    const auto up=normalize3(cross3(right,forward));
    std::copy(right.begin(),right.end(),sky.cameraRight);
    std::copy(up.begin(),up.end(),sky.cameraUp);
    std::copy(forward.begin(),forward.end(),sky.cameraForward);
    sky.cameraRight[3]=sky.cameraUp[3]=sky.cameraForward[3]=0.0f;
    sky.lens[0]=verticalTan;
    sky.lens[1]=safeAspect;
    sky.lens[2]=time;
    sky.lens[3]=0.56f;
    const auto sun=normalize3({-0.46f,0.84f,0.29f});
    std::copy(sun.begin(),sun.end(),sky.sunDirection);
    sky.sunDirection[3]=0.0f;

    float view[16],projection[16]{};
    lookAt(camera,target,{0,1,0},view);
    const float nearZ=std::max(0.01f,radius*0.002f);
    const float farZ=cameraDistance+radius*4.0f;
    const float f=1.0f/verticalTan;
    projection[0]=f/safeAspect;
    projection[5]=-f;
    projection[10]=farZ/(nearZ-farZ);
    projection[11]=-1.0f;
    projection[14]=(farZ*nearZ)/(nearZ-farZ);
    mul(projection,view,scene.viewProjection);
    scene.cameraPosition[0]=camera[0];
    scene.cameraPosition[1]=camera[1];
    scene.cameraPosition[2]=camera[2];
    scene.cameraPosition[3]=1.0f;

    const std::array<float,3> lightEye={
        center[0]+sun[0]*radius*3.0f,
        center[1]+sun[1]*radius*3.0f,
        center[2]+sun[2]*radius*3.0f
    };
    float lightView[16],lightProjection[16]{};
    lookAt(lightEye,target,{0,1,0},lightView);
    const float extent=radius*1.5f,lightNear=std::max(0.03f,radius*0.005f);
    const float lightFar=radius*6.0f;
    lightProjection[0]=1.0f/extent;
    lightProjection[5]=-1.0f/extent;
    lightProjection[10]=1.0f/(lightNear-lightFar);
    lightProjection[14]=lightNear/(lightNear-lightFar);
    lightProjection[15]=1.0f;
    mul(lightProjection,lightView,scene.lightViewProjection);
    std::memcpy(lightMvp,scene.lightViewProjection,sizeof(scene.lightViewProjection));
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
    Renderer(ANativeWindow* w,AAssetManager* a,std::vector<float> data):window(w),assets(a),instanceData(std::move(data)){}
    ~Renderer(){ stop(); cleanup(); if(window) ANativeWindow_release(window); }

    std::string init() {
        instanceSurface();
        chooseDevice();
        createDevice();
        createDescriptorLayout();
        createUniformBuffer();
        createSampler();
        makeSwapchain();
        makeCommandPool();
        makeVertexBuffer();
        makeSync();
        const std::string aa = sampleCount==VK_SAMPLE_COUNT_1_BIT
            ? "1× MSAA fallback" : std::to_string((uint32_t)sampleCount)+"× MSAA";
        return "VULKAN ACTIVE · "+aa+"\n"+deviceName+"\nAPI "+std::to_string(VK_VERSION_MAJOR(apiVersion))+"."
            +std::to_string(VK_VERSION_MINOR(apiVersion))+" · "+std::to_string(extent.width)
            +" × "+std::to_string(extent.height)+"\nMSAA masks C:"+std::to_string((uint32_t)colorSampleMask)
            +" D:"+std::to_string((uint32_t)depthSampleMask)
            +"\nInstance scene PBR + filtered shadows\nInstances: "+std::to_string(instanceData.size()/instance_scene::kStride);
    }
    void start() { running=true; worker=std::thread([this]{loop();}); }
    void resize(){ resizePending=true; }
    void stop() {
        running=false;
        if(worker.joinable()) worker.join();
        if(device) vkDeviceWaitIdle(device);
    }
    int fpsValue() const { return fps.load(); }
    int msaaSamples() const { return (int)sampleCount; }
    void orbit(float yawDelta,float pitchDelta,float zoomDelta) {
        cameraYaw.fetch_add(yawDelta,std::memory_order_relaxed);
        const float basePitch=std::atan2(0.43f,std::sqrt(0.55f*0.55f+0.68f*0.68f));
        const float pitch=cameraPitch.load(std::memory_order_relaxed)+pitchDelta;
        cameraPitch.store(std::clamp(pitch,-1.40f-basePitch,1.40f-basePitch),std::memory_order_relaxed);
        const float zoom=cameraZoom.load(std::memory_order_relaxed)*std::exp(-zoomDelta);
        cameraZoom.store(std::clamp(zoom,0.25f,4.0f),std::memory_order_relaxed);
    }

private:
    ANativeWindow* window=nullptr;
    AAssetManager* assets=nullptr;
    std::vector<float> instanceData;
    instance_scene::Bounds sceneBounds;
    std::atomic<bool> running{false},resizePending{false};
    std::atomic<int> fps{0};
    std::atomic<float> cameraYaw{0.0f},cameraPitch{0.0f},cameraZoom{1.0f};
    std::thread worker;
    VkInstance instance=VK_NULL_HANDLE;
    VkSurfaceKHR surface=VK_NULL_HANDLE;
    VkPhysicalDevice gpu=VK_NULL_HANDLE;
    VkPhysicalDeviceProperties gpuProperties{};
    VkSampleCountFlags colorSampleMask=0,depthSampleMask=0;
    VkDevice device=VK_NULL_HANDLE;
    VkQueue queue=VK_NULL_HANDLE;
    uint32_t queueFamily=0,apiVersion=VK_API_VERSION_1_0;
    std::string deviceName;
    VkSampleCountFlagBits sampleCount=VK_SAMPLE_COUNT_1_BIT;

    VkSwapchainKHR swapchain=VK_NULL_HANDLE;
    VkFormat colorFormat=VK_FORMAT_UNDEFINED,depthFormat=VK_FORMAT_D32_SFLOAT;
    VkFormat shadowColorFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
    VkExtent2D extent{};
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> framebuffers;

    VkImage msaaColorImage=VK_NULL_HANDLE;
    VkDeviceMemory msaaColorMemory=VK_NULL_HANDLE;
    VkImageView msaaColorView=VK_NULL_HANDLE;
    VkImage depthImage=VK_NULL_HANDLE;
    VkDeviceMemory depthMemory=VK_NULL_HANDLE;
    VkImageView depthView=VK_NULL_HANDLE;

    VkImage shadowColorImage=VK_NULL_HANDLE;
    VkDeviceMemory shadowColorMemory=VK_NULL_HANDLE;
    VkImageView shadowColorView=VK_NULL_HANDLE;
    VkImage shadowDepthImage=VK_NULL_HANDLE;
    VkDeviceMemory shadowDepthMemory=VK_NULL_HANDLE;
    VkImageView shadowDepthView=VK_NULL_HANDLE;
    VkFramebuffer shadowFramebuffer=VK_NULL_HANDLE;

    VkRenderPass renderPass=VK_NULL_HANDLE,shadowRenderPass=VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout=VK_NULL_HANDLE,shadowPipelineLayout=VK_NULL_HANDLE,skyPipelineLayout=VK_NULL_HANDLE;
    VkPipeline pipeline=VK_NULL_HANDLE,shadowPipeline=VK_NULL_HANDLE,skyPipeline=VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout=VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool=VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet=VK_NULL_HANDLE;
    VkSampler shadowSampler=VK_NULL_HANDLE;
    VkBuffer uniformBuffer=VK_NULL_HANDLE;
    VkDeviceMemory uniformMemory=VK_NULL_HANDLE;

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
        if(!n) throw std::runtime_error("No Vulkan physical device was enumerated");
        std::vector<VkPhysicalDevice> list(n);
        vkcheck(vkEnumeratePhysicalDevices(instance,&n,list.data()),"vkEnumeratePhysicalDevices");
        bool hasSwapchain=false,hasGraphics=false;
        for(auto d:list) {
            if(!swapchainExtension(d)) continue;
            hasSwapchain=true;
            uint32_t qn=0;
            vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,nullptr);
            std::vector<VkQueueFamilyProperties> qs(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(d,&qn,qs.data());
            VkPhysicalDeviceProperties p{};
            vkGetPhysicalDeviceProperties(d,&p);
            for(uint32_t i=0;i<qn;i++) {
                if(!(qs[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)) continue;
                hasGraphics=true;
                VkBool32 present=VK_FALSE;
                VkResult pr=vkGetPhysicalDeviceSurfaceSupportKHR(d,i,surface,&present);
                if(pr==VK_SUCCESS && present) {
                    gpu=d; queueFamily=i;
                    deviceName=p.deviceName; apiVersion=p.apiVersion; gpuProperties=p;
                    return;
                }
            }
        }
        if(!hasSwapchain) throw std::runtime_error("No Vulkan device exposes VK_KHR_swapchain");
        if(!hasGraphics) throw std::runtime_error("No Vulkan device exposes a graphics queue with swapchain support");
        throw std::runtime_error("Vulkan graphics queues cannot present to this Android surface");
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

    VkSampleCountFlags imageSamples(VkFormat format,VkImageUsageFlags usage) {
        VkImageFormatProperties props{};
        VkResult r=vkGetPhysicalDeviceImageFormatProperties(gpu,format,VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL,usage,0,&props);
        return r==VK_SUCCESS ? props.sampleCounts : 0;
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
        int bestRank=100;
        bool foundMsaa=false;
        const VkSampleCountFlags deviceColorSamples=gpuProperties.limits.framebufferColorSampleCounts;
        for(auto f:formats) {
            if(f.format==VK_FORMAT_UNDEFINED) continue;
            const VkSampleCountFlags supported=imageSamples(f.format,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
                &deviceColorSamples;
            const bool supportsMsaa=(supported&(VK_SAMPLE_COUNT_2_BIT|VK_SAMPLE_COUNT_4_BIT))!=0;
            int rank=f.format==VK_FORMAT_B8G8R8A8_UNORM ? 0
                : f.format==VK_FORMAT_R8G8B8A8_UNORM ? 1
                : f.format==VK_FORMAT_B8G8R8A8_SRGB ? 2
                : f.format==VK_FORMAT_R8G8B8A8_SRGB ? 3 : 10;
            if(f.colorSpace!=VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) rank+=20;
            const int aaRank=(supported&VK_SAMPLE_COUNT_2_BIT) ? 0
                : (supported&VK_SAMPLE_COUNT_4_BIT) ? 1 : 2;
            rank+=aaRank*10;
            if((supportsMsaa&&!foundMsaa) || (supportsMsaa==foundMsaa&&rank<bestRank)) {
                chosen=f; bestRank=rank; foundMsaa=supportsMsaa;
            }
        }
        colorFormat=chosen.format;
        colorSampleMask=imageSamples(colorFormat,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)&deviceColorSamples;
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

    void createImageResource(uint32_t width,uint32_t height,VkFormat format,
                             VkSampleCountFlagBits samples,VkImageUsageFlags usage,
                             VkImageAspectFlags aspect,VkImage* image,
                             VkDeviceMemory* memory,VkImageView* view) {
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D;
        ci.extent={width,height,1};
        ci.mipLevels=1; ci.arrayLayers=1; ci.format=format;
        ci.tiling=VK_IMAGE_TILING_OPTIMAL; ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        ci.usage=usage; ci.samples=samples; ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        vkcheck(vkCreateImage(device,&ci,nullptr,image),"vkCreateImage");
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device,*image,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        ai.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vkcheck(vkAllocateMemory(device,&ai,nullptr,memory),"vkAllocateMemory(image)");
        vkcheck(vkBindImageMemory(device,*image,*memory,0),"vkBindImageMemory");
        imageView(*image,format,aspect,view);
    }

    void createMainTargets() {
        VkImageFormatProperties colorProps{};
        vkcheck(vkGetPhysicalDeviceImageFormatProperties(gpu,colorFormat,VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,0,&colorProps),
            "swapchain color attachment format support");
        colorSampleMask=colorProps.sampleCounts&gpuProperties.limits.framebufferColorSampleCounts;
        const VkFormat candidates[]={VK_FORMAT_D24_UNORM_S8_UINT,VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM};
        VkFormat fallbackDepth=VK_FORMAT_UNDEFINED,msaaDepth=VK_FORMAT_UNDEFINED;
        VkSampleCountFlags fallbackMask=0;
        const VkSampleCountFlags deviceDepthSamples=gpuProperties.limits.framebufferDepthSampleCounts;
        const VkSampleCountFlagBits requestedSamples[]={VK_SAMPLE_COUNT_2_BIT,VK_SAMPLE_COUNT_4_BIT};
        for(auto candidate:candidates) {
            VkImageFormatProperties props{};
            VkResult r=vkGetPhysicalDeviceImageFormatProperties(gpu,candidate,VK_IMAGE_TYPE_2D,
                VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,0,&props);
            if(r==VK_SUCCESS && (props.sampleCounts&VK_SAMPLE_COUNT_1_BIT)
                    && fallbackDepth==VK_FORMAT_UNDEFINED) {
                fallbackDepth=candidate;
                fallbackMask=props.sampleCounts&deviceDepthSamples;
            }
        }
        for(auto samples:requestedSamples) {
            if(!(colorSampleMask&samples)) continue;
            for(auto candidate:candidates) {
                VkImageFormatProperties props{};
                VkResult r=vkGetPhysicalDeviceImageFormatProperties(gpu,candidate,VK_IMAGE_TYPE_2D,
                    VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,0,&props);
                if(r==VK_SUCCESS && (props.sampleCounts&deviceDepthSamples&samples)) {
                    msaaDepth=candidate;
                    sampleCount=samples;
                    depthSampleMask=props.sampleCounts&deviceDepthSamples;
                    break;
                }
            }
            if(msaaDepth!=VK_FORMAT_UNDEFINED) break;
        }
        if(msaaDepth!=VK_FORMAT_UNDEFINED) {
            depthFormat=msaaDepth;
            createImageResource(extent.width,extent.height,colorFormat,sampleCount,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT,
                &msaaColorImage,&msaaColorMemory,&msaaColorView);
        } else {
            if(fallbackDepth==VK_FORMAT_UNDEFINED)
                throw std::runtime_error("No supported depth attachment format (even at 1×)");
            depthFormat=fallbackDepth;
            depthSampleMask=fallbackMask;
            sampleCount=VK_SAMPLE_COUNT_1_BIT;
        }
        VkImageAspectFlags depthAspect=VK_IMAGE_ASPECT_DEPTH_BIT;
        if(depthFormat==VK_FORMAT_D24_UNORM_S8_UINT) depthAspect|=VK_IMAGE_ASPECT_STENCIL_BIT;
        createImageResource(extent.width,extent.height,depthFormat,sampleCount,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,depthAspect,
            &depthImage,&depthMemory,&depthView);
    }

    void createShadowTargets() {
        const VkFormat candidates[]={VK_FORMAT_R32G32_SFLOAT,
                                     VK_FORMAT_R16G16B16A16_SFLOAT,
                                     VK_FORMAT_R32G32B32A32_SFLOAT,
                                     VK_FORMAT_R8G8B8A8_UNORM};
        bool colorFound=false;
        for(auto f:candidates) {
            VkFormatProperties p{};
            vkGetPhysicalDeviceFormatProperties(gpu,f,&p);
            const VkFormatFeatureFlags required=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT
                                                |VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if((p.optimalTilingFeatures&required)==required) {
                shadowColorFormat=f; colorFound=true; break;
            }
        }
        if(!colorFound) throw std::runtime_error("No sampled color-attachment format for shadow map");
        constexpr uint32_t shadowSize=SHADOW_SIZE;
        createImageResource(shadowSize,shadowSize,shadowColorFormat,VK_SAMPLE_COUNT_1_BIT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,&shadowColorImage,&shadowColorMemory,&shadowColorView);
        createImageResource(shadowSize,shadowSize,depthFormat,VK_SAMPLE_COUNT_1_BIT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT,
            &shadowDepthImage,&shadowDepthMemory,&shadowDepthView);
    }

    void createRenderPasses() {
        VkAttachmentDescription mainAt[3]{};
        mainAt[0].format=colorFormat; mainAt[0].samples=sampleCount;
        mainAt[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
        mainAt[0].storeOp=sampleCount==VK_SAMPLE_COUNT_1_BIT
            ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        mainAt[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        mainAt[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        mainAt[0].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        mainAt[0].finalLayout=sampleCount==VK_SAMPLE_COUNT_1_BIT
            ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        mainAt[1].format=depthFormat; mainAt[1].samples=sampleCount;
        mainAt[1].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; mainAt[1].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        mainAt[1].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        mainAt[1].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        mainAt[1].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        mainAt[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        mainAt[2].format=colorFormat; mainAt[2].samples=VK_SAMPLE_COUNT_1_BIT;
        mainAt[2].loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE; mainAt[2].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        mainAt[2].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        mainAt[2].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        mainAt[2].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        mainAt[2].finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        VkAttachmentReference colorRef{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depthRef{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkAttachmentReference resolveRef{2,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription mainSub{};
        mainSub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
        mainSub.colorAttachmentCount=1; mainSub.pColorAttachments=&colorRef;
        mainSub.pDepthStencilAttachment=&depthRef;
        mainSub.pResolveAttachments=sampleCount!=VK_SAMPLE_COUNT_1_BIT ? &resolveRef : nullptr;
        VkSubpassDependency mainDeps[2]{};
        mainDeps[0].srcSubpass=VK_SUBPASS_EXTERNAL; mainDeps[0].dstSubpass=0;
        mainDeps[0].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                               |VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        mainDeps[0].dstStageMask=mainDeps[0].srcStageMask;
        mainDeps[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                                |VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        mainDeps[1].srcSubpass=0; mainDeps[1].dstSubpass=VK_SUBPASS_EXTERNAL;
        mainDeps[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        mainDeps[1].dstStageMask=VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        mainDeps[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo mainCI{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        mainCI.attachmentCount=sampleCount!=VK_SAMPLE_COUNT_1_BIT ? 3 : 2;
        mainCI.pAttachments=mainAt;
        mainCI.subpassCount=1; mainCI.pSubpasses=&mainSub;
        mainCI.dependencyCount=2; mainCI.pDependencies=mainDeps;
        vkcheck(vkCreateRenderPass(device,&mainCI,nullptr,&renderPass),"main render pass");

        VkAttachmentDescription shadowAt[2]{};
        shadowAt[0].format=shadowColorFormat; shadowAt[0].samples=VK_SAMPLE_COUNT_1_BIT;
        shadowAt[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; shadowAt[0].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        shadowAt[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        shadowAt[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        shadowAt[0].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        shadowAt[0].finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        shadowAt[1].format=depthFormat; shadowAt[1].samples=VK_SAMPLE_COUNT_1_BIT;
        shadowAt[1].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR; shadowAt[1].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        shadowAt[1].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        shadowAt[1].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        shadowAt[1].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
        shadowAt[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkAttachmentReference shadowColorRef{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference shadowDepthRef{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription shadowSub{};
        shadowSub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
        shadowSub.colorAttachmentCount=1; shadowSub.pColorAttachments=&shadowColorRef;
        shadowSub.pDepthStencilAttachment=&shadowDepthRef;
        VkSubpassDependency shadowDeps[2]{};
        shadowDeps[0].srcSubpass=VK_SUBPASS_EXTERNAL; shadowDeps[0].dstSubpass=0;
        shadowDeps[0].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                                 |VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        shadowDeps[0].dstStageMask=shadowDeps[0].srcStageMask;
        shadowDeps[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                                  |VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        shadowDeps[1].srcSubpass=0; shadowDeps[1].dstSubpass=VK_SUBPASS_EXTERNAL;
        shadowDeps[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        shadowDeps[1].dstStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        shadowDeps[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        shadowDeps[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        VkRenderPassCreateInfo shadowCI{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        shadowCI.attachmentCount=2; shadowCI.pAttachments=shadowAt;
        shadowCI.subpassCount=1; shadowCI.pSubpasses=&shadowSub;
        shadowCI.dependencyCount=2; shadowCI.pDependencies=shadowDeps;
        vkcheck(vkCreateRenderPass(device,&shadowCI,nullptr,&shadowRenderPass),"shadow render pass");
    }

    void createDescriptorLayout() {
        VkDescriptorSetLayoutBinding bindings[2]{};
        bindings[0].binding=0; bindings[0].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount=1; bindings[0].stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[1].binding=1; bindings[1].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        bindings[1].descriptorCount=1; bindings[1].stageFlags=VK_SHADER_STAGE_VERTEX_BIT;
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount=2; ci.pBindings=bindings;
        vkcheck(vkCreateDescriptorSetLayout(device,&ci,nullptr,&descriptorSetLayout),"descriptor layout");
    }

    void createUniformBuffer() {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=sizeof(SceneUniform); bi.usage=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        vkcheck(vkCreateBuffer(device,&bi,nullptr,&uniformBuffer),"scene uniform buffer");
        VkMemoryRequirements req{}; vkGetBufferMemoryRequirements(device,uniformBuffer,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        ai.memoryTypeIndex=memoryType(req.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkcheck(vkAllocateMemory(device,&ai,nullptr,&uniformMemory),"scene uniform memory");
        vkcheck(vkBindBufferMemory(device,uniformBuffer,uniformMemory,0),"bind scene uniform");
    }

    void createSampler() {
        VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        ci.magFilter=VK_FILTER_NEAREST; ci.minFilter=VK_FILTER_NEAREST;
        ci.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
        ci.addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        ci.addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        ci.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        ci.mipLodBias=0.f; ci.anisotropyEnable=VK_FALSE; ci.compareEnable=VK_FALSE;
        ci.minLod=0.f; ci.maxLod=0.f; ci.borderColor=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        vkcheck(vkCreateSampler(device,&ci,nullptr,&shadowSampler),"shadow sampler");
    }

    void createDescriptorResources() {
        VkDescriptorPoolSize sizes[2]={
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1}
        };
        VkDescriptorPoolCreateInfo poolCI{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolCI.maxSets=1; poolCI.poolSizeCount=2; poolCI.pPoolSizes=sizes;
        vkcheck(vkCreateDescriptorPool(device,&poolCI,nullptr,&descriptorPool),"descriptor pool");
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool=descriptorPool; ai.descriptorSetCount=1;
        ai.pSetLayouts=&descriptorSetLayout;
        vkcheck(vkAllocateDescriptorSets(device,&ai,&descriptorSet),"descriptor set");
        VkDescriptorImageInfo imageInfo{shadowSampler,shadowColorView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo bufferInfo{uniformBuffer,0,sizeof(SceneUniform)};
        VkWriteDescriptorSet writes[2]{};
        writes[0]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[0].dstSet=descriptorSet; writes[0].dstBinding=0;
        writes[0].descriptorCount=1; writes[0].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[0].pImageInfo=&imageInfo;
        writes[1]={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[1].dstSet=descriptorSet; writes[1].dstBinding=1;
        writes[1].descriptorCount=1; writes[1].descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[1].pBufferInfo=&bufferInfo;
        vkUpdateDescriptorSets(device,2,writes,0,nullptr);
    }

    VkShaderModule shaderModule(const char* name) {
        auto code=shader(assets,name);
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize=code.size()*sizeof(uint32_t);
        ci.pCode=code.data();
        VkShaderModule module=VK_NULL_HANDLE;
        vkcheck(vkCreateShaderModule(device,&ci,nullptr,&module),"vkCreateShaderModule");
        return module;
    }

    void createPipelines() {
        VkShaderModule vs=shaderModule("vulkan/aether_surface.vert.spv");
        VkShaderModule fs=VK_NULL_HANDLE;
        VkShaderModule shadowVS=VK_NULL_HANDLE,shadowFS=VK_NULL_HANDLE;
        VkShaderModule skyVS=VK_NULL_HANDLE,skyFS=VK_NULL_HANDLE;
        try {
            fs=shaderModule("vulkan/aether_surface.frag.spv");
            shadowVS=shaderModule("vulkan/umbra_shadow.vert.spv");
            shadowFS=shaderModule("vulkan/umbra_shadow.frag.spv");
            skyVS=shaderModule("vulkan/stratus_atmosphere.vert.spv");
            skyFS=shaderModule("vulkan/stratus_atmosphere.frag.spv");
        } catch(...) {
            if(vs) vkDestroyShaderModule(device,vs,nullptr);
            if(fs) vkDestroyShaderModule(device,fs,nullptr);
            if(shadowVS) vkDestroyShaderModule(device,shadowVS,nullptr);
            if(shadowFS) vkDestroyShaderModule(device,shadowFS,nullptr);
            if(skyVS) vkDestroyShaderModule(device,skyVS,nullptr);
            if(skyFS) vkDestroyShaderModule(device,skyFS,nullptr);
            throw;
        }
        VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[4]={
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,p)},
            {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,n)},
            {2,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,c)},
            {3,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,material)}
        };
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount=1; vi.pVertexBindingDescriptions=&binding;
        vi.vertexAttributeDescriptionCount=4; vi.pVertexAttributeDescriptions=attrs;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount=1; vp.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode=VK_POLYGON_MODE_FILL; rs.cullMode=VK_CULL_MODE_NONE;
        rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth=1.f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=sampleCount;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=VK_TRUE; ds.depthWriteEnable=VK_TRUE; ds.depthCompareOp=VK_COMPARE_OP_LESS;
        ds.minDepthBounds=0.f; ds.maxDepthBounds=1.f;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT
                            |VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1; cb.pAttachments=&blend;
        const VkDynamicState dynStates[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount=2; dyn.pDynamicStates=dynStates;
        VkPushConstantRange objectPush{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};
        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount=1; layout.pSetLayouts=&descriptorSetLayout;
        layout.pushConstantRangeCount=1; layout.pPushConstantRanges=&objectPush;
        vkcheck(vkCreatePipelineLayout(device,&layout,nullptr,&pipelineLayout),"main pipeline layout");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT; stages[0].module=vs; stages[0].pName="main";
        stages[1]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module=fs; stages[1].pName="main";
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount=2; ci.pStages=stages; ci.pVertexInputState=&vi; ci.pInputAssemblyState=&ia;
        ci.pViewportState=&vp; ci.pRasterizationState=&rs; ci.pMultisampleState=&ms;
        ci.pDepthStencilState=&ds; ci.pColorBlendState=&cb; ci.pDynamicState=&dyn;
        ci.layout=pipelineLayout; ci.renderPass=renderPass; ci.subpass=0;
        vkcheck(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline),"main graphics pipeline");

        VkPushConstantRange shadowPush{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(ShadowPush)};
        VkPipelineLayoutCreateInfo shadowLayout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        shadowLayout.pushConstantRangeCount=1; shadowLayout.pPushConstantRanges=&shadowPush;
        vkcheck(vkCreatePipelineLayout(device,&shadowLayout,nullptr,&shadowPipelineLayout),"shadow pipeline layout");
        VkVertexInputAttributeDescription shadowAttr{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,p)};
        VkPipelineVertexInputStateCreateInfo shadowVI{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        shadowVI.vertexBindingDescriptionCount=1; shadowVI.pVertexBindingDescriptions=&binding;
        shadowVI.vertexAttributeDescriptionCount=1; shadowVI.pVertexAttributeDescriptions=&shadowAttr;
        VkPipelineMultisampleStateCreateInfo shadowMS{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        shadowMS.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineRasterizationStateCreateInfo shadowRS=rs;
        shadowRS.depthBiasEnable=VK_TRUE; shadowRS.depthBiasConstantFactor=1.0f;
        shadowRS.depthBiasSlopeFactor=1.5f;
        VkPipelineColorBlendStateCreateInfo shadowCB=cb;
        VkPipelineDepthStencilStateCreateInfo shadowDS=ds;
        VkPipelineShaderStageCreateInfo shadowStages[2]{};
        shadowStages[0]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        shadowStages[0].stage=VK_SHADER_STAGE_VERTEX_BIT; shadowStages[0].module=shadowVS;
        shadowStages[0].pName="main";
        shadowStages[1]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        shadowStages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; shadowStages[1].module=shadowFS;
        shadowStages[1].pName="main";
        VkGraphicsPipelineCreateInfo shadowCI{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        shadowCI.stageCount=2; shadowCI.pStages=shadowStages;
        shadowCI.pVertexInputState=&shadowVI; shadowCI.pInputAssemblyState=&ia;
        shadowCI.pViewportState=&vp; shadowCI.pRasterizationState=&shadowRS;
        shadowCI.pMultisampleState=&shadowMS; shadowCI.pDepthStencilState=&shadowDS;
        shadowCI.pColorBlendState=&shadowCB; shadowCI.pDynamicState=&dyn;
        shadowCI.layout=shadowPipelineLayout; shadowCI.renderPass=shadowRenderPass;
        shadowCI.subpass=0;
        vkcheck(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&shadowCI,nullptr,&shadowPipeline),
                "shadow graphics pipeline");

        VkPipelineLayoutCreateInfo skyLayout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        VkPushConstantRange skyRange{};
        skyRange.stageFlags=VK_SHADER_STAGE_FRAGMENT_BIT;
        skyRange.offset=0; skyRange.size=sizeof(SkyPush);
        skyLayout.pushConstantRangeCount=1; skyLayout.pPushConstantRanges=&skyRange;
        vkcheck(vkCreatePipelineLayout(device,&skyLayout,nullptr,&skyPipelineLayout),"sky pipeline layout");
        VkPipelineVertexInputStateCreateInfo skyVI{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineDepthStencilStateCreateInfo skyDS{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        skyDS.depthTestEnable=VK_FALSE; skyDS.depthWriteEnable=VK_FALSE;
        skyDS.depthCompareOp=VK_COMPARE_OP_ALWAYS;
        VkPipelineRasterizationStateCreateInfo skyRS=rs;
        VkPipelineMultisampleStateCreateInfo skyMS{};
        skyMS.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        skyMS.rasterizationSamples=sampleCount;
        VkPipelineShaderStageCreateInfo skyStages[2]{};
        skyStages[0]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        skyStages[0].stage=VK_SHADER_STAGE_VERTEX_BIT; skyStages[0].module=skyVS;
        skyStages[0].pName="main";
        skyStages[1]={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        skyStages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT; skyStages[1].module=skyFS;
        skyStages[1].pName="main";
        VkGraphicsPipelineCreateInfo skyCI{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        skyCI.stageCount=2; skyCI.pStages=skyStages; skyCI.pVertexInputState=&skyVI;
        skyCI.pInputAssemblyState=&ia; skyCI.pViewportState=&vp;
        skyCI.pRasterizationState=&skyRS; skyCI.pMultisampleState=&skyMS;
        skyCI.pDepthStencilState=&skyDS; skyCI.pColorBlendState=&cb;
        skyCI.pDynamicState=&dyn; skyCI.layout=skyPipelineLayout;
        skyCI.renderPass=renderPass; skyCI.subpass=0;
        vkcheck(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&skyCI,nullptr,&skyPipeline),
                "sky graphics pipeline");

        vkDestroyShaderModule(device,vs,nullptr); vkDestroyShaderModule(device,fs,nullptr);
        vkDestroyShaderModule(device,shadowVS,nullptr); vkDestroyShaderModule(device,shadowFS,nullptr);
        vkDestroyShaderModule(device,skyVS,nullptr); vkDestroyShaderModule(device,skyFS,nullptr);
    }

    void createFramebuffers() {
        framebuffers.resize(views.size());
        for(size_t i=0;i<views.size();i++) {
            VkImageView msaaAttachments[]={msaaColorView,depthView,views[i]};
            VkImageView singleAttachments[]={views[i],depthView};
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            ci.renderPass=renderPass;
            ci.attachmentCount=sampleCount!=VK_SAMPLE_COUNT_1_BIT ? 3 : 2;
            ci.pAttachments=sampleCount!=VK_SAMPLE_COUNT_1_BIT ? msaaAttachments : singleAttachments;
            ci.width=extent.width; ci.height=extent.height; ci.layers=1;
            vkcheck(vkCreateFramebuffer(device,&ci,nullptr,&framebuffers[i]),"main framebuffer");
        }
        VkImageView shadowAttachments[]={shadowColorView,shadowDepthView};
        VkFramebufferCreateInfo shadowCI{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        shadowCI.renderPass=shadowRenderPass; shadowCI.attachmentCount=2;
        shadowCI.pAttachments=shadowAttachments; shadowCI.width=SHADOW_SIZE; shadowCI.height=SHADOW_SIZE;
        shadowCI.layers=1;
        vkcheck(vkCreateFramebuffer(device,&shadowCI,nullptr,&shadowFramebuffer),"shadow framebuffer");
    }

    void makeSwapchain() {
        createSwapchain();
        views.resize(images.size());
        for(size_t i=0;i<images.size();i++)
            imageView(images[i],colorFormat,VK_IMAGE_ASPECT_COLOR_BIT,&views[i]);
        createMainTargets();
        createShadowTargets();
        createRenderPasses();
        createDescriptorResources();
        createPipelines();
        createFramebuffers();
    }

    void destroySwapchain() {
        for(auto f:framebuffers) if(f) vkDestroyFramebuffer(device,f,nullptr);
        framebuffers.clear();
        if(shadowFramebuffer) vkDestroyFramebuffer(device,shadowFramebuffer,nullptr);
        shadowFramebuffer=VK_NULL_HANDLE;
        if(pipeline) vkDestroyPipeline(device,pipeline,nullptr); pipeline=VK_NULL_HANDLE;
        if(shadowPipeline) vkDestroyPipeline(device,shadowPipeline,nullptr); shadowPipeline=VK_NULL_HANDLE;
        if(skyPipeline) vkDestroyPipeline(device,skyPipeline,nullptr); skyPipeline=VK_NULL_HANDLE;
        if(pipelineLayout) vkDestroyPipelineLayout(device,pipelineLayout,nullptr); pipelineLayout=VK_NULL_HANDLE;
        if(shadowPipelineLayout) vkDestroyPipelineLayout(device,shadowPipelineLayout,nullptr);
        shadowPipelineLayout=VK_NULL_HANDLE;
        if(skyPipelineLayout) vkDestroyPipelineLayout(device,skyPipelineLayout,nullptr);
        skyPipelineLayout=VK_NULL_HANDLE;
        if(renderPass) vkDestroyRenderPass(device,renderPass,nullptr); renderPass=VK_NULL_HANDLE;
        if(shadowRenderPass) vkDestroyRenderPass(device,shadowRenderPass,nullptr);
        shadowRenderPass=VK_NULL_HANDLE;
        if(descriptorPool) vkDestroyDescriptorPool(device,descriptorPool,nullptr);
        descriptorPool=VK_NULL_HANDLE; descriptorSet=VK_NULL_HANDLE;
        auto dropImage=[&](VkImageView& view,VkImage& image,VkDeviceMemory& memory) {
            if(view) vkDestroyImageView(device,view,nullptr); view=VK_NULL_HANDLE;
            if(image) vkDestroyImage(device,image,nullptr); image=VK_NULL_HANDLE;
            if(memory) vkFreeMemory(device,memory,nullptr); memory=VK_NULL_HANDLE;
        };
        dropImage(msaaColorView,msaaColorImage,msaaColorMemory);
        dropImage(depthView,depthImage,depthMemory);
        dropImage(shadowColorView,shadowColorImage,shadowColorMemory);
        dropImage(shadowDepthView,shadowDepthImage,shadowDepthMemory);
        for(auto v:views) if(v) vkDestroyImageView(device,v,nullptr);
        views.clear(); images.clear();
        if(swapchain) vkDestroySwapchainKHR(device,swapchain,nullptr);
        swapchain=VK_NULL_HANDLE;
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
        auto vertices=instance_scene::build(instanceData.data(),instanceData.size(),sceneBounds);
        if(vertices.size()>UINT32_MAX) throw std::runtime_error("Instance vertex count exceeds Vulkan draw limits");
        vertexCount=static_cast<uint32_t>(vertices.size());
        const VkDeviceSize bytes=vertices.size()*sizeof(Vertex);
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=bytes; bi.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        vkcheck(vkCreateBuffer(device,&bi,nullptr,&vertexBuffer),"instance vertex buffer");
        VkMemoryRequirements req{}; vkGetBufferMemoryRequirements(device,vertexBuffer,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        ai.memoryTypeIndex=memoryType(req.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vkcheck(vkAllocateMemory(device,&ai,nullptr,&vertexMemory),"instance vertex memory");
        vkcheck(vkBindBufferMemory(device,vertexBuffer,vertexMemory,0),"bind instance vertex buffer");
        void* data=nullptr;
        vkcheck(vkMapMemory(device,vertexMemory,0,bytes,0,&data),"map instance vertex memory");
        std::memcpy(data,vertices.data(),static_cast<size_t>(bytes));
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

        SceneUniform scene{};
        ShadowPush shadowPush{};
        const float elapsed=std::chrono::duration<float>(std::chrono::steady_clock::now()-startTime).count();
        SkyPush skyPush{};
        makeScene((float)extent.width/(float)std::max(1u,extent.height),
                  sceneBounds,scene,shadowPush.lightMvp,skyPush,elapsed,
                  cameraYaw.load(std::memory_order_relaxed),
                  cameraPitch.load(std::memory_order_relaxed),
                  cameraZoom.load(std::memory_order_relaxed));
        void* uniformData=nullptr;
        vkcheck(vkMapMemory(device,uniformMemory,0,sizeof(scene),0,&uniformData),"map scene uniform");
        std::memcpy(uniformData,&scene,sizeof(scene));
        vkUnmapMemory(device,uniformMemory);

        VkClearValue shadowClear[2]{};
        shadowClear[0].color.float32[0]=1.f;
        shadowClear[0].color.float32[1]=1.f;
        shadowClear[0].color.float32[2]=0.f;
        shadowClear[0].color.float32[3]=1.f;
        shadowClear[1].depthStencil={1.f,0};
        VkRenderPassBeginInfo shadowRP{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        shadowRP.renderPass=shadowRenderPass; shadowRP.framebuffer=shadowFramebuffer;
        shadowRP.renderArea.extent={SHADOW_SIZE,SHADOW_SIZE};
        shadowRP.clearValueCount=2; shadowRP.pClearValues=shadowClear;
        vkCmdBeginRenderPass(commandBuffer,&shadowRP,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport shadowViewport{0,0,(float)SHADOW_SIZE,(float)SHADOW_SIZE,0,1};
        VkRect2D shadowScissor{{0,0},{SHADOW_SIZE,SHADOW_SIZE}};
        vkCmdSetViewport(commandBuffer,0,1,&shadowViewport);
        vkCmdSetScissor(commandBuffer,0,1,&shadowScissor);
        vkCmdBindPipeline(commandBuffer,VK_PIPELINE_BIND_POINT_GRAPHICS,shadowPipeline);
        VkDeviceSize vertexOffset=0;
        vkCmdBindVertexBuffers(commandBuffer,0,1,&vertexBuffer,&vertexOffset);
        vkCmdPushConstants(commandBuffer,shadowPipelineLayout,VK_SHADER_STAGE_VERTEX_BIT,
                           0,sizeof(shadowPush),&shadowPush);
        vkCmdDraw(commandBuffer,vertexCount,1,0,0);
        vkCmdEndRenderPass(commandBuffer);

        VkClearValue clear[3]{};
        clear[0].color={{.30f,.48f,.68f,1.f}};
        clear[1].depthStencil={1.f,0};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=renderPass; rp.framebuffer=framebuffers[index];
        rp.renderArea.extent=extent; rp.clearValueCount=sampleCount!=VK_SAMPLE_COUNT_1_BIT ? 3 : 2; rp.pClearValues=clear;
        vkCmdBeginRenderPass(commandBuffer,&rp,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport viewport{0,0,(float)extent.width,(float)extent.height,0,1};
        VkRect2D scissor{{0,0},extent};
        vkCmdSetViewport(commandBuffer,0,1,&viewport);
        vkCmdSetScissor(commandBuffer,0,1,&scissor);
        vkCmdBindPipeline(commandBuffer,VK_PIPELINE_BIND_POINT_GRAPHICS,skyPipeline);
        vkCmdPushConstants(commandBuffer,skyPipelineLayout,VK_SHADER_STAGE_FRAGMENT_BIT,
                           0,sizeof(skyPush),&skyPush);
        vkCmdDraw(commandBuffer,3,1,0,0);
        vkCmdBindPipeline(commandBuffer,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        vkCmdBindDescriptorSets(commandBuffer,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,
                                0,1,&descriptorSet,0,nullptr);
        vkCmdBindVertexBuffers(commandBuffer,0,1,&vertexBuffer,&vertexOffset);
        Push object{1};
        vkCmdPushConstants(commandBuffer,pipelineLayout,VK_SHADER_STAGE_VERTEX_BIT,
                           0,sizeof(object),&object);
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
        // The graphics and present operations use the same queue, so queue order
        // consumes the render semaphore before its next signal. The frame fence
        // already protects the command buffer; avoid stalling the CPU on present.

    }

    void recreate() {
        vkDeviceWaitIdle(device);
        destroySwapchain();
        makeSwapchain();
        LOGI("Swapchain resized to %u x %u",extent.width,extent.height);
    }

    void loop() {
        auto fpsStart=std::chrono::steady_clock::now();
        int frames=0;
        while(running) {
            try {
                if(resizePending.exchange(false)) recreate();
                draw();
                ++frames;
                const auto now=std::chrono::steady_clock::now();
                if(now-fpsStart>=std::chrono::seconds(1)) {
                    fps.store(frames);
                    frames=0;
                    fpsStart=now;
                }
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
            if(shadowSampler) vkDestroySampler(device,shadowSampler,nullptr);
            if(descriptorSetLayout) vkDestroyDescriptorSetLayout(device,descriptorSetLayout,nullptr);
            if(uniformBuffer) vkDestroyBuffer(device,uniformBuffer,nullptr);
            if(uniformMemory) vkFreeMemory(device,uniformMemory,nullptr);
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
Java_com_bobdoors_rendererhost_NativeVulkan_start(JNIEnv* env,jclass,jobject surface,jobject assets,jfloatArray packed) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(gRenderer){gRenderer->stop();gRenderer.reset();}
    ANativeWindow* window=ANativeWindow_fromSurface(env,surface);
    if(!window) return env->NewStringUTF("Could not obtain ANativeWindow");
    AAssetManager* manager=AAssetManager_fromJava(env,assets);
    if(!manager){ANativeWindow_release(window);return env->NewStringUTF("Could not obtain AssetManager");}
    if(!packed){ANativeWindow_release(window);return env->NewStringUTF("Missing instance-scene data");}
    const jsize count=env->GetArrayLength(packed);
    if(count<=0||count%static_cast<jsize>(instance_scene::kStride)!=0) {
        ANativeWindow_release(window);
        return env->NewStringUTF("Invalid instance-scene record array");
    }
    std::vector<float> instanceData(static_cast<size_t>(count));
    env->GetFloatArrayRegion(packed,0,count,instanceData.data());
    if(env->ExceptionCheck()) {
        ANativeWindow_release(window);
        return nullptr;
    }
    try {
        gRenderer=std::make_unique<Renderer>(window,manager,std::move(instanceData));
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
Java_com_bobdoors_rendererhost_NativeVulkan_orbit(JNIEnv*,jclass,jfloat yawDelta,jfloat pitchDelta,jfloat zoomDelta) {
    std::lock_guard<std::mutex> lock(gMutex);
    if(gRenderer) gRenderer->orbit(yawDelta,pitchDelta,zoomDelta);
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

extern "C" JNIEXPORT jint JNICALL
Java_com_bobdoors_rendererhost_NativeVulkan_getFps(JNIEnv*,jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    return gRenderer ? gRenderer->fpsValue() : 0;
}
extern "C" JNIEXPORT jint JNICALL
Java_com_bobdoors_rendererhost_NativeVulkan_getMsaaSamples(JNIEnv*,jclass) {
    std::lock_guard<std::mutex> lock(gMutex);
    return gRenderer ? gRenderer->msaaSamples() : 0;
}
