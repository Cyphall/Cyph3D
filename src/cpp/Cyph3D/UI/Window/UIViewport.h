#pragma once

#include <Cyph3D/Rendering/RenderRegistry.h>
#include <Cyph3D/Scene/Camera.h>
#include <Cyph3D/UI/ObjectPicker.h>
#include <Cyph3D/VrContext.h>

#include <CyphGPU/fwd.hpp>
#include <ImGuizmo.h>
#include <memory>

namespace c3d
{
class SceneRenderer;

class UIViewport
{
public:
	static void show(cgpu::CommandContext& commandContext);

	static Camera& getCamera();
	static void setCamera(const Camera& camera);

	static bool isFullscreen();

	static void init();
	static void shutdown();

	static bool isVREnabled();

private:
	enum class RendererType
	{
		Rasterization,
		PathTracing
	};

	static std::unique_ptr<SceneRenderer> _sceneRenderer;
	static RendererType _sceneRendererType;
	static uint64_t _sceneChangeVersion;

	static glm::uvec2 _previousViewportSize;

	static Camera _camera;
	static bool _cameraFocused;
	static bool _cameraChanged;
	static glm::vec2 _lockedCursorPos;

	static bool _fullscreen;

	static bool _leftClickPressedOnViewport;
	static glm::vec2 _leftClickPressPos;

	static ImGuizmo::OPERATION _gizmoMode;
	static ImGuizmo::MODE _gizmoSpace;

	static RenderRegistry _renderRegistry;

	static std::unique_ptr<ObjectPicker> _objectPicker;

	static std::optional<cgpu::ImagePtr> _lastViewportImage;

	static std::optional<VRContext> _vrContext;
	static std::string _vrInitFailedReason;

	static void drawGizmo(glm::vec2 viewportStart, glm::vec2 viewportSize);
	static void drawHeader();
};
}
