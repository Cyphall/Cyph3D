#include "PathTracePass.h"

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

#include <CyphGPU/ComputePassContext.hpp>
#include <CyphGPU/ComputeShaderState.hpp>
#include <CyphGPU/Device.hpp>
#include <CyphGPU/DeviceSession.hpp>
#include <CyphGPU/TLAS.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtx/transform.hpp>

namespace
{
using namespace cgpu::shader_types;
using namespace c3d;

struct GPUInstance
{
	float3x3 normalMatrix;
	PositionVertexData* positionVertexBuffer;
	MaterialVertexData* materialVertexBuffer;
	uint3* indexBuffer;
	Texture2D<float3>::Handle albedoImage;
	Texture2D<float2>::Handle normalImage;
	Texture2D<float>::Handle roughnessImage;
	Texture2D<float>::Handle metalnessImage;
	Texture2D<float>::Handle displacementImage;
	Texture2D<float>::Handle emissiveImage;
	float3 albedoValue;
	float roughnessValue;
	float metalnessValue;
	float emissiveScale;
};

void uvToRay(glm::vec2 uv, const glm::mat4& invViewMatrix, const glm::mat4& invProjectionMatrix, cgpu::shader_types::float3& origin, cgpu::shader_types::float3& direction)
{
	glm::vec4 posNear = invProjectionMatrix * glm::vec4{uv * 2.0f - 1.0f, 0.0f, 1.0f};
	posNear /= posNear.w;
	glm::vec4 posFar = invProjectionMatrix * glm::vec4{uv * 2.0f - 1.0f, 1.0f, 1.0f};
	posFar /= posFar.w;

	origin = glm::vec3{invViewMatrix * posNear};
	direction = glm::mat3{invViewMatrix} * (glm::vec3{posFar} - glm::vec3{posNear});
}
}

c3d::PathTracePass::PathTracePass(glm::uvec2 size, uint32_t layers):
	RenderPass(size, layers, "Path trace pass")
{
	createPipelineState();
	createImages();
}

