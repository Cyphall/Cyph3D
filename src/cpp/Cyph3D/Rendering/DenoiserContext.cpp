#include "DenoiserContext.h"

#include <Cyph3D/Engine.h>

#include <CyphGPU/ContextSession.hpp>
#include <CyphGPU/Device.hpp>
#include <CyphGPU/DeviceSession.hpp>
#include <CyphGPU/DynamicFeatureChain.hpp>
#include <ranges>

c3d::DenoiserContext::DenoiserContext()
{
	const auto& deviceSession = Engine::getDeviceSession();

	std::vector<const char*> extensions = {
		std::from_range,
		getCapability().extensions | std::views::transform([](const auto& ext) { return ext.c_str(); }),
	};

	vkoidn::ContextCreateInfo info;
	info.instance = deviceSession->getDevice()->getContextSession()->getHandle();
	info.physicalDevice = deviceSession->getDevice()->getHandle();
	info.device = deviceSession->getHandle();
	info.getInstanceProcAddr = deviceSession->getDevice()->getContextSession()->getDispatcher().vkGetInstanceProcAddr;
	info.getDeviceProcAddr = deviceSession->getDispatcher().vkGetDeviceProcAddr;
	info.enabledExtensions = extensions.data();
	info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
	info.pipelineCache = nullptr;
	info.allocator = nullptr;

	vkoidn::Context::create(info, _context);
}

const cgpu::Device::CapabilityDesc& c3d::DenoiserContext::getCapability()
{
	// Copied from caps at https://github.com/nvpro-samples/vk_oidn/blob/602cca32f39d6aedbb67ed640ba62da9c5c56905/src/vk_oidn.cpp#L22-L77
	// Image-views-related stuff is disabled.
	static const cgpu::Device::CapabilityDesc cap{
		.extensions = {
			// vk::KHRPushDescriptorExtensionName,
			vk::KHRCooperativeMatrixExtensionName,
		},
		.feature_callback = [](cgpu::DynamicFeatureChain& chain) {
			{
				auto& features = chain.get<vk::PhysicalDeviceFeatures2>();
				features.features.shaderInt64 = vk::True;
				features.features.shaderInt16 = vk::True;
				// features.features.shaderStorageImageReadWithoutFormat = vk::True; // image view inputs/outputs
				features.features.shaderStorageImageWriteWithoutFormat = vk::True;
			}
			{
				auto& features = chain.get<vk::PhysicalDeviceVulkan11Features>();
				features.storageBuffer16BitAccess = vk::True;
			}
			{
				auto& features = chain.get<vk::PhysicalDeviceVulkan12Features>();
				features.bufferDeviceAddress = vk::True;
				features.shaderFloat16 = vk::True;
				features.shaderInt8 = vk::True; // viewport filters
				features.vulkanMemoryModel = vk::True;
				features.vulkanMemoryModelDeviceScope = vk::True;
			}
			{
				auto& features = chain.get<vk::PhysicalDeviceVulkan13Features>();
				features.maintenance4 = vk::True; // workgroup size from a specialization constant
				features.subgroupSizeControl = vk::True;
				features.computeFullSubgroups = vk::True;
			}
			{
				auto& features = chain.get<vk::PhysicalDeviceCooperativeMatrixFeaturesKHR>();
				features.cooperativeMatrix = vk::True;
			}
		}
	};

	return cap;
}

vkoidn::Context& c3d::DenoiserContext::getContext()
{
	return *_context;
}
