#include "ExposurePass.h"

#include <Cyph3D/Engine.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>

#include <CyphGPU/ComputePassContext.hpp>
#include <CyphGPU/ComputeShaderState.hpp>

c3d::ExposurePass::ExposurePass(glm::uvec2 size, uint32_t layers):
	RenderPass(size, layers, "Exposure pass")
{
	createPipelineState();
}

c3d::ExposurePassOutput c3d::ExposurePass::onRender(cgpu::CommandRecorder& commandRecorder, ExposurePassInput& input)
{
	commandRecorder.computePass({
		.callback = [&](cgpu::ComputePassContext& ctx) {
			using namespace cgpu::shader_types;
			struct
			{
				uint2 u_size;
				float u_exposure;

				RWTexture2D<>::Handle u_image;
			} parameters{};

			parameters.u_size = _size;
			parameters.u_exposure = input.exposure;

			for (uint32_t layer = 0; layer < _layers; layer++)
			{
				parameters.u_image = ctx.getStorageImageDescriptor(input.lightImage, cgpu::StorageAccess::eReadWrite, {.layers = {{layer, 1}}});
				ctx.dispatchThreads(_computeShaderState, {_size, 1}, {8, 8, 1}, parameters);
			}
		},
	});

	return {
		.lightImage = input.lightImage,
	};
}

void c3d::ExposurePass::createPipelineState()
{
	_computeShaderState = cgpu::ComputeShaderState::create(
		Engine::getDeviceSession(),
		{
			.compute_shader = {.source = "Cyph3D/post-processing/exposure/exposure.slang"},
		}
	);
}
