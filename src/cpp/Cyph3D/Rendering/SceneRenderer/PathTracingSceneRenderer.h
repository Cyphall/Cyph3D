#pragma once

#include <Cyph3D/Rendering/Pass/BloomPass.h>
#include <Cyph3D/Rendering/Pass/DenoisePass.h>
#include <Cyph3D/Rendering/Pass/ExposurePass.h>
#include <Cyph3D/Rendering/Pass/NormalizationPass.h>
#include <Cyph3D/Rendering/Pass/PathTracePass.h>
#include <Cyph3D/Rendering/Pass/ToneMappingPass.h>
#include <Cyph3D/Rendering/Pass/ZPrepass.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>

namespace c3d
{
class PathTracingSceneRenderer : public SceneRenderer
{
public:
	explicit PathTracingSceneRenderer(glm::uvec2 size, uint32_t layers, bool allowDepthOutput);

	void setSampleCountPerRender(uint32_t count);

	void setDenoiseEnabled(bool enabled);

private:
	std::optional<ZPrepass> _zPrepass;
	PathTracePass _pathTracePass;
	NormalizationPass _normalizationPass;
	std::optional<DenoisePass> _denoisePass;
	ExposurePass _exposurePass;
	BloomPass _bloomPass;
	ToneMappingPass _toneMappingPass;

	uint32_t _sampleCount = 8;

	void onRender(
		cgpu::CommandRecorder& commandRecorder,
		std::span<const glm::mat4> viewMatrices,
		std::span<const glm::mat4> projectionMatrices,
		float exposure,
		const RenderRegistry& registry,
		bool sceneChanged,
		bool cameraChanged,
		const cgpu::ImagePtr& outColor,
		const std::optional<cgpu::ImagePtr>& outDepth
	) override;

	void onResize() override;
};
}
