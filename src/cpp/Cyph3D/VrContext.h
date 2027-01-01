#pragma once

#include <Cyph3D/Rendering/SceneRenderer/SceneRenderer.h>

#include <CyphGPU/fwd.hpp>
#include <CyphVR/fwd.hpp>

namespace c3d
{
class Camera;

class VRContext
{
public:
	VRContext();

	bool onUpdate(cgpu::CommandContext& cmdCtx, Camera& camera, const RenderRegistry& registry, bool sceneChanged);

	const std::string& getRuntimeName() const;

private:
	cvr::ContextPtr _context;
	cvr::ContextSessionPtr _contextSession;
	cvr::DevicePtr _device;
	cvr::DeviceSessionPtr _deviceSession;
	cvr::ReferenceSpacePtr _referenceSpace;
	vk::Format _swapchainColorFormat;
	vk::Format _swapchainDepthFormat;
	cvr::ProjectionLayerPtr _projectionLayer;

	std::optional<std::unique_ptr<SceneRenderer>> _renderer;

	void createContext();
	void createContextSession();
	void createDevice();
	void createDeviceSession();
	void createReferenceSpace();
	void pickSwapchainColorFormat();
	void pickSwapchainDepthFormat();
	void createProjectionLayer();
};
}
