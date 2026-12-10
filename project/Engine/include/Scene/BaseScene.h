#pragma once
#include <memory>
#include <string>
#include "Math/Vector2.h"

namespace Engine {

class EngineBase;
class SceneManager;
class ICamera;
class PostProcess;

class BaseScene {

public:
	BaseScene();
	virtual ~BaseScene();

	virtual void Initialize(Engine::EngineBase* engine);
	virtual void Finalize() = 0;
	virtual void Update() = 0;
	virtual void Draw() = 0;
	virtual void Draw2D() = 0;
	virtual void Draw3D() = 0;
	virtual void DrawEditorUI() {}
	virtual void OnFileDropped(const std::string& filePath, Engine::Vector2 ndcPos) {}
	virtual void OnDragHovering(const std::string& filePath, Engine::Vector2 ndcPos) {}
	virtual void OnDragHoverEnd() {}

private:
	SceneManager* sceneManager_ = nullptr;

	Engine::ICamera* activeCamera_ = nullptr;

protected:
	std::unique_ptr<Engine::PostProcess> postProcess_ = nullptr;

public:
	virtual void SetSceneManger(SceneManager* sceneManager) {
		sceneManager_ = sceneManager;
	}

	void SetActiveCamera(Engine::ICamera* camera);

	Engine::ICamera* GetActiveCamera() const;

	Engine::PostProcess* GetPostProcess() const { return postProcess_.get(); }
};

} // namespace Engine