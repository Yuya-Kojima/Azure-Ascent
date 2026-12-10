#include "ReticleTunnel.h"
#include "Core/GameTime.h"
#include "Core/WindowSystem.h"
#include "Framework/JsonFile.h"
#include "Camera/ICamera.h"
#include "Input/Input.h"
#include "Math/MathUtil.h"
#include "Render/Renderer/SpriteRenderer.h"
#include "Debug/Logger.h"
#include "../../externals/nlohmann/json.hpp"
#include <string>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace {
const char* const kConfigDirectory = "resources/config";
const char* const kConfigPath = "resources/config/ReticleTunnelConfig.json";
constexpr int kSquareCornerCount = 4; // 四角の角の数
} // namespace

void ReticleTunnel::Initialize(Engine::SpriteRenderer* spriteRenderer) {
  spriteRenderer_ = spriteRenderer;
  LoadConfig();

  // 直線表現用のスプライトを生成（白テクスチャを使用）
  for (size_t i = 0; i < kMaxLineSprites; ++i) {
    lineSprites_[i] = std::make_unique<Engine::Sprite>();
    // 白色の基本スプライトとして初期化
    lineSprites_[i]->Initialize(spriteRenderer_, "white.png");
    // 直線の中央を中心に回転・スケーリングするためにアンカーポイントを (0.5, 0.5) に設定
    lineSprites_[i]->SetAnchorPoint({ 0.5f, 0.5f });
    const Engine::Vector4 kDefaultLineColor = { 0.0f, 0.9f, 1.0f, 0.85f };
    lineSprites_[i]->SetColor(kDefaultLineColor); // シアンカラー（高輝度）
  }

  ResetPosition();
}

void ReticleTunnel::ResetPosition() {
  position_ = { Engine::WindowSystem::kClientCenterX, Engine::WindowSystem::kClientCenterY };
  spinRot_ = 0.0f;
}

