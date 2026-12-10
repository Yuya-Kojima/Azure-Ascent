#include "MenuInput.h"
#include "Input/Input.h"
#include "Input/InputKeyState.h"
#include "Scene/SceneManager.h"

namespace MenuInput {

bool IsDecideTriggered(Engine::Input *input) {
  // シーンの切り替え中は、前のシーンの決定が次のシーンに届かないよう受け付けない
  if (Engine::SceneManager::GetInstance()->IsTransitioning()) {
    return false;
  }
  return input->IsTriggerKey(DIK_SPACE) || input->IsPadTrigger(Engine::PadButton::A);
}

bool IsSkipHeld(Engine::Input *input) {
  return input->IsPressKey(DIK_SPACE) || input->IsPadPress(Engine::PadButton::A) ||
         input->IsPadPress(Engine::PadButton::Start);
}

bool IsPauseTriggered(Engine::Input *input) {
  if (Engine::SceneManager::GetInstance()->IsTransitioning()) {
    return false;
  }
  return input->IsTriggerKey(DIK_ESCAPE) || input->IsPadTrigger(Engine::PadButton::Start);
}

bool IsBackTriggered(Engine::Input *input) {
  if (Engine::SceneManager::GetInstance()->IsTransitioning()) {
    return false;
  }
  return input->IsTriggerKey(DIK_ESCAPE) || input->IsPadTrigger(Engine::PadButton::Start) ||
         input->IsPadTrigger(Engine::PadButton::B);
}

bool IsUpTriggered(Engine::Input *input) {
  return input->IsTriggerKey(DIK_W) || input->IsTriggerKey(DIK_UP) ||
         input->IsPadTrigger(Engine::PadButton::DPadUp);
}

bool IsDownTriggered(Engine::Input *input) {
  return input->IsTriggerKey(DIK_S) || input->IsTriggerKey(DIK_DOWN) ||
         input->IsPadTrigger(Engine::PadButton::DPadDown);
}

bool IsLeftTriggered(Engine::Input *input) {
  return input->IsTriggerKey(DIK_A) || input->IsTriggerKey(DIK_LEFT) ||
         input->IsPadTrigger(Engine::PadButton::DPadLeft);
}

bool IsRightTriggered(Engine::Input *input) {
  return input->IsTriggerKey(DIK_D) || input->IsTriggerKey(DIK_RIGHT) ||
         input->IsPadTrigger(Engine::PadButton::DPadRight);
}

} // namespace MenuInput
