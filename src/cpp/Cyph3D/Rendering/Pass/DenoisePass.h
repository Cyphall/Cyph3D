#pragma once

#include <Cyph3D/Rendering/Pass/RenderPass.h>

#include <vk_oidn/vk_oidn.h>

namespace c3d
{
struct DenoisePassInput
{
	cgpu::ImagePtr lightImage;
};

struct DenoisePassOutput
{
	const cgpu::ImagePtr& lightImage;
};

class DenoisePass : public RenderPass<DenoisePassInput, DenoisePassOutput>
{
public:
	explicit DenoisePass(glm::uvec2 size, uint32_t layers);

private:
	cgpu::ImagePtr _outputImage;

	cgpu::BufferPtr _inputBuffer;
	cgpu::BufferPtr _outputBuffer;

	std::shared_ptr<std::optional<std::unique_ptr<vkoidn::Denoiser>>> _denoiser{std::make_shared<std::optional<std::unique_ptr<vkoidn::Denoiser>>>()};

	void createImage();
	void createBuffers();

	DenoisePassOutput onRender(cgpu::CommandRecorder& commandRecorder, DenoisePassInput& input) override;
	void onResize() override;
};
}
