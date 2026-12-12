#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#define VK_USE_PLATFORM_VI_NN
// Leave process memory outside the C heap for NVK's allocations.
size_t __nx_heap_size = 128u << 20;
u32 __nx_nv_transfermem_size = 16u << 20;
static FILE *sd;
#endif
#include <vulkan/vulkan.h>
#include "compute.h"

static void report(const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    puts(line);
    fflush(stdout);
#ifdef __SWITCH__
    if (sd) { fprintf(sd,"%s\n",line); fflush(sd); }
#endif
}

#define VK(call) do { VkResult result = (call); if (result != VK_SUCCESS) { \
    report("FAIL %s returned %d", #call, result); goto cleanup; } } while (0)
#define CHECK(test) do { if (!(test)) { report("FAIL %s", #test); goto cleanup; } } while (0)
#define INFO(type) .sType = VK_STRUCTURE_TYPE_##type
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#include "card.h"

static double now_ms(void) {
#ifdef __SWITCH__
    return armTicksToNs(armGetSystemTick()) / 1e6;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

#ifdef __SWITCH__
#include "present.h"

#ifdef __SWITCH__
// The libnx build in switch-dev calls this hook before unmounting the SD.
// Keep both log sinks alive through the window and VI service teardown.
static int log_fd=-1;
static bool socket_ready;
extern void __real___nx_win_exit(void);
extern void NX_NORETURN __libnx_exit(int rc);
void __wrap___nx_win_exit(void) {
    report("Exit: closing native window");
    __real___nx_win_exit();
    report("Exit: native window closed");
    if (sd) {
        fclose(sd);
        sd=NULL;
    }
    report("Exit: SD log closed; disconnecting NXlink");
    if (log_fd>=0) close(log_fd);
    if (socket_ready) socketExit();
}
#endif
#endif

static int probe(void) {
    int rc = 1;
    Card card={0};
    VkInstance instance = VK_NULL_HANDLE;
    VkDevice dev = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkPipelineLayout pl = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkShaderModule shader = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkCommandPool cmds = VK_NULL_HANDLE;
    VkFence done = VK_NULL_HANDLE;
    void *mapped = NULL;
    VkApplicationInfo app = {INFO(APPLICATION_INFO), .pApplicationName="gpu-probe", .apiVersion=VK_API_VERSION_1_1};
    VkInstanceCreateInfo ic = {INFO(INSTANCE_CREATE_INFO), .pApplicationInfo=&app};
#ifdef __SWITCH__
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    const char *ext[] = {VK_KHR_SURFACE_EXTENSION_NAME,VK_NN_VI_SURFACE_EXTENSION_NAME};
    ic.enabledExtensionCount = COUNT(ext);
    ic.ppEnabledExtensionNames = ext;
#endif
    report("Creating Vulkan instance");
    VK(vkCreateInstance(&ic,NULL,&instance));
    uint32_t count = 0;
    VK(vkEnumeratePhysicalDevices(instance,&count,NULL));
    CHECK(count && count <= 16);
    VkPhysicalDevice gpus[16];
    VK(vkEnumeratePhysicalDevices(instance,&count,gpus));
    VkPhysicalDevice gpu = gpus[0];
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu,&props);
    VkPhysicalDeviceLimits l = props.limits;
    report("%s Vulkan %u.%u.%u",props.deviceName,VK_VERSION_MAJOR(props.apiVersion),
        VK_VERSION_MINOR(props.apiVersion),VK_VERSION_PATCH(props.apiVersion));
    report("storage/stage=%u workgroup=%u X=%u groupsX=%u range=%u",
        l.maxPerStageDescriptorStorageBuffers,l.maxComputeWorkGroupInvocations,
        l.maxComputeWorkGroupSize[0],l.maxComputeWorkGroupCount[0],l.maxStorageBufferRange);
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(gpu,&mem);
    for (unsigned i=0; i<mem.memoryHeapCount; i++)
        report("Heap %u size=%llu MiB flags=%u",i,(unsigned long long)(mem.memoryHeaps[i].size>>20),mem.memoryHeaps[i].flags);
#ifdef __SWITCH__
    VkViSurfaceCreateInfoNN vi = {INFO(VI_SURFACE_CREATE_INFO_NN), .window=nwindowGetDefault()};
    VK(vkCreateViSurfaceNN(instance,&vi,NULL,&surface));
    VkSurfaceCapabilitiesKHR caps;
    VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu,surface,&caps));
    report("VI surface extent %ux%u images %u..%u",caps.currentExtent.width,caps.currentExtent.height,
        caps.minImageCount,caps.maxImageCount);
