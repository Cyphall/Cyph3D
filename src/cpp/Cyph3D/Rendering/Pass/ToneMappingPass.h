#pragma once

#include <Cyph3D/Rendering/Pass/RenderPass.h>

namespace c3d
{
class Camera;

struct ToneMappingPassInput
{
	const cgpu::ImagePtr& lightImage;
	const cgpu::ImagePtr& outColorImage;
};

struct ToneMappingPassOutput
{
};

class ToneMappingPass : public RenderPass<ToneMappingPassInput, ToneMappingPassOutput>
{
public:
	explicit ToneMappingPass(glm::uvec2 size, uint32_t layers);

private:
	cgpu::ComputeShaderStatePtr _computeShaderState;

	void createPipelineState();

	ToneMappingPassOutput onRender(cgpu::CommandRecorder& commandRecorder, ToneMappingPassInput& input) override;
};
}
