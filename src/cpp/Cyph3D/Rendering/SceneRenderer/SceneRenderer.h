#pragma once

#include <CyphGPU/fwd.hpp>
#include <glm/glm.hpp>

namespace c3d
{
class RenderRegistry;

class SceneRenderer
{
public:
	SceneRenderer(std::string_view name, glm::uvec2 size, uint32_t layers);
	virtual ~SceneRenderer() = default;

	void render(
		cgpu::CommandRecorder& commandRecorder,
		std::span<const glm::mat4> viewMatrices,
		std::span<const glm::mat4> projectionMatrices,
		float exposure,
		const RenderRegistry& registry,
		bool sceneChanged,
		bool cameraChanged,
		const cgpu::ImagePtr& outColor,
		const std::optional<cgpu::ImagePtr>& outDepth
	);

	void resize(glm::uvec2 size);

	glm::uvec2 getSize() const;

	uint32_t getLayers() const;

	static const vk::Format DEPTH_FORMAT;
	static const vk::Format HDR_COLOR_FORMAT;
	static const vk::Format ACCUMULATION_FORMAT;
	static const vk::Format DIRECTIONAL_SHADOW_MAP_DEPTH_FORMAT;
	static const vk::Format POINT_SHADOW_MAP_DEPTH_FORMAT;

protected:
	std::string _name;
	glm::uvec2 _size;
	uint32_t _layers;

	bool _firstRender = true;

	virtual void onRender(
		cgpu::CommandRecorder& commandRecorder,
		std::span<const glm::mat4> viewMatrices,
		std::span<const glm::mat4> projectionMatrices,
		float exposure,
		const RenderRegistry& registry,
		bool sceneChanged,
		bool cameraChanged,
		const cgpu::ImagePtr& outColor,
		const std::optional<cgpu::ImagePtr>& outDepth
	) = 0;

	virtual void onResize() = 0;
};
}
