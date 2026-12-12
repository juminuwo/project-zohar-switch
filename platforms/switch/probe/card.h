#include "vs.h"
#include "fs.h"

typedef struct {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkRenderPass pass;
    VkFramebuffer fb;
    VkPipelineLayout layout;
    VkPipeline pipeline;
    VkShaderModule shaders[2];
} Card;

static void destroy_card(VkDevice d, Card *c) {
    vkDestroyPipeline(d,c->pipeline,NULL);
    vkDestroyPipelineLayout(d,c->layout,NULL);
    for (int i=0;i<2;i++) vkDestroyShaderModule(d,c->shaders[i],NULL);
    vkDestroyFramebuffer(d,c->fb,NULL);
    vkDestroyRenderPass(d,c->pass,NULL);
    vkDestroyImageView(d,c->view,NULL);
    vkDestroyImage(d,c->image,NULL);
    vkFreeMemory(d,c->memory,NULL);
}

static int init_card(VkDevice d,VkPhysicalDevice gpu,Card *c) {
    VkFormat fmt=VK_FORMAT_R8G8B8A8_UNORM;
    VkImageCreateInfo ic={INFO(IMAGE_CREATE_INFO),.imageType=VK_IMAGE_TYPE_2D,.format=fmt,
        .extent={960,720,1},.mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,
        .usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    VK(vkCreateImage(d,&ic,NULL,&c->image));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(d,c->image,&req);
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(gpu,&mem);
    uint32_t i=0;
    for (;i<mem.memoryTypeCount;i++) if ((req.memoryTypeBits&(1u<<i)) &&
        (mem.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) break;
    CHECK(i<mem.memoryTypeCount);
    VkMemoryAllocateInfo alloc={INFO(MEMORY_ALLOCATE_INFO),.allocationSize=req.size,.memoryTypeIndex=i};
    VK(vkAllocateMemory(d,&alloc,NULL,&c->memory));
    VK(vkBindImageMemory(d,c->image,c->memory,0));
    VkImageViewCreateInfo vc={INFO(IMAGE_VIEW_CREATE_INFO),.image=c->image,.format=fmt,
        .viewType=VK_IMAGE_VIEW_TYPE_2D,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
    VK(vkCreateImageView(d,&vc,NULL,&c->view));
    VkAttachmentDescription color={.format=fmt,.samples=VK_SAMPLE_COUNT_1_BIT,
        .loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    VkAttachmentReference ref={0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,.colorAttachmentCount=1,.pColorAttachments=&ref};
    VkSubpassDependency dep={.srcSubpass=0,.dstSubpass=VK_SUBPASS_EXTERNAL,
        .srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,.dstStageMask=VK_PIPELINE_STAGE_TRANSFER_BIT,
        .srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT};
    VkRenderPassCreateInfo rp={INFO(RENDER_PASS_CREATE_INFO),.attachmentCount=1,.pAttachments=&color,
        .subpassCount=1,.pSubpasses=&sub,.dependencyCount=1,.pDependencies=&dep};
    VK(vkCreateRenderPass(d,&rp,NULL,&c->pass));
    VkFramebufferCreateInfo fb={INFO(FRAMEBUFFER_CREATE_INFO),.renderPass=c->pass,.attachmentCount=1,
        .pAttachments=&c->view,.width=960,.height=720,.layers=1};
    VK(vkCreateFramebuffer(d,&fb,NULL,&c->fb));
    VkPipelineLayoutCreateInfo layout={INFO(PIPELINE_LAYOUT_CREATE_INFO)};
    VK(vkCreatePipelineLayout(d,&layout,NULL,&c->layout));
    VkPipelineShaderStageCreateInfo stages[2];
    for (i=0;i<2;i++) {
        VkShaderModuleCreateInfo sc={INFO(SHADER_MODULE_CREATE_INFO),.codeSize=i?sizeof fs_code:sizeof vs_code,
            .pCode=i?fs_code:vs_code};
        VK(vkCreateShaderModule(d,&sc,NULL,&c->shaders[i]));
        stages[i]=(VkPipelineShaderStageCreateInfo){INFO(PIPELINE_SHADER_STAGE_CREATE_INFO),
            .stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT,.module=c->shaders[i],.pName=i?"fs":"vs"};
    }
    VkPipelineVertexInputStateCreateInfo vi={INFO(PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)};
    VkPipelineInputAssemblyStateCreateInfo ia={INFO(PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO),.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport viewport={0,0,960,720,0,1};
    VkRect2D rect={{0,0},{960,720}};
    VkPipelineViewportStateCreateInfo vp={INFO(PIPELINE_VIEWPORT_STATE_CREATE_INFO),.viewportCount=1,.pViewports=&viewport,.scissorCount=1,.pScissors=&rect};
    VkPipelineRasterizationStateCreateInfo rs={INFO(PIPELINE_RASTERIZATION_STATE_CREATE_INFO),.lineWidth=1};
    VkPipelineMultisampleStateCreateInfo ms={INFO(PIPELINE_MULTISAMPLE_STATE_CREATE_INFO),.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState mask={.colorWriteMask=15};
    VkPipelineColorBlendStateCreateInfo blend={INFO(PIPELINE_COLOR_BLEND_STATE_CREATE_INFO),.attachmentCount=1,.pAttachments=&mask};
    VkGraphicsPipelineCreateInfo gc={INFO(GRAPHICS_PIPELINE_CREATE_INFO),.stageCount=2,.pStages=stages,
        .pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vp,.pRasterizationState=&rs,
        .pMultisampleState=&ms,.pColorBlendState=&blend,.layout=c->layout,.renderPass=c->pass};
    VK(vkCreateGraphicsPipelines(d,VK_NULL_HANDLE,1,&gc,NULL,&c->pipeline));
    return 0;
cleanup:
    return 1;
}

static void draw_card(VkCommandBuffer cmd,Card *c,unsigned frame) {
    VkRenderPassBeginInfo begin={INFO(RENDER_PASS_BEGIN_INFO),.renderPass=c->pass,
        .framebuffer=c->fb,.renderArea={{0,0},{960,720}}};
    vkCmdBeginRenderPass(cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,c->pipeline);
    vkCmdDraw(cmd,3,1,0,frame);
    vkCmdEndRenderPass(cmd);
}

// Check opposite positions of the orbit marker via the existing mapped buffer.
static int verify_card(VkQueue queue,VkCommandBuffer cmd,Card *c,VkBuffer buf,uint32_t *pixels) {
    for (unsigned frame=0;frame<=60;frame+=60) {
        VkCommandBufferBeginInfo begin={INFO(COMMAND_BUFFER_BEGIN_INFO)};
        VK(vkBeginCommandBuffer(cmd,&begin));
        draw_card(cmd,c,frame);
        VkBufferImageCopy copy={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={960,720,1}};
        vkCmdCopyImageToBuffer(cmd,c->image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buf,1,&copy);
        VkMemoryBarrier bar={INFO(MEMORY_BARRIER),.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&bar,0,NULL,0,NULL);
        VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit={INFO(SUBMIT_INFO),.commandBufferCount=1,.pCommandBuffers=&cmd};
        VK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
        VK(vkQueueWaitIdle(queue));
        unsigned left=pixels[360*960+250]&255, right=pixels[360*960+710]&255;
        report("WGSL frame %u red samples %u %u",frame,left,right);
        CHECK(frame ? (left>240 && right<40) : (right>240 && left<40));
    }
    VK(vkResetCommandBuffer(cmd,0));
    return 0;
cleanup:
    return 1;
}
