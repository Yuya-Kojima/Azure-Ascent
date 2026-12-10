#include "Scene/BaseScene.h"
#include "Core/EngineBase.h"
#include "Renderer/PostProcess.h"

namespace Engine {

void BaseScene::Initialize(Engine::EngineBase* engine) {
	postProcess_ = std::make_unique<Engine::PostProcess>();
	postProcess_->Initialize(engine->GetDx12Core());
}

BaseScene::BaseScene() = default;
BaseScene::~BaseScene() = default;

void BaseScene::SetActiveCamera(Engine::ICamera* camera) {
	activeCamera_ = camera;
}

Engine::ICamera* BaseScene::GetActiveCamera() const {
	return activeCamera_;
}

} // namespace Engine