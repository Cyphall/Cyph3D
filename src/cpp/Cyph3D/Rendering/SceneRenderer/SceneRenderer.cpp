#include "SceneRenderer.h"

#include <Cyph3D/Rendering/Pass/RenderPass.h>

#include <CyphGPU/CommandRecorder.hpp>

const vk::Format c3d::SceneRenderer::DEPTH_FORMAT = vk::Format::eD32Sfloat;
const vk::Format c3d::SceneRenderer::HDR_COLOR_FORMAT = vk::Format::eR16G16B16A16Sfloat;
const vk::Format c3d::SceneRenderer::ACCUMULATION_FORMAT = vk::Format::eR32G32B32A32Sfloat;
const vk::Format c3d::SceneRenderer::DIRECTIONAL_SHADOW_MAP_DEPTH_FORMAT = vk::Format::eD32Sfloat;
const vk::Format c3d::SceneRenderer::POINT_SHADOW_MAP_DEPTH_FORMAT = vk::Format::eD32Sfloat;

c3d::SceneRenderer::SceneRenderer(std::string_view name, glm::uvec2 size, uint32_t layers):
	_name(name),
	_size(size),
	_layers(layers)
{
}

glm::uvec2 c3d::SceneRenderer::getSize() const
{
	return _size;
}

uint32_t c3d::SceneRenderer::getLayers() const
{
	return _layers;
}

void c3d::SceneRenderer::render(
	cgpu::CommandRecorder& commandRecorder,
	std::span<const glm::mat4> viewMatrices,
	std::span<const glm::mat4> projectionMatrices,
	float exposure,
	const RenderRegistry& registry,
	bool sceneChanged,
	bool cameraChanged,
	const cgpu::ImagePtr& outColor,
	const std::optional<cgpu::ImagePtr>& outDepth
)
{
	sceneChanged |= _firstRender;
	cameraChanged |= _firstRender;
	_firstRender = false;

	cgpu::ScopedDebugRegion debugRegion{commandRecorder, _name};
	onRender(
		commandRecorder,
		viewMatrices,
		projectionMatrices,
		exposure,
		registry,
		sceneChanged,
		cameraChanged,
		outColor,
		outDepth
	);
}

void c3d::SceneRenderer::resize(glm::uvec2 size)
{
	_size = size;
	onResize();
}
