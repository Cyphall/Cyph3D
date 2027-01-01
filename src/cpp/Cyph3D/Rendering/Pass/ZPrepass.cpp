#include "ZPrepass.h"

#include <Cyph3D/Asset/RuntimeAsset/MeshAsset.h>
#include <Cyph3D/Engine.h>
#include <Cyph3D/Helper/FileHelper.h>
#include <Cyph3D/Rendering/RenderRegistry.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>
#include <Cyph3D/Rendering/VertexData.h>
#include <Cyph3D/Scene/Transform.h>

#include <CyphGPU/FragmentOutputState.hpp>
#include <CyphGPU/FragmentShaderState.hpp>
#include <CyphGPU/GraphicsPassContext.hpp>
#include <CyphGPU/PreRasterizationShaderState.hpp>
#include <CyphGPU/VertexInputState.hpp>

c3d::ZPrepass::ZPrepass(glm::uvec2 size, uint32_t layers):
	RenderPass(size, layers, "Z prepass")
{
	createImage();
	createPipelineStates();
}

c3d::ZPrepassOutput c3d::ZPrepass::onRender(cgpu::CommandRecorder& commandRecorder, ZPrepassInput& input)
{
	std::optional<cgpu::CommandRecorder::GraphicsPassParams::DepthStencilAttachment::Resolve> resolve;
	if (input.outDepthImage)
	{
		resolve = {{
			.image = *input.outDepthImage,
		}};
	}

	commandRecorder.graphicsPass({
		.layer_mode = cgpu::CommandRecorder::GraphicsPassParams::MultiviewMask{(1u << _layers) - 1},
		.depth_stencil_attachment = {{
			.image = _multisampledDepthImage,
			.load_op = vk::AttachmentLoadOp::eClear,
			.store_op = vk::AttachmentStoreOp::eStore,
			.clear_depth_value = 1.0f,
			.resolve = resolve,
		}},
		.callback = [&](cgpu::GraphicsPassContext& ctx) {
			ctx.bindPipelineStates(
				_vertexInputState,
				_preRasterizationShaderState,
				_fragmentShaderState,
				_fragmentOutputState
			);

			std::array<glm::mat4, 2> vpMatrices;
			for (uint32_t layer = 0; layer < _layers; layer++)
			{
				vpMatrices[layer] = input.projectionMatrices[layer] * input.viewMatrices[layer];
			}

			for (const ModelRenderer::RenderData& model : input.registry.getModelRenderRequests())
			{
				ctx.bindIndexBuffer(model.mesh.getIndexBuffer(), model.mesh.getIndexType());

				using namespace cgpu::shader_types;
				struct
				{
					PositionVertexData* u_vertexList;

					float4x4 u_mvpMatrices[2];
				} parameters{};

				parameters.u_vertexList = ctx.getBufferDevicePtr<PositionVertexData>(
					model.mesh.getPositionVertexBuffer(),
					cgpu::GraphicsStage::eVertex,
					cgpu::StorageAccess::eReadonly
				);

				for (uint32_t layer = 0; layer < _layers; layer++)
				{
					parameters.u_mvpMatrices[layer] = vpMatrices[layer] * model.transform.getLocalToWorldMatrix();
				}
				ctx.drawIndexed(model.mesh.getIndexCount(), 1, 0, 0, 0, parameters);
			}
		},
	});

	return {
		.multisampledDepthImage = _multisampledDepthImage,
	};
}

void c3d::ZPrepass::onResize()
{
	createImage();
}

void c3d::ZPrepass::createImage()
{
	_multisampledDepthImage = cgpu::Image::create(
		Engine::getDeviceSession(),
		{
			.name = "Multisampled depth image",
			.format = SceneRenderer::DEPTH_FORMAT,
			.extent = {_size, 1},
			.usages = vk::ImageUsageFlagBits2KHR::eDepthStencilAttachment,
			.layers = _layers,
			.samples = vk::SampleCountFlagBits::e4,
		}
	);
}

void c3d::ZPrepass::createPipelineStates()
{
	_vertexInputState = cgpu::VertexInputState::create(
		Engine::getDeviceSession(),
		{}
	);

	_preRasterizationShaderState = cgpu::PreRasterizationShaderState::create(
		Engine::getDeviceSession(),
		{
			.vertex_shader = {.source = "Cyph3D/z-prepass/z-prepass.slang"},
			.view_mask = (1u << _layers) - 1,
		}
	);

	_fragmentShaderState = cgpu::FragmentShaderState::create(
		Engine::getDeviceSession(),
		{
			.depth_state = {{
				.test_pass_condition = vk::CompareOp::eLess,
				.write_enabled = true,
			}},
			.view_mask = (1u << _layers) - 1,
		}
	);

	_fragmentOutputState = cgpu::FragmentOutputState::create(
		Engine::getDeviceSession(),
		{
			.depth_stencil_attachment = {{
				.format = SceneRenderer::DEPTH_FORMAT,
			}},
			.samples = vk::SampleCountFlagBits::e4,
		}
	);
}
