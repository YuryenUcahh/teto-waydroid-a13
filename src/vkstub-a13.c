/*
 * libvk2.so - Vulkan 1.4 entry-point stubs for Android 13 hosts.
 *
 * Teto's generated proxy libraries reference every Vulkan entry point that
 * the guest (A17) libvulkan.so exports. Android 13's libvulkan.so stops at
 * Vulkan 1.2/1.3 and lacks the Vulkan 1.4 core functions, so loading a proxy
 * with RTLD_NOW fails with "cannot locate symbol vkCmdBindDescriptorSets2"
 * and Teto aborts the whole process.
 *
 * These stubs satisfy the loader. They are only reachable if the guest asks
 * for Vulkan 1.4, which the host loader cannot advertise; VkResult-returning
 * functions report VK_ERROR_FEATURE_NOT_PRESENT and the void ones do nothing.
 *
 * Build:
 *   gcc -shared -fPIC -O2 -nostdlib -Wl,--build-id=none \
 *       -Wl,-soname,libvk2.so -o libvk2.so vkstub-a13.c
 */

#define VK_ERROR_FEATURE_NOT_PRESENT (-8)

#define VK_VOID_STUB(n) __attribute__((visibility("default"))) void n(void) {}
#define VK_RESULT_STUB(n) \
    __attribute__((visibility("default"))) int n(void) { \
        return VK_ERROR_FEATURE_NOT_PRESENT; \
    }

VK_VOID_STUB(vkCmdBindDescriptorSets2)
VK_VOID_STUB(vkCmdPushConstants2)
VK_VOID_STUB(vkCmdPushDescriptorSet)
VK_VOID_STUB(vkCmdPushDescriptorSet2)
VK_VOID_STUB(vkCmdPushDescriptorSetWithTemplate2)
VK_VOID_STUB(vkCmdSetRenderingAttachmentLocations)
VK_VOID_STUB(vkCmdSetRenderingInputAttachmentIndices)
VK_RESULT_STUB(vkCopyImageToImage)
VK_RESULT_STUB(vkCopyImageToMemory)
VK_RESULT_STUB(vkCopyMemoryToImage)
VK_VOID_STUB(vkGetDeviceImageSubresourceLayout)
VK_VOID_STUB(vkGetImageSubresourceLayout2)
VK_VOID_STUB(vkGetRenderingAreaGranularity)
VK_RESULT_STUB(vkMapMemory2)
VK_VOID_STUB(vkTransitionImageLayout)
VK_RESULT_STUB(vkUnmapMemory2)
