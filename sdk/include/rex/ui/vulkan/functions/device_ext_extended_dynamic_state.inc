// VK_EXT_extended_dynamic_state functions (S4ep2-XBLA-nx): cull mode, front face, depth write and compare, and stencil
// operations are set per draw, so the pipelines do not carry them in their key (pipeline_cache.cpp,
// s4_dynamic_pipeline_state).
XE_UI_VULKAN_FUNCTION_PROMOTED(vkCmdSetCullModeEXT, vkCmdSetCullModeEXT)
XE_UI_VULKAN_FUNCTION_PROMOTED(vkCmdSetFrontFaceEXT, vkCmdSetFrontFaceEXT)
XE_UI_VULKAN_FUNCTION_PROMOTED(vkCmdSetDepthWriteEnableEXT, vkCmdSetDepthWriteEnableEXT)
XE_UI_VULKAN_FUNCTION_PROMOTED(vkCmdSetDepthCompareOpEXT, vkCmdSetDepthCompareOpEXT)
XE_UI_VULKAN_FUNCTION_PROMOTED(vkCmdSetStencilOpEXT, vkCmdSetStencilOpEXT)
