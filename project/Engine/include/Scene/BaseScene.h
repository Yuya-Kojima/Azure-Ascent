#pragma once
#include <memory>
#include <string>
#include "Math/Vector2.h"

class EngineBase;
class SceneManager;
class ICamera;
class PostProcess;

class BaseScene {

public:
	BaseScene();
	virtual ~BaseScene();

	virtual void Initialize(EngineBase* engine);
	virtual void Finalize() = 0;
	virtual void Update() = 0;
	virtual void Draw() = 0;
	virtual void Draw2D() = 0;
	virtual void Draw3D() = 0;
	virtual void DrawEditorUI() {}
	virtual void OnFileDropped(const std::string& filePath, Vector2 ndcPos) {}
	virtual void OnDragHovering(const std::string& filePath, Vector2 ndcPos) {}
	virtual void OnDragHoverEnd() {}

private:
	SceneManager* sceneManager_ = nullptr;

	ICamera* activeCamera_ = nullptr;

protected:
	std::unique_ptr<PostProcess> postProcess_ = nullptr;

public:
	virtual void SetSceneManger(SceneManager* sceneManager) {
		sceneManager_ = sceneManager;
	}

	void SetActiveCamera(ICamera* camera);

	ICamera* GetActiveCamera() const;

	PostProcess* GetPostProcess() const { return postProcess_.get(); }
};
