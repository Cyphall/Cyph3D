#include "OfflineRenderer.h"

#include <Cyph3D/Engine.h>
#include <Cyph3D/Rendering/DenoiserContext.h>
#include <Cyph3D/Rendering/Pass/BloomPass.h>
#include <Cyph3D/Rendering/Pass/ExposurePass.h>
#include <Cyph3D/Rendering/Pass/ToneMappingPass.h>
#include <Cyph3D/Scene/Camera.h>

#include <CyphGPU/DeviceSession.hpp>

c3d::OfflineRenderer::OfflineRenderer(glm::uvec2 size, Camera& camera, const RenderRegistry& registry, bool denoise):
	_camera{&camera},
	_registry{&registry},
	_pathTracePass{size, 1},
	_normalizationPass{size, 1},
	_exposurePass{size, 1},
	_bloomPass{size, 1},
	_toneMappingPass{size, 1}
{
	if (denoise)
	{
		assert(Engine::getDeviceSession()->getDevice()->supportsCustomCapability(DenoiserContext::getCapability()));
		_denoisePass.emplace(size, 1);
	}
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

void c3d::OfflineRenderer::postProcess(cgpu::CommandRecorder& cmdRec, const cgpu::ImagePtr& outColor)
{
	auto exposure = _camera->getExposure();

	// Normalization pass

	NormalizationPassInput normalizationPassInput{
		.lightImage = _pathTracePassOutput.lightImage,
		.accumulatedSamples = _pathTracePassOutput.accumulatedSamples,
	};

	NormalizationPassOutput normalizationPassOutput = _normalizationPass.render(cmdRec, normalizationPassInput);

	cgpu::ImagePtr exposureInputLightImage = normalizationPassOutput.lightImage;
	if (_denoisePass)
	{
		// Denoise pass

		DenoisePassInput denoisePassInput{
			.lightImage = normalizationPassOutput.lightImage,
		};

		DenoisePassOutput denoisePassOutput = _denoisePass->render(cmdRec, denoisePassInput);

		exposureInputLightImage = denoisePassOutput.lightImage;
	}

	// Exposure pass

	ExposurePassInput exposurePassInput{
		.lightImage = exposureInputLightImage,
		.exposure = exposure,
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
		.outColorImage = outColor,
	};

	_toneMappingPass.render(cmdRec, toneMappingPassInput);
}
