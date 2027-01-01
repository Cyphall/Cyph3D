#include "RasterizationSceneRenderer.h"

#include <Cyph3D/Asset/RuntimeAsset/CubemapAsset.h>

c3d::RasterizationSceneRenderer::RasterizationSceneRenderer(glm::uvec2 size, uint32_t layers):
	SceneRenderer("Rasterization SceneRenderer", size),
	_shadowMapPass(size, layers),
	_zPrepass(size, layers),
	_lightingPass(size, layers),
	_exposurePass(size, layers),
	_bloomPass(size, layers),
	_toneMappingPass(size, layers)
{
}

void c3d::RasterizationSceneRenderer::submitDepthImage(const cgpu::ImagePtr& depthImage)
{
	_resolvedDepthImage = depthImage;
}

cgpu::ImagePtr c3d::RasterizationSceneRenderer::onRender(cgpu::CommandRecorder& commandRecorder, std::span<const glm::mat4> viewMatrices, std::span<const glm::mat4> projectionMatrices, float exposure, const RenderRegistry& registry, bool sceneChanged, bool cameraChanged)
{
	// Shadow map pass

	ShadowMapPassInput shadowMapPassInput{
		.registry = registry,
		.sceneChanged = sceneChanged,
		.cameraChanged = cameraChanged,
	};

	ShadowMapPassOutput shadowMapPassOutput = _shadowMapPass.render(commandRecorder, shadowMapPassInput);

	// Z prepass

	ZPrepassInput zPrepassInput{
		.registry = registry,
		.viewMatrices = viewMatrices,
		.projectionMatrices = projectionMatrices,
	};

	ZPrepassOutput zPrepassOutput = _zPrepass.render(commandRecorder, zPrepassInput);

	// Lighting pass

	LightingPassInput lightingPassInput{
		.multisampledDepthImage = zPrepassOutput.multisampledDepthImage,
		.registry = registry,
		.viewMatrices = viewMatrices,
		.projectionMatrices = projectionMatrices,
		.directionalShadowMapInfos = shadowMapPassOutput.directionalShadowMapInfos,
		.pointShadowMapInfos = shadowMapPassOutput.pointShadowMapInfos,
		.pointLightMaxDistance = shadowMapPassOutput.pointLightMaxDistance,
		.resolvedDepthImage = _resolvedDepthImage,
	};

	LightingPassOutput lightingPassOutput = _lightingPass.render(commandRecorder, lightingPassInput);

	_resolvedDepthImage = std::nullopt;

	// Exposure pass

	ExposurePassInput exposurePassInput{
		.lightImage = lightingPassOutput.lightImage,
		.exposure = exposure,
	};

	ExposurePassOutput exposurePassOutput = _exposurePass.render(commandRecorder, exposurePassInput);

	// Bloom pass

	BloomPassInput bloomPassInput{
		.lightImage = exposurePassOutput.lightImage,
	};

	BloomPassOutput bloomPassOutput = _bloomPass.render(commandRecorder, bloomPassInput);

	// Tone mapping pass

	ToneMappingPassInput toneMappingPassInput{
		.lightImage = bloomPassOutput.lightImage,
	};

	ToneMappingPassOutput toneMappingPassOutput = _toneMappingPass.render(commandRecorder, toneMappingPassInput);

	return toneMappingPassOutput.colorImage;
}

void c3d::RasterizationSceneRenderer::onResize()
{
	_zPrepass.resize(_size);
	_shadowMapPass.resize(_size);
	_lightingPass.resize(_size);
	_exposurePass.resize(_size);
	_bloomPass.resize(_size);
	_toneMappingPass.resize(_size);
}
