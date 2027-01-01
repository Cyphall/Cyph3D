#pragma once

#include <Cyph3D/Rendering/Pass/BloomPass.h>
#include <Cyph3D/Rendering/Pass/ExposurePass.h>
#include <Cyph3D/Rendering/Pass/LightingPass.h>
#include <Cyph3D/Rendering/Pass/ShadowMapPass.h>
#include <Cyph3D/Rendering/Pass/ToneMappingPass.h>
#include <Cyph3D/Rendering/Pass/ZPrepass.h>
#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>

namespace c3d
{
class RasterizationSceneRenderer : public SceneRenderer
{
public:
	explicit RasterizationSceneRenderer(glm::uvec2 size);

	void submitDepthImage(const cgpu::ImagePtr& depthImage, uint32_t layerIndex);

private:
	ZPrepass _zPrepass;
	ShadowMapPass _shadowMapPass;
	LightingPass _lightingPass;
	ExposurePass _exposurePass;
	BloomPass _bloomPass;
	ToneMappingPass _toneMappingPass;

	std::optional<LightingPassInput::ResolvedDepthImage> _resolvedDepthImage;

	cgpu::ImagePtr onRender(cgpu::CommandRecorder& commandRecorder, const glm::mat4& viewMatrix, const glm::mat4& projectionMatrix, float exposure, const RenderRegistry& registry, bool sceneChanged, bool cameraChanged) override;
	void onResize() override;
};
}