void ReticleTunnel::Update(Engine::Input* input, const Engine::ICamera* camera, const Engine::Vector3& playerPos, bool isLockOn) {
  if (!camera) return;

  // ロックオン時のLerpアニメーション更新 (数フレームで滑らかに開閉)
  constexpr float kLockOnLerpInStep = 0.15f;
  constexpr float kLockOnLerpOutStep = 0.20f;
  if (isLockOn) {
    lockOnLerp_ = (std::min)(lockOnLerp_ + kLockOnLerpInStep, 1.0f);
  } else {
    lockOnLerp_ = (std::max)(lockOnLerp_ - kLockOnLerpOutStep, 0.0f);
  }

  // -------------------------------------------------------------
  // 1. 入力によるダイレクトな 2D 照準移動
  // -------------------------------------------------------------
  Engine::Vector2 moveInput = { 0.0f, 0.0f };
  if (input) {
    // スティックおよび方向キー入力の取得
    moveInput.x = input->Pad().GetLeftX();
    moveInput.y = input->Pad().GetLeftY();
    if (moveInput.x == 0.0f && moveInput.y == 0.0f) {
      if (input->IsPressKey(DIK_W) || input->IsPressKey(DIK_UP)) moveInput.y += 1.0f;
      if (input->IsPressKey(DIK_S) || input->IsPressKey(DIK_DOWN)) moveInput.y -= 1.0f;
      if (input->IsPressKey(DIK_A) || input->IsPressKey(DIK_LEFT)) moveInput.x -= 1.0f;
      if (input->IsPressKey(DIK_D) || input->IsPressKey(DIK_RIGHT)) moveInput.x += 1.0f;
    }
  }

  // スティック入力からダイレクトに座標を動かす（慣性なし）
  position_.x += moveInput.x * config_.reticleMaxSpeed;
  position_.y -= moveInput.y * config_.reticleMaxSpeed; // 画面Y軸反転を考慮

  // 画面可動域内に制限
  constexpr float kMarginX = 60.0f;
  constexpr float kMarginY = 40.0f;
  position_.x = std::clamp(position_.x, kMarginX, Engine::WindowSystem::kClientWidthF - kMarginX);
  position_.y = std::clamp(position_.y, kMarginY, Engine::WindowSystem::kClientHeightF - kMarginY);

  // -------------------------------------------------------------
  // 2. 3D 視線レイ（Ray）および 3D 目標地点の計算
  // -------------------------------------------------------------
  float ndcX = (position_.x / Engine::WindowSystem::kClientWidthF) * 2.0f - 1.0f;
  float ndcY = 1.0f - (position_.y / Engine::WindowSystem::kClientHeightF) * 2.0f;

  Engine::Matrix4x4 viewMatrix = camera->GetViewMatrix();
  Engine::Matrix4x4 projectionMatrix = camera->GetProjectionMatrix();
  Engine::Matrix4x4 viewProjMatrix = Engine::Multiply(viewMatrix, projectionMatrix);

  const Engine::ICamera::WorldAxes cameraAxes = camera->GetWorldAxes();
  const Engine::Vector3 &cameraPos = cameraAxes.position;
  const Engine::Vector3 &cameraUp = cameraAxes.up;

  constexpr float kCameraFovDeg = 45.0f;
  float fovY = Engine::DegToRad(kCameraFovDeg);
  float maxMoveY = config_.targetDistance * std::tan(fovY * 0.5f);
  float maxMoveX = maxMoveY * Engine::WindowSystem::kClientAspectRatio;

  target3DPos_ = cameraAxes.position +
    cameraAxes.forward * config_.targetDistance +
    cameraAxes.right * (ndcX * maxMoveX) +
    cameraAxes.up * (ndcY * maxMoveY);

  Engine::Vector3 toTarget = target3DPos_ - playerPos;
  rayDirection_ = Engine::SafeNormalize(toTarget);

  // -------------------------------------------------------------
  // 3. 手前・中・奥の 3D 矩形頂点計算
  // -------------------------------------------------------------
  // ロックオン中だけトンネル全体を回し、解除後は最寄りの正位置（90度刻み）へ戻す
  if (isLockOn) {
    spinRot_ += config_.lockOnSpinSpeed * lockOnLerp_ * Engine::kFixedDeltaTime;
  } else {
    float uprightRot = std::round(spinRot_ / kQuarterTurn_) * kQuarterTurn_;
    spinRot_ = Engine::Lerp(spinRot_, uprightRot, config_.spinReturnRate);
  }

  // トンネルの起点：自機とカメラの間
  Engine::Vector3 tunnelOrigin = Engine::Lerp(playerPos, cameraPos, config_.originCameraBlend);

  // トンネルの奥の端：カメラからレティクルへ伸ばした線（弾とロックオンが使う照準）の上
  // 奥枠の中心点が画面上で照準と重なる
  Engine::Vector3 aimRayDirection = Engine::SafeNormalize(target3DPos_ - cameraPos);
  Engine::Vector3 tunnelEnd = cameraPos + aimRayDirection * config_.farDistance;
  Engine::Vector3 toTunnelEnd = tunnelEnd - tunnelOrigin;
  Engine::Vector3 tunnelDirection = Engine::SafeNormalize(toTunnelEnd);
  // 各枠は奥枠の距離に対する割合で並べ、奥枠がちょうど端に来るようにする
  float distanceScale = Engine::Length(toTunnelEnd) / config_.farDistance;

  auto CalculateSquareVertices = [&](float distance, float size, float rotation, Engine::Vector2 outScreen[kSquareCornerCount]) {
    Engine::Vector3 center = tunnelOrigin + tunnelDirection * (distance * distanceScale);

    // トンネルの向きに直交するローカルの右・上軸を外積で計算
    // cameraUpとtunnelDirectionの外積で「新しい右軸」を作成
    Engine::Vector3 rayRight = Engine::SafeNormalize(Engine::Cross(cameraUp, tunnelDirection));
    // tunnelDirectionとrayRightの外積で「新しい上軸」を作成
    Engine::Vector3 rayUp = Engine::Cross(tunnelDirection, rayRight);

    // 新しいローカル軸を元に回転を適用
    float cosR = std::cos(rotation);
    float sinR = std::sin(rotation);
    Engine::Vector3 rightAxis = rayRight * cosR + rayUp * sinR;
    Engine::Vector3 upAxis = rayRight * (-sinR) + rayUp * cosR;

    float halfS = size * 0.5f;
    Engine::Vector3 v3D[kSquareCornerCount] = {
      center - rightAxis * halfS + upAxis * halfS, // Top-Left
      center + rightAxis * halfS + upAxis * halfS, // Top-Right
      center + rightAxis * halfS - upAxis * halfS, // Bottom-Right
      center - rightAxis * halfS - upAxis * halfS  // Bottom-Left
    };

    for (int k = 0; k < kSquareCornerCount; ++k) {
      outScreen[k] = Engine::WorldToScreen(v3D[k], viewProjMatrix, Engine::WindowSystem::kClientWidthF, Engine::WindowSystem::kClientHeightF);
    }
  };

  Engine::Vector2 nearScreen[kSquareCornerCount];
  Engine::Vector2 midScreen[kSquareCornerCount];
  Engine::Vector2 farScreen[kSquareCornerCount];

  // ロックオン中は枠のサイズを広げる（最大1.3倍）
  constexpr float kLockOnSizeBoost = 0.3f;
  float sizeScale = 1.0f + (lockOnLerp_ * kLockOnSizeBoost);

  CalculateSquareVertices(config_.nearDistance, config_.nearSize * sizeScale, spinRot_, nearScreen);
  CalculateSquareVertices(config_.midDistance, config_.midSize * sizeScale, spinRot_, midScreen);
  CalculateSquareVertices(config_.farDistance, config_.farSize * sizeScale, spinRot_, farScreen);

  // -------------------------------------------------------------
  // 4. 2D 透視投影座標を直線スプライトへ適用
  // -------------------------------------------------------------
  size_t spriteIdx = 0;

  // ロックオン時のメイン色計算 (通常は水色、ロックオンで赤色へLerp)
  constexpr float kLockOnGbDrop = 0.8f;
  constexpr float kOutlineAlpha = 0.7f;
  constexpr float kOutlineExtraThickness = 2.0f;
  Engine::Vector4 mainColor = {
    0.0f + lockOnLerp_ * 1.0f, // R: 0.0 -> 1.0
    1.0f - lockOnLerp_ * kLockOnGbDrop, // G: 1.0 -> 0.2
    1.0f - lockOnLerp_ * kLockOnGbDrop, // B: 1.0 -> 0.2
    1.0f
  };
  const Engine::Vector4 outlineColor = { 0.0f, 0.0f, 0.0f, kOutlineAlpha }; // 縁取りの色（半透明の黒）

  // 縁取り（少し太い半透明の黒）とメインの線を重ねて1本の線を描く
  auto ApplyOutlinedLine = [&](Engine::Vector2 p1, Engine::Vector2 p2, float thickness) {
    UpdateLineSprite(spriteIdx++, p1, p2, thickness + kOutlineExtraThickness, outlineColor);
    UpdateLineSprite(spriteIdx++, p1, p2, thickness, mainColor);
  };

  // A. 接続線：各枠の同じ角どうしを結んで筒状にする
  // 枠線より先に描き、枠線の下に重ねる
  auto ApplyConnectors = [&](const Engine::Vector2 from[kSquareCornerCount], const Engine::Vector2 to[kSquareCornerCount], float alpha) {
    Engine::Vector4 color = mainColor;
    color.w = alpha;
    for (int i = 0; i < kSquareCornerCount; ++i) {
      UpdateLineSprite(spriteIdx++, from[i], to[i], config_.connectorThickness, color);
    }
  };
  ApplyConnectors(nearScreen, midScreen, config_.connectorNearAlpha);
  ApplyConnectors(midScreen, farScreen, config_.connectorFarAlpha);

  // B. 手前枠：角だけのかぎ括弧
  auto PointAlong = [](Engine::Vector2 from, Engine::Vector2 to, float t) {
    return Engine::Lerp(from, to, t);
  };
  auto ApplyCornerBrackets = [&](const Engine::Vector2 screen[kSquareCornerCount], float thickness) {
    for (int i = 0; i < kSquareCornerCount; ++i) {
      const Engine::Vector2& corner = screen[i];
      const Engine::Vector2& next = screen[(i + 1) % kSquareCornerCount];
      const Engine::Vector2& prev = screen[(i + kSquareCornerCount - 1) % kSquareCornerCount];
      ApplyOutlinedLine(corner, PointAlong(corner, next, config_.bracketRatio), thickness);
      ApplyOutlinedLine(corner, PointAlong(corner, prev, config_.bracketRatio), thickness);
    }
  };

  // C. 中・奥枠：四角の枠線
  auto ApplySquareLines = [&](const Engine::Vector2 screen[kSquareCornerCount], float thickness) {
    for (int i = 0; i < kSquareCornerCount; ++i) {
      ApplyOutlinedLine(screen[i], screen[(i + 1) % kSquareCornerCount], thickness);
    }
  };

  // 空気遠近法：奥に行くほど線を細くして立体感を強調
  constexpr float kMidThicknessRatio = 0.6f;
  constexpr float kFarThicknessRatio = 0.3f;
  ApplyCornerBrackets(nearScreen, config_.lineThickness);
  ApplySquareLines(midScreen, config_.lineThickness * kMidThicknessRatio);
  ApplySquareLines(farScreen, config_.lineThickness * kFarThicknessRatio);

  // D. 奥枠の中心点：弾が飛んでいく一点を示す
  Engine::Vector2 farCenter = PointAlong(farScreen[0], farScreen[2], 0.5f);
  float dotHalf = config_.centerDotSize * 0.5f;
  ApplyOutlinedLine({ farCenter.x - dotHalf, farCenter.y }, { farCenter.x + dotHalf, farCenter.y }, config_.centerDotSize);
}