c3d::PathTracePassOutput c3d::PathTracePass::onRender(cgpu::CommandRecorder& commandRecorder, PathTracePassInput& input)
{
	if (input.sceneChanged || input.cameraChanged)
	{
		_accumulatedSamples = 0;
	}

	if (input.sceneChanged)
	{
		recreateTLAS(commandRecorder, input);
	}

	commandRecorder.computePass({
		.callback = [&](cgpu::ComputePassContext& ctx) {
			std::array<glm::mat4, 2> invViewMatrices;
			std::array<glm::mat4, 2> invProjectionMatrices;
			for (uint32_t layer = 0; layer < _layers; layer++)
			{
				invViewMatrices[layer] = glm::affineInverse(input.viewMatrices[layer]);
				invProjectionMatrices[layer] = glm::inverse(input.projectionMatrices[layer]);
			}

			std::optional<cgpu::BufferPtr> instanceBuffer;
			if (!input.registry.getModelRenderRequests().empty())
			{
				instanceBuffer = cgpu::Buffer::create(
					Engine::getDeviceSession(),
					{
						.name = "Instance buffer",
						.size = input.registry.getModelRenderRequests().size() * sizeof(GPUInstance),
						.memory_type = cgpu::MemoryType::eCPUVisibleGPU,
						.min_alignment = alignof(GPUInstance),
					}
				);

				GPUInstance* instancePtr = (*instanceBuffer)->getHostPtr<GPUInstance>();
				for (int i = 0; i < input.registry.getModelRenderRequests().size(); i++)
				{
					const ModelRenderer::RenderData& model = input.registry.getModelRenderRequests()[i];

					auto albedoImage = model.material.getAlbedoImage();
					auto normalImage = model.material.getNormalImage();
					auto roughnessImage = model.material.getRoughnessImage();
					auto metalnessImage = model.material.getMetalnessImage();
					auto displacementImage = model.material.getDisplacementImage();
					auto emissiveImage = model.material.getEmissiveImage();

					instancePtr[i].normalMatrix = glm::inverseTranspose(glm::mat3(model.transform.getLocalToWorldMatrix()));
					instancePtr[i].positionVertexBuffer = ctx.getBufferDevicePtr<PositionVertexData>(model.mesh.getPositionVertexBuffer(), cgpu::StorageAccess::eReadonly);
					instancePtr[i].materialVertexBuffer = ctx.getBufferDevicePtr<MaterialVertexData>(model.mesh.getMaterialVertexBuffer(), cgpu::StorageAccess::eReadonly);
					instancePtr[i].indexBuffer = ctx.getBufferDevicePtr<uint3>(model.mesh.getIndexBuffer(), cgpu::StorageAccess::eReadonly);
					instancePtr[i].albedoImage = albedoImage ? ctx.getSampledImageDescriptor(*albedoImage) : nullptr;
					instancePtr[i].normalImage = normalImage ? ctx.getSampledImageDescriptor(*normalImage) : nullptr;
					instancePtr[i].roughnessImage = roughnessImage ? ctx.getSampledImageDescriptor(*roughnessImage) : nullptr;
					instancePtr[i].metalnessImage = metalnessImage ? ctx.getSampledImageDescriptor(*metalnessImage) : nullptr;
					instancePtr[i].displacementImage = displacementImage ? ctx.getSampledImageDescriptor(*displacementImage) : nullptr;
					instancePtr[i].emissiveImage = emissiveImage ? ctx.getSampledImageDescriptor(*emissiveImage) : nullptr;
					instancePtr[i].albedoValue = MathHelper::srgbToLinear(model.material.getAlbedoValue());
					instancePtr[i].roughnessValue = model.material.getRoughnessValue();
					instancePtr[i].metalnessValue = model.material.getMetalnessValue();
					instancePtr[i].emissiveScale = model.material.getEmissiveScale();
				}
			}

			using namespace cgpu::shader_types;
			struct
			{
				uint2 u_size;
				uint64_t u_tlas;
				GPUInstance* u_instanceBuffer;
				SamplerState::Handle u_sampler;
				SamplerState::Handle u_skyboxSampler;
				TextureCube<float3>::Handle u_skyboxImage;
				float3x3 u_skyboxRotation;
				uint32_t u_batchIndex;
				uint32_t u_sampleCount;
				bool u_resetAccumulation;

				RWTexture2D<float4>::Handle u_lightImage;
				float3 u_rayOriginTL;
				float3 u_rayOriginTR;
				float3 u_rayOriginBL;
				float3 u_rayOriginBR;
				float3 u_rayDirectionTL;
				float3 u_rayDirectionTR;
				float3 u_rayDirectionBL;
				float3 u_rayDirectionBR;
			} parameters{};

			SkyboxAsset* skybox = Engine::getScene().getSkybox();

			parameters.u_size = _size;
			parameters.u_tlas = ctx.getTLASDevicePtr(_tlas);
			parameters.u_instanceBuffer = instanceBuffer ? ctx.getBufferDevicePtr<GPUInstance>(*instanceBuffer, cgpu::StorageAccess::eReadonly) : nullptr;
			parameters.u_sampler = Engine::getAssetManager().getTextureSampler()->getDescriptor();
			parameters.u_skyboxSampler = Engine::getAssetManager().getCubemapSampler()->getDescriptor();
			if (skybox && skybox->isLoaded())
			{
				parameters.u_skyboxImage = ctx.getSampledImageDescriptor(skybox->getCubemap()->getImage(), {.type = vk::ImageViewType::eCube});
				parameters.u_skyboxRotation = glm::mat3{glm::rotate(glm::radians(Engine::getScene().getSkyboxRotation()), glm::vec3{0, 1, 0})};
			}
			parameters.u_batchIndex = _batchIndex;
			parameters.u_sampleCount = input.sampleCount;
			parameters.u_resetAccumulation = _accumulatedSamples == 0;

			for (uint32_t layer = 0; layer < _layers; layer++)
			{
				parameters.u_lightImage = ctx.getStorageImageDescriptor(_lightImage, cgpu::StorageAccess::eReadWrite, {.layers = {{layer, 1}}});
				uvToRay({0, 0}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayOriginTL, parameters.u_rayDirectionTL);
				uvToRay({1, 0}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayOriginTR, parameters.u_rayDirectionTR);
				uvToRay({0, 1}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayOriginBL, parameters.u_rayDirectionBL);
				uvToRay({1, 1}, invViewMatrices[layer], invProjectionMatrices[layer], parameters.u_rayOriginBR, parameters.u_rayDirectionBR);
				ctx.dispatchThreads(_computeShaderState, {_size, 1}, {8, 8, 1}, parameters);
			}
		},
	});

	_accumulatedSamples += input.sampleCount;
	_batchIndex++;

	return {
		.lightImage = _lightImage,
		.accumulatedSamples = _accumulatedSamples,
	};
}