#endif
    VkQueueFamilyProperties families[32];
    count=COUNT(families);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,families);
    unsigned family=0;
    for (;family<count;family++) {
        VkQueueFlags flags=VK_QUEUE_COMPUTE_BIT|VK_QUEUE_GRAPHICS_BIT;
        if ((families[family].queueFlags & flags)!=flags) continue;
#ifdef __SWITCH__
        VkBool32 present=VK_FALSE;
        VK(vkGetPhysicalDeviceSurfaceSupportKHR(gpu,family,surface,&present));
        if (!present) continue;
#endif
        break;
    }
    CHECK(family<count);
    CHECK(l.maxPerStageDescriptorStorageBuffers>=8 && l.maxComputeWorkGroupSize[0]>=64 &&
          l.maxComputeWorkGroupInvocations>=64);
    float priority=1;
    VkDeviceQueueCreateInfo qi = {INFO(DEVICE_QUEUE_CREATE_INFO),.queueFamilyIndex=family,
        .queueCount=1,.pQueuePriorities=&priority};
    VkDeviceCreateInfo dc = {INFO(DEVICE_CREATE_INFO),.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
#ifdef __SWITCH__
    const char *swap=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    dc.enabledExtensionCount=1;
    dc.ppEnabledExtensionNames=&swap;
#endif
    VK(vkCreateDevice(gpu,&dc,NULL,&dev));
    VkQueue queue;
    vkGetDeviceQueue(dev,family,0,&queue);
    enum { N=960*720, BYTES=N*sizeof(uint32_t) };
    CHECK(l.maxStorageBufferRange>=BYTES && l.maxComputeWorkGroupCount[0]>=N/64);
    CHECK(BYTES%l.minStorageBufferOffsetAlignment==0);
    VkBufferCreateInfo bc={INFO(BUFFER_CREATE_INFO),.size=8*BYTES,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VK(vkCreateBuffer(dev,&bc,NULL,&buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(dev,buffer,&req);
    unsigned type=0;
    VkMemoryPropertyFlags flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (;type<mem.memoryTypeCount;type++)
        if ((req.memoryTypeBits & (1u<<type)) && (mem.memoryTypes[type].propertyFlags & flags)==flags) break;
    CHECK(type<mem.memoryTypeCount);
    VkMemoryAllocateInfo alloc={INFO(MEMORY_ALLOCATE_INFO),.allocationSize=req.size,.memoryTypeIndex=type};
    VK(vkAllocateMemory(dev,&alloc,NULL,&memory));
    VK(vkBindBufferMemory(dev,buffer,memory,0));
    VK(vkMapMemory(dev,memory,0,VK_WHOLE_SIZE,0,&mapped));
    uint32_t *data=mapped;
    VkDescriptorSetLayoutBinding bindings[8];
    for (unsigned j=0;j<8;j++) {
        bindings[j]=(VkDescriptorSetLayoutBinding){.binding=j,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
            .descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
        for (unsigned i=0;i<N;i++) data[j*N+i]=j==7 ? 0 : i+j;
    }
    VkDescriptorSetLayoutCreateInfo lc={INFO(DESCRIPTOR_SET_LAYOUT_CREATE_INFO),.bindingCount=8,.pBindings=bindings};
    VK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&layout));
    VkDescriptorPoolSize size={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,8};
    VkDescriptorPoolCreateInfo pc={INFO(DESCRIPTOR_POOL_CREATE_INFO),.maxSets=1,.poolSizeCount=1,.pPoolSizes=&size};
    VK(vkCreateDescriptorPool(dev,&pc,NULL,&pool));
    VkDescriptorSetAllocateInfo sa={INFO(DESCRIPTOR_SET_ALLOCATE_INFO),.descriptorPool=pool,
        .descriptorSetCount=1,.pSetLayouts=&layout};
    VkDescriptorSet set;
    VK(vkAllocateDescriptorSets(dev,&sa,&set));
    for (unsigned j=0;j<8;j++) {
        VkDescriptorBufferInfo buf={buffer,j*BYTES,BYTES};
        VkWriteDescriptorSet write={INFO(WRITE_DESCRIPTOR_SET),.dstSet=set,.dstBinding=j,
            .descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&buf};
        vkUpdateDescriptorSets(dev,1,&write,0,NULL);
    }
    VkPipelineLayoutCreateInfo plc={INFO(PIPELINE_LAYOUT_CREATE_INFO),.setLayoutCount=1,.pSetLayouts=&layout};
    VK(vkCreatePipelineLayout(dev,&plc,NULL,&pl));
    VkShaderModuleCreateInfo sc={INFO(SHADER_MODULE_CREATE_INFO),.codeSize=sizeof compute_code,.pCode=compute_code};
    VK(vkCreateShaderModule(dev,&sc,NULL,&shader));
    VkComputePipelineCreateInfo cp={INFO(COMPUTE_PIPELINE_CREATE_INFO),.layout=pl,
        .stage={INFO(PIPELINE_SHADER_STAGE_CREATE_INFO),.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=shader,.pName="main"}};
    report("Compiling compute pipeline");
    VK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cp,NULL,&pipeline));
    VkCommandPoolCreateInfo poolinfo={INFO(COMMAND_POOL_CREATE_INFO),.queueFamilyIndex=family,
        .flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
    VK(vkCreateCommandPool(dev,&poolinfo,NULL,&cmds));
    VkCommandBufferAllocateInfo ca={INFO(COMMAND_BUFFER_ALLOCATE_INFO),.commandPool=cmds,.commandBufferCount=1};
    VkCommandBuffer cmd;
    VK(vkAllocateCommandBuffers(dev,&ca,&cmd));
    VkFenceCreateInfo fc={INFO(FENCE_CREATE_INFO)};
    VK(vkCreateFence(dev,&fc,NULL,&done));
    const unsigned sizes[]={512*448,640*480,N};
    for (unsigned s=0;s<COUNT(sizes);s++) {
        unsigned n=sizes[s];
        VkCommandBufferBeginInfo begin={INFO(COMMAND_BUFFER_BEGIN_INFO)};
        VK(vkBeginCommandBuffer(cmd,&begin));
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,NULL);
        vkCmdDispatch(cmd,n/64,1,1);
        VkMemoryBarrier barrier={INFO(MEMORY_BARRIER),.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,
            .dstAccessMask=VK_ACCESS_HOST_READ_BIT};
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
            0,1,&barrier,0,NULL,0,NULL);
        VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit={INFO(SUBMIT_INFO),.commandBufferCount=1,.pCommandBuffers=&cmd};
        double ms=0;
        for (unsigned pass=0;pass<11;pass++) {
            VK(vkResetFences(dev,1,&done));
            double start=now_ms();
            VK(vkQueueSubmit(queue,1,&submit,done));
            VkResult wait=vkWaitForFences(dev,1,&done,VK_TRUE,5000000000ULL);
            if (wait!=VK_SUCCESS) {
                report("Fence wait failed %d; terminating without recycling pending resources",wait);
                return 1;
            }
            if (pass) ms+=now_ms()-start;
        }
        for (unsigned i=0;i<n;i++) {
            if (data[7*N+i]!=7*i+21) {
                report("Mismatch at %u: %u expected %u",i,data[7*N+i],7*i+21);
                goto cleanup;
            }
        }
        report("%u values verified; mean submit + wait %.3f ms",n,ms/10);
    }
    report("Creating WGSL graphics pipeline");
    CHECK(init_card(dev,gpu,&card)==0);
    CHECK(verify_card(queue,cmd,&card,buffer,data)==0);