void ReticleTunnel::UpdateLineSprite(size_t index, Engine::Vector2 p1, Engine::Vector2 p2, float thickness, const Engine::Vector4& color) {
  if (index >= kMaxLineSprites || !lineSprites_[index]) return;

  Engine::Line2DTransform transform = Engine::CalculateLine2DTransform(p1, p2, thickness);
  lineSprites_[index]->SetPosition(transform.position);
  lineSprites_[index]->SetSize(transform.size);
  lineSprites_[index]->SetRotation(transform.rotation);
  lineSprites_[index]->SetColor({color.x, color.y, color.z, color.w * alpha_});

  Engine::Transform uvTransform = { {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f} };
  lineSprites_[index]->Update(uvTransform);
}

void ReticleTunnel::Draw() {
  for (auto& sprite : lineSprites_) {
    if (sprite) {
      sprite->Draw();
    }
  }
}

void ReticleTunnel::VisitConfigValues(
    const std::function<void(const std::string& key, float& value)>& visit) {
  visit("reticleMaxSpeed", config_.reticleMaxSpeed);
  visit("nearDistance", config_.nearDistance);
  visit("midDistance", config_.midDistance);
  visit("farDistance", config_.farDistance);
  visit("nearSize", config_.nearSize);
  visit("midSize", config_.midSize);
  visit("farSize", config_.farSize);
  visit("originCameraBlend", config_.originCameraBlend);
  visit("lockOnSpinSpeed", config_.lockOnSpinSpeed);
  visit("lineThickness", config_.lineThickness);
  visit("targetDistance", config_.targetDistance);
  visit("spinReturnRate", config_.spinReturnRate);
  visit("bracketRatio", config_.bracketRatio);
  visit("connectorNearAlpha", config_.connectorNearAlpha);
  visit("connectorFarAlpha", config_.connectorFarAlpha);
  visit("connectorThickness", config_.connectorThickness);
  visit("centerDotSize", config_.centerDotSize);
}

