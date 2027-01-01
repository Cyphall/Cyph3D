#pragma once

#include <Cyph3D/Rendering/Pass/RenderPass.h>

namespace c3d
{
struct ExposurePassInput
{
	const cgpu::ImagePtr& lightImage;
	float exposure;
};

struct ExposurePassOutput
{
	const cgpu::ImagePtr& lightImage;
};

class ExposurePass : public RenderPass<ExposurePassInput, ExposurePassOutput>
{
public:
	explicit ExposurePass(glm::uvec2 size, uint32_t layers);

private:
	cgpu::ComputeShaderStatePtr _computeShaderState;

	void createPipelineState();

	ExposurePassOutput onRender(cgpu::CommandRecorder& commandRecorder, ExposurePassInput& input) override;
};
}
