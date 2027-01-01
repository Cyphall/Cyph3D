#include "LightingPass.h"

#include <Cyph3D/Asset/AssetManager.h>
#include <Cyph3D/Asset/RuntimeAsset/MaterialAsset.h>
#include <Cyph3D/Asset/RuntimeAsset/MeshAsset.h>
#include <Cyph3D/Engine.h>
#include <Cyph3D/Helper/FileHelper.h>
#include <Cyph3D/Helper/MathHelper.h>
#include <Cyph3D/Rendering/RenderRegistry.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>
#include <Cyph3D/Scene/Scene.h>
#include <Cyph3D/Scene/Transform.h>

#include <CyphGPU/FragmentOutputState.hpp>
#include <CyphGPU/FragmentShaderState.hpp>
#include <CyphGPU/GraphicsPassContext.hpp>
#include <CyphGPU/PreRasterizationShaderState.hpp>
#include <CyphGPU/Sampler.hpp>
#include <CyphGPU/VertexInputState.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtx/transform.hpp>

namespace
{
using namespace cgpu::shader_types;

struct GPUDirectionalLight
{
	float3 fragToLightDirection;
	float intensity;
	float3 color;
	bool castShadows;
	float4x4 vpMatrix;
	Texture2D<float>::Handle image;
	float shadowMapTexelWorldSize;
};

struct GPUPointLight
{
	float3 pos;
	float intensity;
	float3 color;
	bool castShadows;
	TextureCube<float>::Handle image;
	float maxTexelSizeAtUnitDistance;
};

void uvToDir(glm::vec2 uv, const glm::mat4& invViewMatrix, const glm::mat4& invProjectionMatrix, cgpu::shader_types::float3& direction)
{
	glm::vec4 posNear = invProjectionMatrix * glm::vec4{uv * 2.0f - 1.0f, 0.0f, 1.0f};
	posNear /= posNear.w;
	glm::vec4 posFar = invProjectionMatrix * glm::vec4{uv * 2.0f - 1.0f, 1.0f, 1.0f};
	posFar /= posFar.w;

	direction = glm::mat3{invViewMatrix} * (glm::vec3{posFar} - glm::vec3{posNear});
}
}

c3d::LightingPass::LightingPass(glm::uvec2 size, uint32_t layers):
	RenderPass(size, layers, "Lighting pass")
{
	createImage();
	createSamplers();
	createPipelineStates();
}

