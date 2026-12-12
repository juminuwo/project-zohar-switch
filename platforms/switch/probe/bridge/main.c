#ifdef __SWITCH__
#include <switch.h>
#endif
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "wgpu.h"
#include "card.h"

#ifdef __SWITCH__
extern WGPUSurface probeCreateSurface(WGPUInstance,void *);
extern void NX_NORETURN __libnx_exit(int rc);
extern void __real___nx_win_exit(void);
u32 __nx_nv_transfermem_size=16u<<20;
static int fd=-1;
static bool net;
#else
#include "host.h"
#endif
static FILE *logfile;
static unsigned errors;

static void logline(const char *fmt,...) {
    char line[384];
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(line,sizeof line,fmt,ap);
    va_end(ap);
    puts(line);
    fflush(stdout);
    if(logfile) {fprintf(logfile,"%s\n",line); fflush(logfile);}
}

#ifdef __SWITCH__
// Rust's local-exec TLS uses TPIDR_EL0. libnx maintains the same pointer in
// ThreadVars. See bevy-horizon/crates/bevy_horizon/src/compat.rs.
static void set_tls(void) {
    uintptr_t tp;
    __asm__ volatile("mrs %0,tpidrro_el0\nldr %0,[%0,#0x1f8]\nmsr tpidr_el0,%0"
                     : "=r"(tp)::"memory");
}
void userAppInit(void) {set_tls();}
typedef struct {ThreadFunc fn; void *arg;} Entry;
static void enter_thread(void *p) {
    set_tls();
    Entry e=*(Entry*)p;
    free(p);
    e.fn(e.arg);
}
extern Result __real_threadCreate(Thread*,ThreadFunc,void*,void*,size_t,int,int);
Result __wrap_threadCreate(Thread *t,ThreadFunc fn,void *arg,void *stack,size_t size,int prio,int cpu) {
    Entry *p=malloc(sizeof *p);
    if(!p) return MAKERESULT(Module_Libnx,LibnxError_OutOfMemory);
    *p=(Entry){fn,arg};
    Result r=__real_threadCreate(t,enter_thread,p,stack,size,prio,cpu);
    if(R_FAILED(r)) free(p);
    return r;
}
void __wrap___nx_win_exit(void) {
    __real___nx_win_exit();
    logline("Native window closed");
    if(logfile) fclose(logfile);
    if(fd>=0) close(fd);
    if(net) socketExit();
}
#endif
static void adapter_cb(WGPURequestAdapterStatus s,WGPUAdapter a,WGPUStringView msg,void *dst,void *unused) {
    logline("Adapter status %d %.*s",s,(int)msg.length,msg.data?msg.data:"");
    *(WGPUAdapter*)dst=a;
}
static void device_cb(WGPURequestDeviceStatus s,WGPUDevice d,WGPUStringView msg,void *dst,void *unused) {
    logline("Device status %d %.*s",s,(int)msg.length,msg.data?msg.data:"");
    *(WGPUDevice*)dst=d;
}
static void error_cb(WGPUDevice const *d,WGPUErrorType type,WGPUStringView msg,void *a,void *b) {
    logline("Device error %d %.*s",type,(int)msg.length,msg.data?msg.data:"");
    errors++;
}
#define CHECK(x) do {if(!(x)||errors){logline("Failed at %d: %s",__LINE__,#x);goto cleanup;}}while(0)
#include "compute.h"
static double ms(void) {return armTicksToNs(armGetSystemTick())/1e6;}
static bool run(void) {
    WGPUInstance inst=NULL;
    WGPUAdapter a=NULL;
    WGPUDevice d=NULL;
    WGPUSurface s=NULL;
    WGPUQueue q=NULL;
    WGPURenderPipeline pipeline=NULL;
    WGPUShaderModule shader=NULL;
    WGPUSurfaceCapabilities caps=WGPU_SURFACE_CAPABILITIES_INIT;
    bool configured=false,ok=false;
    logline("Creating wgpu-native instance");
    inst=wgpuCreateInstance(NULL);
    CHECK(inst);
    logline("Creating window surface");
    s=probeCreateSurface(inst,nwindowGetDefault());
    CHECK(s);
    WGPURequestAdapterOptions opt=WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    opt.compatibleSurface=s;
    opt.backendType=WGPUBackendType_Vulkan;
    WGPURequestAdapterCallbackInfo ac=WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    ac.callback=adapter_cb; ac.userdata1=&a; ac.mode=WGPUCallbackMode_AllowSpontaneous;
    wgpuInstanceRequestAdapter(inst,&opt,ac);
    CHECK(a);
    WGPULimits l=WGPU_LIMITS_INIT;
    CHECK(wgpuAdapterGetLimits(a,&l)==WGPUStatus_Success);
    logline("Adapter storage=%u invocations=%u X=%u range=%llu",l.maxStorageBuffersPerShaderStage,
        l.maxComputeInvocationsPerWorkgroup,l.maxComputeWorkgroupSizeX,(unsigned long long)l.maxStorageBufferBindingSize);
    CHECK(l.maxStorageBuffersPerShaderStage>=8 && l.maxComputeInvocationsPerWorkgroup>=64 && l.maxComputeWorkgroupSizeX>=64);
    WGPUDeviceDescriptor dd=WGPU_DEVICE_DESCRIPTOR_INIT;
    dd.uncapturedErrorCallbackInfo.callback=error_cb;
    WGPURequestDeviceCallbackInfo dc=WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dc.callback=device_cb; dc.userdata1=&d; dc.mode=WGPUCallbackMode_AllowSpontaneous;
    wgpuAdapterRequestDevice(a,&dd,dc);
    CHECK(d);
    q=wgpuDeviceGetQueue(d);
    CHECK(q);
    logline("Testing 8 storage bindings");
    CHECK(check_storage(d,q));
    CHECK(wgpuSurfaceGetCapabilities(s,a,&caps)==WGPUStatus_Success && caps.formatCount && caps.alphaModeCount);
    WGPUSurfaceConfiguration cfg=WGPU_SURFACE_CONFIGURATION_INIT;
    cfg.device=d; cfg.width=1280; cfg.height=720; cfg.format=caps.formats[0];
    cfg.alphaMode=caps.alphaModes[0]; cfg.presentMode=WGPUPresentMode_Fifo;
    cfg.usage=WGPUTextureUsage_RenderAttachment;
    logline("Configuring format %u",cfg.format);
    wgpuSurfaceConfigure(s,&cfg);
    configured=true;
    CHECK(!errors);
    logline("Compiling WGSL on console");
    WGPUShaderSourceWGSL src=WGPU_SHADER_SOURCE_WGSL_INIT;
    src.code=(WGPUStringView){(const char*)card_source,card_source_len};
    WGPUShaderModuleDescriptor desc=WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    desc.nextInChain=&src.chain;
    shader=wgpuDeviceCreateShaderModule(d,&desc);
    CHECK(shader);
    WGPUColorTargetState target=WGPU_COLOR_TARGET_STATE_INIT;
    target.format=cfg.format;
    WGPUFragmentState frag=WGPU_FRAGMENT_STATE_INIT;
    frag.module=shader; frag.entryPoint=(WGPUStringView){"fs",2};
    frag.targetCount=1; frag.targets=&target;
    WGPURenderPipelineDescriptor rd=WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rd.vertex.module=shader; rd.vertex.entryPoint=(WGPUStringView){"vs",2};
    rd.fragment=&frag;
    pipeline=wgpuDeviceCreateRenderPipeline(d,&rd);
    CHECK(pipeline);
    logline("Drawing through wgpu-native");
    double start=0,last=0,worst=0;
    unsigned slow=0;
    for(unsigned i=0;i<=360;i++){
        CHECK(appletMainLoop());
        WGPUSurfaceTexture st=WGPU_SURFACE_TEXTURE_INIT;
        wgpuSurfaceGetCurrentTexture(s,&st);
        if(!st.texture) logline("Acquire status %d",st.status);
        CHECK(st.texture);
        WGPUTextureView view=wgpuTextureCreateView(st.texture,NULL);
        WGPUCommandEncoder enc=wgpuDeviceCreateCommandEncoder(d,NULL);
        WGPURenderPassColorAttachment color=WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        color.view=view; color.loadOp=WGPULoadOp_Clear; color.storeOp=WGPUStoreOp_Store;
        color.clearValue=(WGPUColor){0,0,0,1};
        WGPURenderPassDescriptor pass=WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        pass.colorAttachmentCount=1; pass.colorAttachments=&color;
        WGPURenderPassEncoder p=wgpuCommandEncoderBeginRenderPass(enc,&pass);
        wgpuRenderPassEncoderSetViewport(p,160,0,960,720,0,1);
        wgpuRenderPassEncoderSetPipeline(p,pipeline);
        wgpuRenderPassEncoderDraw(p,3,1,0,i);
        wgpuRenderPassEncoderEnd(p);
        wgpuRenderPassEncoderRelease(p);
        WGPUCommandBuffer buf=wgpuCommandEncoderFinish(enc,NULL);
        wgpuQueueSubmit(q,1,&buf);
        WGPUStatus status=wgpuSurfacePresent(s);
        wgpuCommandBufferRelease(buf);
        wgpuCommandEncoderRelease(enc);
        wgpuTextureViewRelease(view);
        wgpuTextureRelease(st.texture);
        CHECK(status==WGPUStatus_Success);
        double now=ms();
        if(!i) start=now;
        else {double dt=now-last; if(dt>worst) worst=dt; if(dt>33.37) slow++;}
        last=now;
    }
    logline("360 present intervals: %.2f/s worst %.2f ms %u over 33.37 ms",360000./(last-start),worst,slow);
    ok=true;
cleanup:
    logline("Releasing wgpu resources");
    if(d) wgpuDevicePoll(d,true,NULL);
    if(pipeline) wgpuRenderPipelineRelease(pipeline);
    if(shader) wgpuShaderModuleRelease(shader);
    if(configured) wgpuSurfaceUnconfigure(s);
    if(caps.formats) wgpuSurfaceCapabilitiesFreeMembers(caps);
    if(q) wgpuQueueRelease(q);
    if(d) wgpuDeviceRelease(d);
    if(s) wgpuSurfaceRelease(s);
    if(a) wgpuAdapterRelease(a);
    if(inst) wgpuInstanceRelease(inst);
    return ok && !errors;
}
#ifdef __SWITCH__
int main(void) {
    net=R_SUCCEEDED(socketInitializeDefault());
    fd=net?nxlinkStdio():-1;
    logfile=fopen("sdmc:/gpu-probe.log","a");
    u64 total=0;
    svcGetInfo(&total,InfoType_TotalMemorySize,CUR_PROCESS_HANDLE,0);
    logline("GPU probe 0.6 wgpu-native total=%llu MiB",total>>20);
    bool ok=total>=(512ULL<<20) && run();
    logline("wgpu probe %s",ok?"PASS":"FAIL");
    __libnx_exit(0);
}
#endif