#ifdef __SWITCH__
    CHECK(present_frame(gpu,dev,queue,cmd,surface,caps,&card)==0);
#endif
    rc=0;
cleanup:
    if (dev) {
        report("Shutdown: waiting for device");
        VkResult idle=vkDeviceWaitIdle(dev);
        if (idle!=VK_SUCCESS) {report("Device wait failed %d",idle);rc=1;}
        report("Shutdown: compute objects");
        vkDestroyFence(dev,done,NULL);
        vkDestroyCommandPool(dev,cmds,NULL);
        destroy_card(dev,&card);
        vkDestroyPipeline(dev,pipeline,NULL);
        vkDestroyShaderModule(dev,shader,NULL);
        vkDestroyPipelineLayout(dev,pl,NULL);
        vkDestroyDescriptorPool(dev,pool,NULL);
        vkDestroyDescriptorSetLayout(dev,layout,NULL);
        report("Shutdown: buffer and memory");
        if (mapped) vkUnmapMemory(dev,memory);
        vkDestroyBuffer(dev,buffer,NULL);
        vkFreeMemory(dev,memory,NULL);
        report("Shutdown: device");
        vkDestroyDevice(dev,NULL);
    }
#ifdef __SWITCH__
    report("Shutdown: VI surface");
    if (surface) vkDestroySurfaceKHR(instance,surface,NULL);
#endif
    report("Shutdown: instance");
    if (instance) vkDestroyInstance(instance,NULL);
    report("Shutdown: Vulkan released");
    return rc;
}

int main(void) {
#ifdef __SWITCH__
    socket_ready=R_SUCCEEDED(socketInitializeDefault());
    log_fd=socket_ready ? nxlinkStdio() : -1;
    sd=fopen("sdmc:/gpu-probe.log","a");
    u64 total=0,used=0;
    svcGetInfo(&total,InfoType_TotalMemorySize,CUR_PROCESS_HANDLE,0);
    svcGetInfo(&used,InfoType_UsedMemorySize,CUR_PROCESS_HANDLE,0);
    report("GPU probe 0.4 process total=%llu MiB reserved or used=%llu MiB heap override=%u",total>>20,used>>20,(unsigned)envHasHeapOverride());
    int rc=1;
    if (total<(512ULL<<20)) report("Open Sphaira in full application mode");
    else rc=probe();
    report("GPU probe %s; entering libnx shutdown",rc?"FAIL":"PASS");
    __libnx_exit(0);
#else
    return probe();
#endif
}