void ReticleTunnel::DrawImGui() {
#ifdef USE_IMGUI
  ImGui::PushID("ReticleTunnel");
  ImGui::DragFloat("照準の最高速度", &config_.reticleMaxSpeed, 0.1f, 1.0f, 100.0f, "%.1f");
  ImGui::TextDisabled("枠の奥行き（カメラからの距離）");
  ImGui::DragFloat("手前の枠", &config_.nearDistance, 0.5f, 1.0f, 500.0f, "%.1f");
  ImGui::DragFloat("中の枠", &config_.midDistance, 0.5f, 1.0f, 500.0f, "%.1f");
  ImGui::DragFloat("奥の枠", &config_.farDistance, 0.5f, 1.0f, 500.0f, "%.1f");
  ImGui::TextDisabled("枠の大きさ");
  ImGui::DragFloat("手前の枠の大きさ", &config_.nearSize, 0.05f, 0.1f, 20.0f, "%.2f");
  ImGui::DragFloat("中の枠の大きさ", &config_.midSize, 0.05f, 0.1f, 20.0f, "%.2f");
  ImGui::DragFloat("奥の枠の大きさ", &config_.farSize, 0.05f, 0.1f, 20.0f, "%.2f");
  ImGui::DragFloat("起点（0=自機、1=カメラ）", &config_.originCameraBlend, 0.01f, 0.0f, 1.0f, "%.2f");
  ImGui::DragFloat("ロックオン中の回る速さ（ラジアン/秒）", &config_.lockOnSpinSpeed, 0.1f, 0.0f, 30.0f, "%.1f");
  ImGui::DragFloat("枠線の太さ（ピクセル）", &config_.lineThickness, 0.1f, 0.5f, 10.0f, "%.1f");
  ImGui::DragFloat("射撃目標までの距離", &config_.targetDistance, 1.0f, 10.0f, 5000.0f, "%.0f");
  ImGui::DragFloat("ロックオン解除後に戻る速さ", &config_.spinReturnRate, 0.01f);
  ImGui::DragFloat("手前枠の角かぎの長さの割合", &config_.bracketRatio, 0.01f);
  ImGui::DragFloat("手前→中の接続線の不透明度", &config_.connectorNearAlpha, 0.01f);
  ImGui::DragFloat("中→奥の接続線の不透明度", &config_.connectorFarAlpha, 0.01f);
  ImGui::DragFloat("接続線の太さ（ピクセル）", &config_.connectorThickness, 0.1f);
  ImGui::DragFloat("奥枠の中心点の大きさ（ピクセル）", &config_.centerDotSize, 0.1f);
  if (ImGui::Button("照準を保存")) {
    SaveConfig();
  }
  ImGui::SameLine();
  if (ImGui::Button("読み直す")) {
    LoadConfig();
  }
  ImGui::PopID();
#endif // USE_IMGUI
}

void ReticleTunnel::LoadConfig() {
  nlohmann::json root;
  if (!LoadJsonFile(kConfigPath, root)) {
    return;
  }
  // ファイルにないキーは今の値のまま
  VisitConfigValues([&](const std::string& key, float& value) {
    if (root.contains(key) && root[key].is_number()) {
      value = root[key].get<float>();
    }
  });
}

void ReticleTunnel::SaveConfig() {
  nlohmann::json root;
  VisitConfigValues([&](const std::string& key, float value) { root[key] = value; });
  SaveJsonFile(kConfigPath, root);
}
