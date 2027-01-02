#pragma once

#include <Cyph3D/Timer.h>

#include <CyphGPU/fwd.hpp>
#include <memory>

namespace c3d
{
class DenoiserContext;
class Window;
class AssetManager;
class Scene;

class Engine
{
public:
	static void init();
	static void run();
	static void shutdown();

	static const cgpu::DeviceSessionPtr& getDeviceSession();
	static DenoiserContext& getDenoiserContext();
	static Window& getWindow();
	static AssetManager& getAssetManager();
	static Scene& getScene();
	static void setScene(std::unique_ptr<Scene>&& scene);
	static Timer& getTimer();

private:
	static cgpu::DeviceSessionPtr _deviceSession;
	static std::unique_ptr<DenoiserContext> _denoiserContext;
	static std::unique_ptr<Window> _window;
	static std::unique_ptr<AssetManager> _assetManager;
	static std::unique_ptr<Scene> _scene;

	static Timer _timer;
};
}
