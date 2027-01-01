#pragma once

#include <Cyph3D/Rendering/SceneRenderer/RasterizationSceneRenderer.h>

#include <CyphGPU/fwd.hpp>
#include <CyphVR/fwd.hpp>

namespace c3d
{
class VRContext
{
public:
	VRContext();

	bool onUpdate(cgpu::CommandContext& cmdCtx, Camera& camera, const RenderRegistry& registry, bool sceneChanged, bool cameraChanged);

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

	std::optional<RasterizationSceneRenderer> _renderer;

	cgpu::ComputeShaderStatePtr _computeShader;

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
