#include "DenoisePass.h"

#include <Cyph3D/Engine.h>
#include <Cyph3D/Helper/FileHelper.h>
#include <Cyph3D/Rendering/DenoiserContext.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>

#include <CyphGPU/ComputePassContext.hpp>
#include <CyphGPU/ComputeShaderState.hpp>
#include <vulkan/vulkan_format_traits.hpp>

c3d::DenoisePass::DenoisePass(glm::uvec2 size, uint32_t layers):
	RenderPass(size, layers, "Normalization pass")
{
	createImage();
	createBuffers();
}

c3d::DenoisePassOutput c3d::DenoisePass::onRender(cgpu::CommandRecorder& commandRecorder, DenoisePassInput& input)
{
	commandRecorder.copyImageToBuffer({
		.src_image = input.lightImage,
		.dst_buffer = _inputBuffer,
	});

	auto denoiser = _denoiser;
	auto size = _size;
	auto layers = _layers;
	auto layerSize = _outputImage->calcByteSize({0, 1}, 1);
	auto inputBuffer = _inputBuffer;
	auto outputBuffer = _outputBuffer;
	commandRecorder.customCommand({
		.user_callback = [denoiser, size, layers, layerSize, inputBuffer, outputBuffer](vk::CommandBuffer cmdBuf, const vk::detail::DispatchLoaderDynamic&) {
			if (!denoiser->has_value())
			{
				vkoidn::DenoiserCreateInfo info;
				info.width = size.x;
				info.height = size.y;
				info.hdr = true;
				info.srgb = false;
				info.albedo = false;
				info.normal = false;
				info.cleanAux = false;
				info.quality = vkoidn::Quality::eFast;
				info.maxMemoryMB = 0;
				info.weights = nullptr;
				info.weightsByteSize = 0;
				info.filter = vkoidn::Filter::eRT;
				info.inputWidth = 0;
				info.inputHeight = 0;
				info.alpha = false;

				vkoidn::Denoiser::create(Engine::getDenoiserContext().getContext(), cmdBuf, info, denoiser->emplace());
			}

			auto texelSize = vk::blockSize(SceneRenderer::HDR_COLOR_FORMAT);
			for (uint32_t layer = 0; layer < layers; layer++)
			{
				vkoidn::DenoiseInputs inputs{
					.color = {
						.address = inputBuffer->getDevicePtr(layer * layerSize),
						.format = vkoidn::Format::eHalf,
						.channels = 3,
						.pixelByteStride = texelSize,
						.rowByteStride = 0,
					},
					.output = {
						.address = outputBuffer->getDevicePtr(layer * layerSize),
						.format = vkoidn::Format::eHalf,
						.channels = 3,
						.pixelByteStride = texelSize,
						.rowByteStride = 0,
					},
				};

				[[maybe_unused]]
				auto result = (**denoiser)->cmdDenoise(cmdBuf, inputs);

				assert(result == vkoidn::Result::eSuccess);
			}
		},
		.resource_accesses = {{
			{
				.resource = _inputBuffer,
				.stages = vk::PipelineStageFlagBits2::eComputeShader,
				.accesses = vk::AccessFlagBits2::eShaderStorageRead,
			},
			{
				.resource = _outputBuffer,
				.stages = vk::PipelineStageFlagBits2::eComputeShader,
				.accesses = vk::AccessFlagBits2::eShaderStorageWrite,
			},
		}},
		.non_resource_accesses = {{
			_denoiser,
		}},
	});

	commandRecorder.copyBufferToImage({
		.src_buffer = _outputBuffer,
		.dst_image = _outputImage,
	});

	return {
		.lightImage = _outputImage,
	};
}

void c3d::DenoisePass::onResize()
{
	createImage();
	createBuffers();
	_denoiser = std::make_shared<std::optional<std::unique_ptr<vkoidn::Denoiser>>>();
}

void c3d::DenoisePass::createImage()
{
	_outputImage = cgpu::Image::create(
		Engine::getDeviceSession(),
		{
			.name = "Denoise output image",
			.format = SceneRenderer::HDR_COLOR_FORMAT,
			.extent = {_size, 1},
			.usages =
				vk::ImageUsageFlagBits2KHR::eTransferDst |
				vk::ImageUsageFlagBits2KHR::eStorage |
				vk::ImageUsageFlagBits2KHR::eSampled,
			.layers = _layers,
		}
	);
}

void c3d::DenoisePass::createBuffers()
{
	_inputBuffer = cgpu::Buffer::create(
		Engine::getDeviceSession(),
		{
			.name = "Denoise input buffer",
			.size = _outputImage->calcByteSize({0, 1}, _layers),
			.usages = vk::BufferUsageFlagBits2::eTransferDst,
			.min_alignment = 2,
		}
	);

	_outputBuffer = cgpu::Buffer::create(
		Engine::getDeviceSession(),
		{
			.name = "Denoise output buffer",
			.size = _outputImage->calcByteSize({0, 1}, _layers),
			.usages = vk::BufferUsageFlagBits2::eTransferSrc,
			.min_alignment = 2,
		}
	);
}
