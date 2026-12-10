#include "Camera/BossCameraDirector.h"
#include "Core/GameTime.h"
#include "Camera/RailCamera.h"
#include "Framework/ConfigValue.h"
#include "Math/MathUtil.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace {
constexpr float kFrameTime = Engine::kFixedDeltaTime; // 1 フレームの秒数

// 出来事 1 つぶんの揺れ
struct EventShake {
  Boss::CameraEvent event; // 揺らす出来事
  float intensity;         // 揺れの強さ
  float seconds;           // 揺れる秒数
};

// ボスのカメラの調整値のファイル
const char *const kBossCameraConfigPath = "resources/config/BossCameraConfig.json";

// 度をラジアンに直す
float ToRadians(float degrees) { return degrees * (Engine::kPi / Engine::kHalfCircleDegrees); }
} // namespace

BossCameraDirector::Config BossCameraDirector::config_;

void BossCameraDirector::LoadConfig() { LoadConfigFile(kBossCameraConfigPath, config_); }

void BossCameraDirector::DrawConfigImGui() { ::DrawConfigImGui(kBossCameraConfigPath, config_); }

void BossCameraDirector::OnEvent(Boss::CameraEvent event, RailCamera &railCamera) {
  // 出来事ごとの揺れの表（表にない出来事では揺らさない）
  const std::array<EventShake, 5> eventShakes = {{
      {Boss::CameraEvent::CounterSucceeded, config_.counterShake.x, config_.counterShake.y},      // カウンター成功
      {Boss::CameraEvent::BarrageFired, config_.barrageShake.x, config_.barrageShake.y},          // 弾をばらまいた
      {Boss::CameraEvent::MissilesDeployed, config_.missileShake.x, config_.missileShake.y},      // ミサイルを出した
      {Boss::CameraEvent::DashStarted, config_.dashShake.x, config_.dashShake.y},                 // 突進を始めた
      {Boss::CameraEvent::TransitionEnded, config_.transitionShake.x, config_.transitionShake.y}, // 形態変化が終わった
  }};
  // 表にある出来事なら、その強さと秒数で揺らす
  const auto shake = std::find_if(eventShakes.begin(), eventShakes.end(),
                                  [event](const EventShake &s) { return s.event == event; });
  if (shake != eventShakes.end()) {
    railCamera.Shake(shake->intensity, shake->seconds);
  }

  // 形態変化の出来事では、寄る・戻す流れを始める
  switch (event) {
  case Boss::CameraEvent::TransitionStarted:
    flow_ = Flow::ZoomIn;
    flowTimer_ = 0.0f;
    break;
  case Boss::CameraEvent::TransitionEnded:
    // 画角と注視は寄ったまま、戻す流れへ移る
    flow_ = Flow::PullBack;
    flowTimer_ = 0.0f;
    break;
  default:
    break;
  }
}

void BossCameraDirector::Update(const Boss *boss, RailCamera &railCamera) {
  if (flow_ == Flow::None) {
    return;
  }
  if (!boss) {
    Finish(railCamera);
    return;
  }
  flowTimer_ += kFrameTime;
  const Engine::Vector3 &bossPos = boss->GetTransform().translate;

  if (flow_ == Flow::ZoomIn) {
    // 最初の config_.zoomInSeconds 秒で画角を狭め、同じ緩急で注視を強めて、そのまま保つ
    const float easeZoom = Engine::EaseSmoothStep(flowTimer_ / config_.zoomInSeconds);
    railCamera.SetFov(std::lerp(RailCamera::kDefaultFov_, ToRadians(config_.zoomFovDegrees), easeZoom));
    railCamera.SetFocus(bossPos, easeZoom);
    // 形態変化が進むほど揺れを強める
    railCamera.Shake(config_.zoomInShakeMaxIntensity * boss->GetTransitionProgress(), config_.zoomInShakeSeconds);
    return;
  }

  // 寄ったまま config_.holdSeconds 秒保ち、その後 config_.pullBackSeconds 秒で画角と注視を戻す（イーズアウト）
  float pullBackT = 0.0f;
  if (flowTimer_ > config_.holdSeconds) {
    pullBackT = (std::min)((flowTimer_ - config_.holdSeconds) / config_.pullBackSeconds, 1.0f);
  }
  const float easePullBack = Engine::EaseOutCubic(pullBackT);
  railCamera.SetFov(std::lerp(ToRadians(config_.zoomFovDegrees), RailCamera::kDefaultFov_, easePullBack));
  railCamera.SetFocus(bossPos, 1.0f - easePullBack);
  if (flowTimer_ >= config_.holdSeconds + config_.pullBackSeconds) {
    Finish(railCamera);
  }
}

void BossCameraDirector::Reset() {
  flow_ = Flow::None;
  flowTimer_ = 0.0f;
}

void BossCameraDirector::Finish(RailCamera &railCamera) {
  railCamera.SetFov(RailCamera::kDefaultFov_);
  railCamera.ClearFocus();
  Reset();
}
