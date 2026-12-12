// Dispatch the same seven-input sum as the direct Vulkan probe through WebGPU.
static void mapped(WGPUMapAsyncStatus status,WGPUStringView message,void *ptr,void *ignored) {
    *(WGPUMapAsyncStatus*)ptr=status;
    if(status!=WGPUMapAsyncStatus_Success)
        logline("Map failed %d %.*s",status,(int)message.length,message.data?message.data:"");
}

static bool check_storage(WGPUDevice d,WGPUQueue q) {
    static const char code[]=
        "@group(0) @binding(0) var<storage,read> a:array<u32>;"
        "@group(0) @binding(1) var<storage,read> b:array<u32>;"
        "@group(0) @binding(2) var<storage,read> c:array<u32>;"
        "@group(0) @binding(3) var<storage,read> d:array<u32>;"
        "@group(0) @binding(4) var<storage,read> e:array<u32>;"
        "@group(0) @binding(5) var<storage,read> f:array<u32>;"
        "@group(0) @binding(6) var<storage,read> g:array<u32>;"
        "@group(0) @binding(7) var<storage,read_write> dst:array<u32>;"
        "@compute @workgroup_size(64) fn main(@builtin(global_invocation_id) id:vec3u){"
        "let i=id.x;dst[i]=a[i]+b[i]+c[i]+d[i]+e[i]+f[i]+g[i];}";
    enum {N=960*720,BYTES=4*N};
    bool ok=false;
    WGPUBuffer buffers[8]={0},readback=NULL;
    WGPUShaderModule shader=NULL;
    WGPUComputePipeline pipeline=NULL;
    WGPUBindGroupLayout layout=NULL;
    WGPUBindGroup group=NULL;
    WGPUCommandEncoder enc=NULL;
    WGPUCommandBuffer cmd=NULL;
    WGPUMapAsyncStatus result=0;
    uint32_t *values=malloc(BYTES);
    CHECK(values);
    WGPUShaderSourceWGSL source=WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code=(WGPUStringView){code,sizeof code-1};
    WGPUShaderModuleDescriptor sd=WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    sd.nextInChain=&source.chain;
    shader=wgpuDeviceCreateShaderModule(d,&sd);
    CHECK(shader);
    WGPUComputePipelineDescriptor pd=WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
    pd.compute.module=shader;
    pd.compute.entryPoint=(WGPUStringView){"main",4};
    pipeline=wgpuDeviceCreateComputePipeline(d,&pd);
    CHECK(pipeline);
    layout=wgpuComputePipelineGetBindGroupLayout(pipeline,0);
    CHECK(layout);
    WGPUBindGroupEntry entries[8];
    WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size=BYTES;
    for(unsigned j=0;j<8;j++) {
        bd.usage=WGPUBufferUsage_Storage|(j==7?WGPUBufferUsage_CopySrc:WGPUBufferUsage_CopyDst);
        buffers[j]=wgpuDeviceCreateBuffer(d,&bd);
        CHECK(buffers[j]);
        if(j<7) {
            for(unsigned i=0;i<N;i++) values[i]=i+j;
            wgpuQueueWriteBuffer(q,buffers[j],0,values,BYTES);
        }
        entries[j]=(WGPUBindGroupEntry){.binding=j,.buffer=buffers[j],.size=BYTES};
    }
    bd.usage=WGPUBufferUsage_MapRead|WGPUBufferUsage_CopyDst;
    readback=wgpuDeviceCreateBuffer(d,&bd);
    CHECK(readback);
    WGPUBindGroupDescriptor gd=WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    gd.layout=layout;gd.entryCount=8;gd.entries=entries;
    group=wgpuDeviceCreateBindGroup(d,&gd);
    CHECK(group);
    enc=wgpuDeviceCreateCommandEncoder(d,NULL);
    CHECK(enc);
    WGPUComputePassDescriptor cd=WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    WGPUComputePassEncoder pass=wgpuCommandEncoderBeginComputePass(enc,&cd);
    wgpuComputePassEncoderSetPipeline(pass,pipeline);
    wgpuComputePassEncoderSetBindGroup(pass,0,group,0,NULL);
    wgpuComputePassEncoderDispatchWorkgroups(pass,N/64,1,1);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
    wgpuCommandEncoderCopyBufferToBuffer(enc,buffers[7],0,readback,0,BYTES);
    cmd=wgpuCommandEncoderFinish(enc,NULL);
    CHECK(cmd);
    wgpuQueueSubmit(q,1,&cmd);
    WGPUBufferMapCallbackInfo info=WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    info.callback=mapped;info.userdata1=&result;info.mode=WGPUCallbackMode_AllowSpontaneous;
    wgpuBufferMapAsync(readback,WGPUMapMode_Read,0,BYTES,info);
    wgpuDevicePoll(d,true,NULL);
    CHECK(result==WGPUMapAsyncStatus_Success);
    const uint32_t *out=wgpuBufferGetConstMappedRange(readback,0,BYTES);
    CHECK(out);
    for(unsigned i=0;i<N;i++) if(out[i]!=7*i+21) {
        logline("Mismatch %u got %u expected %u",i,out[i],7*i+21);
        goto cleanup;
    }
    logline("wgpu storage: 8 bindings, %u outputs verified",N);
    ok=true;
cleanup:
    if(result==WGPUMapAsyncStatus_Success) wgpuBufferUnmap(readback);
    if(cmd) wgpuCommandBufferRelease(cmd);
    if(enc) wgpuCommandEncoderRelease(enc);
    if(group) wgpuBindGroupRelease(group);
    if(layout) wgpuBindGroupLayoutRelease(layout);
    if(pipeline) wgpuComputePipelineRelease(pipeline);
    if(shader) wgpuShaderModuleRelease(shader);
    if(readback) wgpuBufferRelease(readback);
    for(unsigned i=0;i<8;i++) if(buffers[i]) wgpuBufferRelease(buffers[i]);
    free(values);
    return ok && !errors;
}
