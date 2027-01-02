#pragma once

#include <CyphGPU/Device.hpp>
#include <memory>
#include <vk_oidn/vk_oidn.h>

namespace c3d
{
class DenoiserContext
{
public:
	DenoiserContext();

	[[nodiscard]]
	static const cgpu::Device::CapabilityDesc& getCapability();

	[[nodiscard]]
	vkoidn::Context& getContext();

private:
	std::unique_ptr<vkoidn::Context> _context;
};
}
