#include "ToneMappingPass.h"

#include <Cyph3D/Engine.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>

#include <CyphGPU/ComputePassContext.hpp>
#include <CyphGPU/ComputeShaderState.hpp>

c3d::ToneMappingPass::ToneMappingPass(glm::uvec2 size, uint32_t layers):
	RenderPass(size, layers, "Tone mapping pass")
{
	createPipelineState();
	createImage();
}

c3d::ToneMappingPassOutput c3d::ToneMappingPass::onRender(cgpu::CommandRecorder& commandRecorder, ToneMappingPassInput& input)
{
	commandRecorder.computePass({
		.callback = [&](cgpu::ComputePassContext& ctx) {
			using namespace cgpu::shader_types;
			struct
			{
				uint2 u_size;

				Texture2D<>::Handle u_srcImage;
				WTexture2D<>::Handle u_dstImage;
			} parameters{};

			parameters.u_size = _size;

			for (uint32_t layer = 0; layer < _layers; layer++)
			{
				parameters.u_srcImage = ctx.getSampledImageDescriptor(input.lightImage, {.layers = {{layer, 1}}});
				parameters.u_dstImage = ctx.getStorageImageDescriptor(_outputImage, cgpu::StorageAccess::eWriteonly, {.layers = {{layer, 1}}});
				ctx.dispatchThreads(_computeShaderState, {_size, 1}, {8, 8, 1}, parameters);
			}
		},
	});

	return {
		.colorImage = _outputImage,
	};
}

void c3d::ToneMappingPass::onResize()
{
	createImage();
}

void c3d::ToneMappingPass::createPipelineState()
{
	_computeShaderState = cgpu::ComputeShaderState::create(
		Engine::getDeviceSession(),
		{
			.compute_shader = {.source = "Cyph3D/post-processing/tone mapping/tone mapping.slang"},
		}
	);
}

void c3d::ToneMappingPass::createImage()
{
	_outputImage = cgpu::Image::create(
		Engine::getDeviceSession(),
		{
			.name = "Tone mapping output image",
			.format = SceneRenderer::FINAL_COLOR_FORMAT,
			.extent = {_size, 1},
			.usages =
				vk::ImageUsageFlagBits2KHR::eStorage |
				vk::ImageUsageFlagBits2KHR::eSampled |
				vk::ImageUsageFlagBits2KHR::eTransferSrc,
			.layers = _layers,
		}
	);
}
