#include "VrContext.h"

#include <Cyph3D/Engine.h>
#include <Cyph3D/Scene/Camera.h>

#include <CyphGPU/CommandContext.hpp>
#include <CyphGPU/CommandRecorder.hpp>
#include <CyphGPU/ComputePassContext.hpp>
#include <CyphGPU/ContextSession.hpp>
#include <CyphGPU/Device.hpp>
#include <CyphGPU/DeviceSession.hpp>
#include <CyphVR/Context.hpp>
#include <CyphVR/ContextSession.hpp>
#include <CyphVR/Device.hpp>
#include <CyphVR/DeviceSession.hpp>
#include <CyphVR/Layer/ProjectionLayer.hpp>
#include <CyphVR/ReferenceSpace.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <ranges>
#include <spdlog/spdlog.h>

namespace
{
glm::mat4 xrPoseToViewMatrix(const xr::Posef& pose)
{
	glm::quat orientation = std::bit_cast<glm::quat>(pose.orientation);
	glm::vec3 position = std::bit_cast<glm::vec3>(pose.position);

	const glm::mat4 eyeToWorld =
		glm::translate(glm::mat4(1.0f), position) *
		glm::mat4_cast(orientation);

	return glm::affineInverse(eyeToWorld);
}

glm::mat4 xrFovToProjectionMatrix(const xr::Fovf& fov)
{
	float l = c3d::Camera::NEAR_DISTANCE * std::tan(fov.angleLeft);
	float r = c3d::Camera::NEAR_DISTANCE * std::tan(fov.angleRight);
	float b = c3d::Camera::NEAR_DISTANCE * std::tan(fov.angleDown);
	float t = c3d::Camera::NEAR_DISTANCE * std::tan(fov.angleUp);

	return glm::frustum(l, r, t, b, c3d::Camera::NEAR_DISTANCE, c3d::Camera::FAR_DISTANCE);
}
}

c3d::VRContext::VRContext()
{
	createContext();
	createContextSession();
	createDevice();
	createDeviceSession();
	createReferenceSpace();
	pickSwapchainColorFormat();
	pickSwapchainDepthFormat();
	createProjectionLayer();

	_renderer.emplace(_projectionLayer->getDesc().extent, 2);

	_computeShader = cgpu::ComputeShaderState::create(
		Engine::getDeviceSession(),
		{
			.compute_shader = {.source = "Cyph3D/generic/2d copy.slang"},
		}
	);
}

bool c3d::VRContext::onUpdate(cgpu::CommandContext& cmdCtx, Camera& camera, const RenderRegistry& registry, bool sceneChanged, bool cameraChanged)
{
	xr::EventDataBuffer eventData{};
	while (_contextSession->pollEvent(eventData))
	{
		switch (eventData.type)
		{
		case xr::StructureType::EventDataEventsLost:
		{
			auto& eventsLost = reinterpret_cast<xr::EventDataEventsLost&>(eventData);
			spdlog::warn("Lost XR events: {}", eventsLost.lostEventCount);
			break;
		}
		case xr::StructureType::EventDataInstanceLossPending:
		{
			return false;
		}
		case xr::StructureType::EventDataInteractionProfileChanged:
		{
			auto& interactionProfileChanged = reinterpret_cast<xr::EventDataInteractionProfileChanged&>(eventData);
			if (interactionProfileChanged.session == _deviceSession->getHandle())
			{
				spdlog::info("Interaction profile changed.");
			}
			break;
		}
		case xr::StructureType::EventDataReferenceSpaceChangePending:
		{
			auto& referenceSpaceChangePending = reinterpret_cast<xr::EventDataReferenceSpaceChangePending&>(eventData);
			if (referenceSpaceChangePending.session == _deviceSession->getHandle())
			{
				spdlog::info("Reference space changed.");
			}
			break;
		}
		case xr::StructureType::EventDataSessionStateChanged:
		{
			auto& sessionStateChanged = reinterpret_cast<xr::EventDataSessionStateChanged&>(eventData);
			if (sessionStateChanged.session == _deviceSession->getHandle())
			{
				spdlog::info("State changed: {}.", xr::to_string(sessionStateChanged.state));

				switch (sessionStateChanged.state)
				{
				case xr::SessionState::Ready:
				{
					_deviceSession->begin();
					break;
				}
				case xr::SessionState::Stopping:
				{
					_deviceSession->end();
					break;
				}
				case xr::SessionState::Exiting:
				{
					return false;
				}
				case xr::SessionState::LossPending:
				{
					return false;
				}
				default:
					break;
				}
			}
			break;
		}
		default:
			std::unreachable();
		}
	}

	if (_deviceSession->isRunning())
	{
		auto frameState = _deviceSession->waitFrame();
		_deviceSession->beginFrame();

		std::vector<cvr::ILayerPtr> layers;
		if (frameState.shouldRender)
		{
			auto viewLocation = _deviceSession->locateViews(_referenceSpace, frameState.predictedDisplayTime);

			if (viewLocation.valid)
			{
				auto [colorImage, depthImage] = _projectionLayer->beginLayer();

				{
					auto cmdRec = cmdCtx.createRecorder(Engine::getDeviceSession()->getBestQueue(cgpu::Queue::Type::eGraphics));

					_renderer->submitDepthImage(depthImage);

					std::array<glm::mat4, 2> viewMatrices;
					std::array<glm::mat4, 2> projectionMatrices;
					for (auto [i, view] : std::views::enumerate(viewLocation.views))
					{
						viewMatrices[i] = xrPoseToViewMatrix(view.pose) * camera.getView();
						projectionMatrices[i] = xrFovToProjectionMatrix(view.fov);
					}

					auto renderedImage = _renderer->render(cmdRec, viewMatrices, projectionMatrices, camera.getExposure(), registry, sceneChanged, cameraChanged);

					cmdRec.computePass({
						.callback = [&](cgpu::ComputePassContext& ctx) {
							using namespace cgpu::shader_types;
							struct
							{
								uint2 u_extent;

								Texture2D<>::Handle u_src;
								WTexture2D<>::Handle u_dst;
							} parameters{};

							parameters.u_extent = _projectionLayer->getDesc().extent;

							for (uint32_t layer = 0; layer < 2; layer++)
							{
								parameters.u_src = ctx.getSampledImageDescriptor(renderedImage, {.layers = {{layer, 1}}});
								parameters.u_dst = ctx.getStorageImageDescriptor(colorImage, cgpu::StorageAccess::eWriteonly, {.format = vk::Format::eR8G8B8A8Unorm, .layers = {{layer, 1}}});
								ctx.dispatchThreads(_computeShader, {_projectionLayer->getDesc().extent, 1}, {16, 16, 1}, parameters);
							}
						},
					});

					cmdRec.submit();
				}

				_projectionLayer->endLayer(_referenceSpace, viewLocation.views, Camera::NEAR_DISTANCE, Camera::FAR_DISTANCE);

				layers.emplace_back(_projectionLayer);
			}
		}

		_deviceSession->endFrame(frameState.predictedDisplayTime, layers);
	}

	return true;
}

