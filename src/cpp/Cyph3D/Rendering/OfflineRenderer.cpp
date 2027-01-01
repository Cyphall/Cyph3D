#include "OfflineRenderer.h"

#include <Cyph3D/Rendering/Pass/BloomPass.h>
#include <Cyph3D/Rendering/Pass/ExposurePass.h>
#include <Cyph3D/Rendering/Pass/ToneMappingPass.h>
#include <Cyph3D/Scene/Camera.h>

c3d::OfflineRenderer::OfflineRenderer(glm::uvec2 size, Camera& camera, const RenderRegistry& registry):
	_camera{&camera},
	_registry{&registry},
	_pathTracePass{size, 1},
	_normalizationPass{size, 1},
	_exposurePass{size, 1},
	_bloomPass{size, 1},
	_toneMappingPass{size, 1}
{
}

void c3d::OfflineRenderer::traceRays(cgpu::CommandRecorder& cmdRec, uint32_t rayCount)
{
	auto viewMatrix = _camera->getView();
	auto projectionMatrix = _camera->getProjection();

	// Path trace pass

	PathTracePassInput pathTracePassInput{
		.registry = *_registry,
		.viewMatrices = {&viewMatrix, 1},
		.projectionMatrices = {&projectionMatrix, 1},
		.sampleCount = rayCount,
		.sceneChanged = _firstTrace,
		.cameraChanged = _firstTrace
	};

	_pathTracePassOutput = _pathTracePass.render(cmdRec, pathTracePassInput);

	_firstTrace = false;
}

cgpu::ImagePtr c3d::OfflineRenderer::postProcess(cgpu::CommandRecorder& cmdRec)
{
	// Normalization pass

	NormalizationPassInput normalizationPassInput{
		.lightImage = _pathTracePassOutput.lightImage,
		.accumulatedSamples = _pathTracePassOutput.accumulatedSamples,
	};

	NormalizationPassOutput normalizationPassOutput = _normalizationPass.render(cmdRec, normalizationPassInput);

	// Exposure pass

	ExposurePassInput exposurePassInput{
		.lightImage = normalizationPassOutput.lightImage,
		.exposure = _camera->getExposure(),
	};

	ExposurePassOutput exposurePassOutput = _exposurePass.render(cmdRec, exposurePassInput);

	// Bloom pass

	BloomPassInput bloomPassInput{
		.lightImage = exposurePassOutput.lightImage,
	};

	BloomPassOutput bloomPassOutput = _bloomPass.render(cmdRec, bloomPassInput);

	// Tone mapping pass

	ToneMappingPassInput toneMappingPassInput{
		.lightImage = bloomPassOutput.lightImage,
	};

	ToneMappingPassOutput toneMappingPassOutput = _toneMappingPass.render(cmdRec, toneMappingPassInput);

	return toneMappingPassOutput.colorImage;
}