void c3d::PathTracePass::onResize()
{
	createImages();
	_accumulatedSamples = 0;
}

void c3d::PathTracePass::recreateTLAS(cgpu::CommandRecorder& commandRecorder, const PathTracePassInput& input)
{
	cgpu::TLAS::ASInfo info{
		.instance_count = static_cast<uint32_t>(input.registry.getModelRenderRequests().size()),
	};

	auto sizes = cgpu::TLAS::calcSizes(Engine::getDeviceSession(), info);

	cgpu::BufferPtr buffer = cgpu::Buffer::create(
		Engine::getDeviceSession(),
		{
			.name = "TLAS buffer",
			.size = sizes.accelerationStructureSize,
			.usages = vk::BufferUsageFlagBits2::eAccelerationStructureStorageKHR,
			.min_alignment = 256,
		}
	);

	_tlas = cgpu::TLAS::create(
		Engine::getDeviceSession(),
		{
			.name = "TLAS",
			.as_info = info,
			.buffer = buffer,
			.sizes = sizes,
		}
	);

	std::vector<cgpu::CommandRecorder::TLASParams::Instance> instances;
	std::optional<cgpu::CommandRecorder::TLASParams::InstanceInfo> instanceInfo;
	if (!input.registry.getModelRenderRequests().empty())
	{
		instances.reserve(input.registry.getModelRenderRequests().size());
		for (int i = 0; i < input.registry.getModelRenderRequests().size(); i++)
		{
			const ModelRenderer::RenderData& model = input.registry.getModelRenderRequests()[i];

			instances.push_back({
				.blas = model.mesh.getBLAS(),
				.local_to_world = model.transform.getLocalToWorldMatrix(),
			});
		}

		instanceInfo = {{
			.data = instances,
			.buffer = {
				.buffer = cgpu::Buffer::create(
					Engine::getDeviceSession(),
					{
						.name = "TLAS (build instance memory)",
						.size = input.registry.getModelRenderRequests().size() * sizeof(vk::AccelerationStructureInstanceKHR),
						.usages = vk::BufferUsageFlagBits2::eAccelerationStructureBuildInputReadOnlyKHR,
						.memory_type = cgpu::MemoryType::eCPUVisibleGPU,
						.min_alignment = 16,
					}
				)
			},
		}};
	}

	std::optional<cgpu::CommandRecorder::TLASParams::ScratchBuffer> scratchBuffer;
	if (_tlas->getDesc().sizes.buildScratchSize > 0)
	{
		scratchBuffer = {{
			.buffer = cgpu::Buffer::create(
				Engine::getDeviceSession(),
				{
					.name = "TLAS (build scratch memory)",
					.size = _tlas->getDesc().sizes.buildScratchSize,
					.usages = vk::BufferUsageFlagBits2::eStorageBuffer,
					.min_alignment = Engine::getDeviceSession()->getDevice()->getProperties<vk::PhysicalDeviceAccelerationStructurePropertiesKHR>().minAccelerationStructureScratchOffsetAlignment,
				}
			),
		}};
	}

	commandRecorder.buildTLAS({
		.tlas = _tlas,
		.instance_info = instanceInfo,
		.scratch_buffer = scratchBuffer,
	});
}

void c3d::PathTracePass::createPipelineState()
{
	_computeShaderState = cgpu::ComputeShaderState::create(
		Engine::getDeviceSession(),
		{
			.compute_shader = {.source = "Cyph3D/path tracing/trace.slang"},
		}
	);
}

void c3d::PathTracePass::createImages()
{
	_lightImage = cgpu::Image::create(
		Engine::getDeviceSession(),
		{
			.name = "Light image",
			.format = SceneRenderer::ACCUMULATION_FORMAT,
			.extent = {_size, 1},
			.usages =
				vk::ImageUsageFlagBits2KHR::eStorage |
				vk::ImageUsageFlagBits2KHR::eSampled,
			.layers = _layers,
		}
	);
}