c3d::LightingPassOutput c3d::LightingPass::onRender(cgpu::CommandRecorder& commandRecorder, LightingPassInput& input)
{
	std::optional<cgpu::CommandRecorder::GraphicsPassParams::DepthStencilAttachment::Resolve> resolve;
	if (input.resolvedDepthImage)
	{
		resolve = {{
			.image = *input.resolvedDepthImage,
		}};
	}

	commandRecorder.graphicsPass({
		.layer_mode = cgpu::CommandRecorder::GraphicsPassParams::MultiviewMask{(1u << _layers) - 1},
		.color_attachments = {
			{
				.image = _multisampledLightImage,
				.load_op = vk::AttachmentLoadOp::eClear,
				.store_op = vk::AttachmentStoreOp::eDontCare,
				.clear_color_value = glm::vec4{0.0f, 0.0f, 0.0f, 1.0f},
				.resolve = {{
					.image = _lightImage,
				}},
			},
		},
		.depth_stencil_attachment = {{
			.image = input.multisampledDepthImage,
			.load_op = vk::AttachmentLoadOp::eLoad,
			.store_op = vk::AttachmentStoreOp::eNone,
			.resolve = resolve,
		}},
		.callback = [&](cgpu::GraphicsPassContext& ctx) {
			std::array<glm::mat4, 2> invViewMatrices;
			std::array<glm::mat4, 2> invProjectionMatrices;
			for (uint32_t layer = 0; layer < _layers; layer++)
			{
				invViewMatrices[layer] = glm::affineInverse(input.viewMatrices[layer]);
				invProjectionMatrices[layer] = glm::inverse(input.projectionMatrices[layer]);
			}

			{
				std::optional<cgpu::BufferPtr> directionalLightBuffer;
				if (!input.registry.getDirectionalLightRenderRequests().empty())
				{
					directionalLightBuffer = cgpu::Buffer::create(
						Engine::getDeviceSession(),
						{
							.name = "Directional light buffer",
							.size = input.registry.getDirectionalLightRenderRequests().size() * sizeof(GPUDirectionalLight),
							.memory_type = cgpu::MemoryType::eCPUVisibleGPU,
							.min_alignment = alignof(GPUDirectionalLight),
						}
					);

					GPUDirectionalLight* directionalLightPtr = (*directionalLightBuffer)->getHostPtr<GPUDirectionalLight>();
					for (int i = 0; i < input.registry.getDirectionalLightRenderRequests().size(); i++)
					{
						const DirectionalLight::RenderData& light = input.registry.getDirectionalLightRenderRequests()[i];

						directionalLightPtr[i].fragToLightDirection = light.transform.getUp();
						directionalLightPtr[i].intensity = light.intensity;
						directionalLightPtr[i].color = light.color;
						directionalLightPtr[i].castShadows = light.castShadows;
						if (light.castShadows)
						{
							const DirectionalShadowMapInfo& shadowMapInfo = *input.directionalShadowMapInfos[i];

							directionalLightPtr[i].vpMatrix = shadowMapInfo.vpMatrix;
							directionalLightPtr[i].image = ctx.getSampledImageDescriptor(shadowMapInfo.image, cgpu::GraphicsStage::eFragment);
							directionalLightPtr[i].shadowMapTexelWorldSize = shadowMapInfo.worldSize / static_cast<float>(light.shadowMapResolution);
						}
					}
				}

				std::optional<cgpu::BufferPtr> pointLightBuffer;
				if (!input.registry.getPointLightRenderRequests().empty())
				{
					pointLightBuffer = cgpu::Buffer::create(
						Engine::getDeviceSession(),
						{
							.name = "Point light buffer",
							.size = input.registry.getPointLightRenderRequests().size() * sizeof(GPUPointLight),
							.memory_type = cgpu::MemoryType::eCPUVisibleGPU,
							.min_alignment = alignof(GPUPointLight),
						}
					);

					GPUPointLight* pointLightPtr = (*pointLightBuffer)->getHostPtr<GPUPointLight>();
					for (int i = 0; i < input.registry.getPointLightRenderRequests().size(); i++)
					{
						const PointLight::RenderData& light = input.registry.getPointLightRenderRequests()[i];

						pointLightPtr[i].pos = light.transform.getWorldPosition();
						pointLightPtr[i].intensity = light.intensity;
						pointLightPtr[i].color = light.color;
						pointLightPtr[i].castShadows = light.castShadows;
						if (light.castShadows)
						{
							const PointShadowMapInfo& shadowMapInfo = *input.pointShadowMapInfos[i];

							pointLightPtr[i].image = ctx.getSampledImageDescriptor(shadowMapInfo.image, cgpu::GraphicsStage::eFragment, {.type = vk::ImageViewType::eCube});
							pointLightPtr[i].maxTexelSizeAtUnitDistance = 2.0f / static_cast<float>(light.shadowMapResolution);
						}
					}
				}

				ctx.bindPipelineStates(
					_vertexInputState,
					_objectPreRasterizationShaderState,
					_objectFragmentShaderState,
					_fragmentOutputState
				);

				using namespace cgpu::shader_types;
				struct
				{
					GPUDirectionalLight* u_directionalLightList;
					GPUPointLight* u_pointLightList;
					SamplerState::Handle u_materialSampler;
					SamplerComparisonState::Handle u_directionalLightSampler;
					SamplerComparisonState::Handle u_pointLightSampler;
					float2 u_invExtentF;
					uint32_t u_frameIndex;
					uint32_t u_directionalLightCount;
					uint32_t u_pointLightCount;
					float u_pointLightMaxDistance;

					float3x3 u_normalMatrix;
					float4x4 u_mMatrix;
					PositionVertexData* u_positionVertexList;
					MaterialVertexData* u_materialVertexList;
					Texture2D<float3>::Handle u_albedoImage;
					Texture2D<float2>::Handle u_normalImage;
					Texture2D<float>::Handle u_roughnessImage;
					Texture2D<float>::Handle u_metalnessImage;
					Texture2D<float>::Handle u_displacementImage;
					Texture2D<float>::Handle u_emissiveImage;
					float3 u_albedoValue;
					float u_roughnessValue;
					float u_metalnessValue;
					float u_displacementScale;
					float u_emissiveScale;

					float3 u_rayDirectionsTL[2];
					float3 u_rayDirectionsTR[2];
					float3 u_rayDirectionsBL[2];
					float3 u_rayDirectionsBR[2];
					float4x4 u_mvpMatrices[2];
				} parameters{};

				parameters.u_directionalLightList =
					directionalLightBuffer ?
						ctx.getBufferDevicePtr<GPUDirectionalLight>(*directionalLightBuffer, cgpu::GraphicsStage::eFragment, cgpu::StorageAccess::eReadonly) :
						nullptr;
				parameters.u_pointLightList =
					pointLightBuffer ?
						ctx.getBufferDevicePtr<GPUPointLight>(*pointLightBuffer, cgpu::GraphicsStage::eFragment, cgpu::StorageAccess::eReadonly) :
						nullptr;
				parameters.u_materialSampler = Engine::getAssetManager().getTextureSampler()->getDescriptor();
				parameters.u_directionalLightSampler = _directionalLightSampler->getDescriptor();
				parameters.u_pointLightSampler = _pointLightSampler->getDescriptor();
				parameters.u_invExtentF = 1.0f / glm::vec2{_size};
				parameters.u_frameIndex = _frameIndex;
				parameters.u_directionalLightCount = static_cast<uint32_t>(input.registry.getDirectionalLightRenderRequests().size());
				parameters.u_pointLightCount = static_cast<uint32_t>(input.registry.getPointLightRenderRequests().size());
				parameters.u_pointLightMaxDistance = input.pointLightMaxDistance;

				std::array<glm::mat4, 2> vpMatrices;
				for (uint32_t layer = 0; layer < _layers; layer++)
				{
					vpMatrices[layer] = input.projectionMatrices[layer] * input.viewMatrices[layer];
					uvToDir({0, 0}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsTL[layer]);
					uvToDir({1, 0}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsTR[layer]);
					uvToDir({0, 1}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsBL[layer]);
					uvToDir({1, 1}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsBR[layer]);
				}

				for (const ModelRenderer::RenderData& model : input.registry.getModelRenderRequests())
				{
					ctx.bindIndexBuffer(model.mesh.getIndexBuffer(), model.mesh.getIndexType());

					auto albedoImage = model.material.getAlbedoImage();
					auto normalImage = model.material.getNormalImage();
					auto roughnessImage = model.material.getRoughnessImage();
					auto metalnessImage = model.material.getMetalnessImage();
					auto displacementImage = model.material.getDisplacementImage();
					auto emissiveImage = model.material.getEmissiveImage();

					parameters.u_normalMatrix = glm::inverseTranspose(glm::mat3(model.transform.getLocalToWorldMatrix()));
					parameters.u_mMatrix = model.transform.getLocalToWorldMatrix();
					parameters.u_positionVertexList = ctx.getBufferDevicePtr<PositionVertexData>(
						model.mesh.getPositionVertexBuffer(),
						cgpu::GraphicsStage::eVertex,
						cgpu::StorageAccess::eReadonly
					);
					parameters.u_materialVertexList = ctx.getBufferDevicePtr<MaterialVertexData>(
						model.mesh.getMaterialVertexBuffer(),
						cgpu::GraphicsStage::eVertex,
						cgpu::StorageAccess::eReadonly
					);
					parameters.u_albedoImage = albedoImage ? ctx.getSampledImageDescriptor(*albedoImage, cgpu::GraphicsStage::eFragment) : nullptr;
					parameters.u_normalImage = normalImage ? ctx.getSampledImageDescriptor(*normalImage, cgpu::GraphicsStage::eFragment) : nullptr;
					parameters.u_roughnessImage = roughnessImage ? ctx.getSampledImageDescriptor(*roughnessImage, cgpu::GraphicsStage::eFragment) : nullptr;
					parameters.u_metalnessImage = metalnessImage ? ctx.getSampledImageDescriptor(*metalnessImage, cgpu::GraphicsStage::eFragment) : nullptr;
					parameters.u_displacementImage = displacementImage ? ctx.getSampledImageDescriptor(*displacementImage, cgpu::GraphicsStage::eFragment) : nullptr;
					parameters.u_emissiveImage = emissiveImage ? ctx.getSampledImageDescriptor(*emissiveImage, cgpu::GraphicsStage::eFragment) : nullptr;
					parameters.u_albedoValue = MathHelper::srgbToLinear(model.material.getAlbedoValue());
					parameters.u_roughnessValue = model.material.getRoughnessValue();
					parameters.u_metalnessValue = model.material.getMetalnessValue();
					parameters.u_displacementScale = model.material.getDisplacementScale();
					parameters.u_emissiveScale = model.material.getEmissiveScale();

					for (uint32_t layer = 0; layer < _layers; layer++)
					{
						parameters.u_mvpMatrices[layer] = vpMatrices[layer] * model.transform.getLocalToWorldMatrix();
					}
					ctx.drawIndexed(model.mesh.getIndexCount(), 1, 0, 0, 0, parameters);
				}
			}

			if (Engine::getScene().getSkybox() != nullptr && Engine::getScene().getSkybox()->isLoaded())
			{
				ctx.bindPipelineStates(
					_vertexInputState,
					_skyboxPreRasterizationShaderState,
					_skyboxFragmentShaderState,
					_fragmentOutputState
				);

				using namespace cgpu::shader_types;
				struct
				{
					float3x3 u_skyboxRotation;
					float2 u_invExtentF;
					TextureCube<>::Handle u_image;
					SamplerState::Handle u_sampler;

					float3 u_rayDirectionsTL[2];
					float3 u_rayDirectionsTR[2];
					float3 u_rayDirectionsBL[2];
					float3 u_rayDirectionsBR[2];
				} parameters{};

				parameters.u_skyboxRotation = glm::mat3{glm::rotate(glm::radians(Engine::getScene().getSkyboxRotation()), glm::vec3{0, 1, 0})};
				parameters.u_invExtentF = 1.0f / glm::vec2{_size};
				parameters.u_image = ctx.getSampledImageDescriptor(
					Engine::getScene().getSkybox()->getCubemap()->getImage(),
					cgpu::GraphicsStage::eFragment,
					{.type = vk::ImageViewType::eCube}
				);
				parameters.u_sampler = Engine::getAssetManager().getCubemapSampler()->getDescriptor();

				for (uint32_t layer = 0; layer < _layers; layer++)
				{
					uvToDir({0, 0}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsTL[layer]);
					uvToDir({1, 0}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsTR[layer]);
					uvToDir({0, 1}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsBL[layer]);
					uvToDir({1, 1}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayDirectionsBR[layer]);
				}
				ctx.draw(3, 1, 0, 0, parameters);
			}
		},
	});

	_frameIndex++;

	return {
		.lightImage = _lightImage,
	};
}