const std::string& c3d::VRContext::getRuntimeName() const
{
	return _contextSession->getRuntimeName();
}

void c3d::VRContext::createContext()
{
	auto context = cvr::Context::tryCreate({});
	if (!context)
	{
		throw std::runtime_error{"Failed to load OpenXR Runtime."};
	}

	auto vrContextCaps =
		cvr::Context::Capability::eCore;
	if (((*context)->getCapabilities() & vrContextCaps) != vrContextCaps)
	{
		throw std::runtime_error{"OpenXR Runtime does not support required extensions."};
	}

	_context = *context;
}

void c3d::VRContext::createContextSession()
{
	std::vector<const char*> requestedLayers;
#if !defined(NDEBUG)
	requestedLayers.emplace_back("XR_APILAYER_LUNARG_core_validation");
	requestedLayers.emplace_back("XR_APILAYER_KHRONOS_best_practices_validation");
#endif

	std::vector<const char*> enabledLayers;
	auto supportedLayers = _context->getAvailableLayers();
	for (const auto& layer : requestedLayers)
	{
		if (std::ranges::contains(supportedLayers, layer))
		{
			enabledLayers.emplace_back(layer);
		}
		else
		{
			spdlog::warn("VR layer {} is not available, disabling.");
		}
	}

	const auto& gpuContextSessionDesc = Engine::getDeviceSession()->getDevice()->getContextSession()->getDesc();
	_contextSession = cvr::ContextSession::create(
		_context,
		{
			.application_name = gpuContextSessionDesc.application_name,
			.application_version = gpuContextSessionDesc.application_version,
			.enabled_layers = enabledLayers,
		}
	);
}

void c3d::VRContext::createDevice()
{
	auto device = cvr::Device::tryCreate(
		_contextSession,
		{
			.form_factor = xr::FormFactor::HeadMountedDisplay,
		}
	);

	if (!device)
	{
		throw std::runtime_error{"Failed to acquire OpenXR System."};
	}

	if (!(*device)->isGPUDeviceSessionCompatible(Engine::getDeviceSession()))
	{
		throw std::runtime_error{"Used GPU device is not compatible with this OpenXR System."};
	}

	_device = *device;
}

void c3d::VRContext::createDeviceSession()
{
	_deviceSession = cvr::DeviceSession::create(
		_device,
		{
			.gpu_device_session = Engine::getDeviceSession(),
		}
	);
}

void c3d::VRContext::createReferenceSpace()
{
	_referenceSpace = cvr::ReferenceSpace::create(
		_deviceSession,
		{
			.type = xr::ReferenceSpaceType::Local,
		}
	);
}

void c3d::VRContext::pickSwapchainColorFormat()
{
	auto format = _deviceSession->selectBestSwapchainFormat({{vk::Format::eR8G8B8A8Srgb}});
	if (!format)
	{
		throw std::runtime_error{"Failed to find a suitable swapchain color format."};
	}

	_swapchainColorFormat = *format;
}

void c3d::VRContext::pickSwapchainDepthFormat()
{
	auto format = _deviceSession->selectBestSwapchainFormat({{vk::Format::eD32Sfloat}});
	if (!format)
	{
		throw std::runtime_error{"Failed to find a suitable swapchain depth format."};
	}

	_swapchainDepthFormat = *format;
}

void c3d::VRContext::createProjectionLayer()
{
	const auto& viewConfig = _deviceSession->getDevice()->getViewConfigViews().front();
	_projectionLayer = cvr::ProjectionLayer::create(
		_deviceSession,
		{
			.color_format = _swapchainColorFormat,
			.depth_format = _swapchainDepthFormat,
			.color_usages = xr::SwapchainUsageFlagBits::ColorAttachment | xr::SwapchainUsageFlagBits::UnorderedAccess,
			.depth_usages = xr::SwapchainUsageFlagBits::DepthStencilAttachment,
			.extent = {
				viewConfig.recommendedImageRectWidth,
				viewConfig.recommendedImageRectHeight,
			},
		}
	);
}
