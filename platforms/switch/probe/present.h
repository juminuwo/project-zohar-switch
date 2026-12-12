// Serialize submissions so the test measures a complete acquire/draw/present cycle.
static int present_frame(VkPhysicalDevice gpu, VkDevice dev, VkQueue queue,
                         VkCommandBuffer cmd, VkSurfaceKHR surface,
                         VkSurfaceCapabilitiesKHR caps,Card *card) {
    int rc=1;
    VkSwapchainKHR chain=VK_NULL_HANDLE;
    VkFence ready=VK_NULL_HANDLE;
    uint32_t count=0;
    VkSurfaceFormatKHR formats[64];
    VK(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&count,NULL));
    CHECK(count && count<=COUNT(formats));
    VK(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&count,formats));
    VkSurfaceFormatKHR format=formats[0];
    if (format.format==VK_FORMAT_UNDEFINED) format.format=VK_FORMAT_R8G8B8A8_UNORM;
    VkExtent2D extent=caps.currentExtent;
    if (extent.width==UINT32_MAX) extent=(VkExtent2D){1280,720};
    CHECK(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    VkSwapchainCreateInfoKHR ci={
        INFO(SWAPCHAIN_CREATE_INFO_KHR),.surface=surface,
        .minImageCount=caps.minImageCount<3 && (!caps.maxImageCount || caps.maxImageCount>=3)
                       ? 3 : caps.minImageCount,
        .imageFormat=format.format,.imageColorSpace=format.colorSpace,.imageExtent=extent,
        .imageArrayLayers=1,.imageUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .preTransform=caps.currentTransform,
        .compositeAlpha=caps.supportedCompositeAlpha & (0u-caps.supportedCompositeAlpha),
        .presentMode=VK_PRESENT_MODE_FIFO_KHR,.clipped=VK_TRUE};
    CHECK(extent.width==1280 && extent.height==720 && format.format==VK_FORMAT_R8G8B8A8_UNORM);
    report("Presenting WGSL orbit %ux%u format=%u",extent.width,extent.height,format.format);
    VK(vkCreateSwapchainKHR(dev,&ci,NULL,&chain));
    VkImage images[16];
    count=COUNT(images);
    VK(vkGetSwapchainImagesKHR(dev,chain,&count,images));
    VkFenceCreateInfo fc={INFO(FENCE_CREATE_INFO)};
    VK(vkCreateFence(dev,&fc,NULL,&ready));
    double start=0,previous=0,worst=0;
    unsigned slow=0;
    for (unsigned frame=0;frame<=360;frame++) {
        CHECK(appletMainLoop());
        VK(vkResetFences(dev,1,&ready));
        uint32_t index;
        VkResult result=vkAcquireNextImageKHR(dev,chain,5000000000ULL,VK_NULL_HANDLE,ready,&index);
        CHECK(result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR);
        VK(vkWaitForFences(dev,1,&ready,VK_TRUE,UINT64_MAX));
        CHECK(index<count);
        VkCommandBufferBeginInfo begin={INFO(COMMAND_BUFFER_BEGIN_INFO)};
        VK(vkBeginCommandBuffer(cmd,&begin));
        draw_card(cmd,card,frame);
        VkImageMemoryBarrier b={INFO(IMAGE_MEMORY_BARRIER),.image=images[index],
            .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
            .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,
            .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
            0,0,NULL,0,NULL,1,&b);
        VkClearColorValue black={.float32={0,0,0,1}};
        vkCmdClearColorImage(cmd,b.image,b.newLayout,&black,1,&b.subresourceRange);
        b.oldLayout=b.newLayout;
        b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
            0,0,NULL,0,NULL,1,&b);
        VkImageCopy region={.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},
            .dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.dstOffset={160,0,0},.extent={960,720,1}};
        vkCmdCopyImage(cmd,card->image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,b.image,b.newLayout,1,&region);
        b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        b.srcAccessMask=b.dstAccessMask;
        b.dstAccessMask=0;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
            0,0,NULL,0,NULL,1,&b);
        VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit={INFO(SUBMIT_INFO),.commandBufferCount=1,.pCommandBuffers=&cmd};
        VK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
        VK(vkQueueWaitIdle(queue));
        VkPresentInfoKHR pi={INFO(PRESENT_INFO_KHR),.swapchainCount=1,.pSwapchains=&chain,.pImageIndices=&index};
        result=vkQueuePresentKHR(queue,&pi);
        CHECK(result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR);
        VK(vkQueueWaitIdle(queue));
        double now=now_ms();
        if (!frame) start=now;
        else {
            double delta=now-previous;
            if (delta>worst) worst=delta;
            if (delta>33.37) slow++;
        }
        previous=now;
    }
    report("360 present intervals: %.2f per second, worst %.2f ms, %u over 33.37 ms",
           360000.0/(previous-start),worst,slow);
    report("Shutdown: reset presentation commands");
    VK(vkResetCommandBuffer(cmd,0));
    rc=0;
cleanup:
    report("Shutdown: presentation fence");
    vkDestroyFence(dev,ready,NULL);
    report("Shutdown: swapchain");
    if (chain) vkDestroySwapchainKHR(dev,chain,NULL);
    report("Shutdown: swapchain released");
    return rc;
}