void c3d::LightingPass::onResize()
{
	createImage();
}

void c3d::LightingPass::createSamplers()
{
	_directionalLightSampler = cgpu::Sampler::create(
		Engine::getDeviceSession(),
		{
			.min_filter = vk::Filter::eLinear,
			.mag_filter = vk::Filter::eLinear,
			.wrapping_u = vk::SamplerAddressMode::eClampToBorder,
			.wrapping_v = vk::SamplerAddressMode::eClampToBorder,
			.wrapping_w = vk::SamplerAddressMode::eClampToBorder,
			.comparison_mode = vk::CompareOp::eGreater,
			.border_color = vk::BorderColor::eFloatOpaqueWhite,
		}
	);

	_pointLightSampler = cgpu::Sampler::create(
		Engine::getDeviceSession(),
		{
			.min_filter = vk::Filter::eLinear,
			.mag_filter = vk::Filter::eLinear,
			.wrapping_u = vk::SamplerAddressMode::eClampToEdge,
			.wrapping_v = vk::SamplerAddressMode::eClampToEdge,
			.wrapping_w = vk::SamplerAddressMode::eClampToEdge,
			.comparison_mode = vk::CompareOp::eGreater,
			.border_color = vk::BorderColor::eFloatOpaqueWhite,
		}
	);
}

