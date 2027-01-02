#include "PathTracingSceneRenderer.h"

#include <Cyph3D/Engine.h>
#include <Cyph3D/Rendering/DenoiserContext.h>
#include <Cyph3D/Rendering/Pass/BloomPass.h>
#include <Cyph3D/Rendering/Pass/ExposurePass.h>
#include <Cyph3D/Rendering/Pass/ToneMappingPass.h>

#include <CyphGPU/DeviceSession.hpp>

c3d::PathTracingSceneRenderer::PathTracingSceneRenderer(glm::uvec2 size, uint32_t layers, bool allowDepthOutput):
	SceneRenderer("Path tracing SceneRenderer", size, layers),
	_pathTracePass(size, layers),
	_normalizationPass(size, layers),
	_exposurePass(size, layers),
	_bloomPass(size, layers),
	_toneMappingPass(size, layers)
{
	if (allowDepthOutput)
	{
		_zPrepass.emplace(size, layers);
	}
}

void c3d::PathTracingSceneRenderer::setSampleCountPerRender(uint32_t count)
{
	_sampleCount = count;
}

void c3d::PathTracingSceneRenderer::setDenoiseEnabled(bool enabled)
{
	if (enabled)
	{
		assert(Engine::getDeviceSession()->getDevice()->supportsCustomCapability(DenoiserContext::getCapability()));
		_denoisePass.emplace(_size, _layers);
	}
	else
	{
		_denoisePass = std::nullopt;
	}
}

void c3d::PathTracingSceneRenderer::onRender(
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
	if (outDepth)
	{
		assert(_zPrepass);

		// Z prepass

		ZPrepassInput zPrepassInput{
			.registry = registry,
			.viewMatrices = viewMatrices,
			.projectionMatrices = projectionMatrices,
			.outDepthImage = outDepth,
		};

		_zPrepass->render(commandRecorder, zPrepassInput);
	}

	// Path trace pass

	PathTracePassInput pathTracePassInput{
		.registry = registry,
		.viewMatrices = viewMatrices,
		.projectionMatrices = projectionMatrices,
		.sampleCount = _sampleCount,
		.sceneChanged = sceneChanged,
		.cameraChanged = cameraChanged,
	};

	PathTracePassOutput pathTracePassOutput = _pathTracePass.render(commandRecorder, pathTracePassInput);

	// Normalization pass

	NormalizationPassInput normalizationPassInput{
		.lightImage = pathTracePassOutput.lightImage,
		.accumulatedSamples = pathTracePassOutput.accumulatedSamples,
	};

	NormalizationPassOutput normalizationPassOutput = _normalizationPass.render(commandRecorder, normalizationPassInput);

	cgpu::ImagePtr exposureInputLightImage = normalizationPassOutput.lightImage;
	if (_denoisePass)
	{
		// Denoise pass

		DenoisePassInput denoisePassInput{
			.lightImage = normalizationPassOutput.lightImage,
		};

		DenoisePassOutput denoisePassOutput = _denoisePass->render(commandRecorder, denoisePassInput);

		exposureInputLightImage = denoisePassOutput.lightImage;
	}

	// Exposure pass

	ExposurePassInput exposurePassInput{
		.lightImage = exposureInputLightImage,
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
		.outColorImage = outColor,
	};

	_toneMappingPass.render(commandRecorder, toneMappingPassInput);
}

void c3d::PathTracingSceneRenderer::onResize()
{
	if (_zPrepass)
	{
		_zPrepass->resize(_size);
	}
	_pathTracePass.resize(_size);
	_normalizationPass.resize(_size);
	_exposurePass.resize(_size);
	_bloomPass.resize(_size);
	_toneMappingPass.resize(_size);
}