void c3d::LightingPass::createPipelineStates()
{
	_vertexInputState = cgpu::VertexInputState::create(
		Engine::getDeviceSession(),
		{}
	);

	_objectPreRasterizationShaderState = cgpu::PreRasterizationShaderState::create(
		Engine::getDeviceSession(),
		{
			.vertex_shader = {.source = "Cyph3D/lighting/object.slang"},
			.view_mask = (1u << _layers) - 1,
		}
	);

	_objectFragmentShaderState = cgpu::FragmentShaderState::create(
		Engine::getDeviceSession(),
		{
			.fragment_shader = {{.source = "Cyph3D/lighting/object.slang"}},
			.depth_state = {{
				.test_pass_condition = vk::CompareOp::eLessOrEqual,
				.write_enabled = false,
			}},
			.view_mask = (1u << _layers) - 1,
		}
	);

	_skyboxPreRasterizationShaderState = cgpu::PreRasterizationShaderState::create(
		Engine::getDeviceSession(),
		{
			.vertex_shader = {.source = "Cyph3D/lighting/skybox.slang"},
			.view_mask = (1u << _layers) - 1,
		}
	);

	_skyboxFragmentShaderState = cgpu::FragmentShaderState::create(
		Engine::getDeviceSession(),
		{
			.fragment_shader = {{.source = "Cyph3D/lighting/skybox.slang"}},
			.depth_state = {{
				.test_pass_condition = vk::CompareOp::eLessOrEqual,
				.write_enabled = false,
			}},
			.view_mask = (1u << _layers) - 1,
		}
	);

	_fragmentOutputState = cgpu::FragmentOutputState::create(
		Engine::getDeviceSession(),
		{
			.color_attachments = {
				{
					.format = SceneRenderer::HDR_COLOR_FORMAT,
				},
			},
			.depth_stencil_attachment = {{
				.format = SceneRenderer::DEPTH_FORMAT,
			}},
			.samples = vk::SampleCountFlagBits::e4,
		}
	);
}

void c3d::LightingPass::createImage()
{
	_multisampledLightImage = cgpu::Image::create(
		Engine::getDeviceSession(),
		{
			.name = "Multisampled light image",
			.format = SceneRenderer::HDR_COLOR_FORMAT,
			.extent = {_size, 1},
			.usages =
				vk::ImageUsageFlagBits2KHR::eColorAttachment,
			.layers = _layers,
			.samples = vk::SampleCountFlagBits::e4,
		}
	);

	_lightImage = cgpu::Image::create(
		Engine::getDeviceSession(),
		{
			.name = "Light image",
			.format = SceneRenderer::HDR_COLOR_FORMAT,
			.extent = {_size, 1},
			.usages =
				vk::ImageUsageFlagBits2KHR::eColorAttachment |
				vk::ImageUsageFlagBits2KHR::eSampled |
				vk::ImageUsageFlagBits2KHR::eStorage,
			.layers = _layers,
		}
	);
}
