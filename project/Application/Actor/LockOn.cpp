#include "LockOn.h"
#include "Core/GameTime.h"
#include "Core/WindowSystem.h"
#include "Audio/SoundManager.h"
#include "Framework/ConfigValue.h"
#include "Math/MathUtil.h"
#include "Framework/BaseActor.h"
#include "Render/Object3d/Object3d.h"
#include <cmath>
#include <algorithm>

namespace {
// ロックオンの調整値のファイル
const char *const kLockOnConfigPath = "resources/config/LockOnConfig.json";
constexpr float kInitialReticleSize = 64.0f;                // マーカーの作ったときの大きさ（px）
const Engine::Vector4 kInitialReticleColor = {0.3f, 1.2f, 1.8f, 1.0f}; // マーカーの作ったときの色
constexpr int kAxisCount = 3;                                // 陰の判定で調べる軸の数（x・y・z）
} // namespace

void LockOn::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  LoadConfigFile(kLockOnConfigPath, config_);

  // ロックオンマーカー用スプライトを生成・初期化（最大表示数分）
  for (size_t i = 0; i < kMaxDisplayReticles; ++i) {
    reticles_[i] = std::make_unique<Engine::Sprite>();
    reticles_[i]->Initialize(spriteRenderer, "resources/lockon_marker.png");
    reticles_[i]->SetAnchorPoint({0.5f, 0.5f}); // 回転・拡大の中心をスプライト中央に設定
    reticles_[i]->SetSize({kInitialReticleSize, kInitialReticleSize});
    reticles_[i]->SetColor(kInitialReticleColor);
  }

  targetInfos_.clear();
  lockOnDelayTimer_ = 0;
}

void LockOn::Clear() {
  targetInfos_.clear();
  lockOnDelayTimer_ = 0;
}

void LockOn::ClearLocking() {
  targetInfos_.erase(
      std::remove_if(targetInfos_.begin(), targetInfos_.end(),
                     [](const TargetInfo &info) {
                       return info.state == TargetState::Locking;
                     }),
      targetInfos_.end());
  lockOnDelayTimer_ = 0;
}

void LockOn::OnHomingFired() {
  // 発射時：現在捕捉中の敵をすべて追尾中状態へ昇格させる
  for (auto &info : targetInfos_) {
    if (info.state == TargetState::Locking) {
      info.state = TargetState::Tracking;
    }
  }
  lockOnDelayTimer_ = 0;
}

void LockOn::RemoveTrackingTarget(Engine::BaseActor *target) {
  if (!target)
    return;

  auto it = std::find_if(
      targetInfos_.begin(), targetInfos_.end(), [target](const TargetInfo &info) {
        return info.actor.Get() == target && info.state == TargetState::Tracking;
      });
  if (it != targetInfos_.end()) {
    targetInfos_.erase(it);
  }
}

std::vector<Engine::BaseActor *> LockOn::GetTargets() const {
  std::vector<Engine::BaseActor *> targets;
  targets.reserve(targetInfos_.size());
  for (const auto &info : targetInfos_) {
    Engine::BaseActor *actor = info.actor.Get();
    if (info.state == TargetState::Locking && actor && !actor->IsDead()) {
      targets.push_back(actor);
    }
  }
  return targets;
}

size_t LockOn::GetLockingCount() const {
  return std::count_if(
      targetInfos_.begin(), targetInfos_.end(),
      [](const TargetInfo &info) { return info.state == TargetState::Locking; });
}

void LockOn::Update(const std::vector<Engine::BaseActor *> &inputTargets,
                    const Engine::Matrix4x4 &viewProjectionMatrix,
                    Engine::Vector2 reticlePos,
                    bool isLockOnMode, float lockOnRadius,
                    const Engine::Vector3 &eyePosition) {

  viewProjectionMatrix_ = viewProjectionMatrix; // 描画用にキャッシュ

  // 撃破などで消滅した敵をリストから除外
  for (auto it = targetInfos_.begin(); it != targetInfos_.end();) {
    Engine::BaseActor *actor = it->actor.Get();
    if (!actor || actor->IsDead()) {
      it = targetInfos_.erase(it);
    } else {
      it->lockTime += Engine::kFixedDeltaTime; // ロックオン・追尾経過時間を加算
      ++it;
    }
  }

  // --------------------------------------------------
  //  ロックオン対象を探す処理
  // --------------------------------------------------

  if (lockOnDelayTimer_ > 0) {
    lockOnDelayTimer_--;
  }

  // 現在準備中（Locking）の敵数を取得
  size_t lockingCount = GetLockingCount();

  // ロックオンモード（長押し中）かつ、1回の上限および総表示上限未満、ディレイ明けの場合のみ追加
  if (isLockOnMode && lockingCount < kMaxLockOnPerVolley &&
      targetInfos_.size() < kMaxDisplayReticles && lockOnDelayTimer_ <= 0) {
    for (Engine::BaseActor *target : inputTargets) {
      if (!target || target->IsDead())
        continue;

      // すでに捕捉中、または現在弾が追尾中の敵は除外（二重ロックオン・無駄撃ち防止）
      bool alreadyLocked = false;
      for (const auto &info : targetInfos_) {
        if (info.actor.Get() == target) {
          alreadyLocked = true;
          break;
        }
      }
      if (alreadyLocked)
        continue;

      Engine::Vector3 worldPos = target->GetTransform().translate;
      Engine::Vector2 screenPos =
          Engine::WorldToScreen(worldPos, viewProjectionMatrix, Engine::WindowSystem::kClientWidthF, Engine::WindowSystem::kClientHeightF);

      // 照準と敵の画面上の距離を計算
      float dx = screenPos.x - reticlePos.x;
      float dy = screenPos.y - reticlePos.y;
      float dist = std::sqrt(dx * dx + dy * dy);

      // 照準の範囲内でも、箱の陰にいる敵はロックしない
      if (dist <= lockOnRadius && !IsHidden(eyePosition, worldPos)) {
        targetInfos_.push_back({target, 0.0f, TargetState::Locking});

        // 現在ロックオン中の敵数（今回のターゲットを含む）をカウント
        size_t lockCount = 0;
        for (const auto &info : targetInfos_) {
          if (info.state == TargetState::Locking) {
            lockCount++;
          }
        }

        // ロックオン数に応じて音階を上げる（半音1つで周波数は 2^(1/12) 倍）
        // 1体目: ド 1.00, 2体目: レ 約1.12, 3体目: ミ 約1.26 ... 8体目: 高いド 2.00
        size_t scaleIndex = (std::min)(lockCount, kMaxLockOnPerVolley) - 1;
        float semitones = static_cast<float>(config_.scaleSemitones[scaleIndex]);
        float pitchRatio = std::pow(2.0f, semitones / kSemitonesPerOctave);
        Engine::SoundManager::GetInstance()->PlaySE("lockon", 1.0f, pitchRatio);

        lockOnDelayTimer_ = config_.lockOnIntervalFrames; // ディレイを開始
        break; // 1フレームに1体ずつロックオンする
      }
    }
  }
}

bool LockOn::IsHidden(const Engine::Vector3 &from, const Engine::Vector3 &to) const {
  if (!occluders_) {
    return false;
  }
  for (const Engine::Matrix4x4 &worldToBox : *occluders_) {
    // 線分を箱の中の座標へ移すと、箱は -1〜1 の立方体になる
    const Engine::Vector3 a = Engine::TransformPoint(from, worldToBox);
    const Engine::Vector3 b = Engine::TransformPoint(to, worldToBox);
    const float start[kAxisCount] = {a.x, a.y, a.z};
    const float delta[kAxisCount] = {b.x - a.x, b.y - a.y, b.z - a.z};

    // 軸ごとに、線分が -1〜1 の幅に入っている範囲（線分上の割合 0〜1）を重ねていく
    float enter = 0.0f;
    float leave = 1.0f;
    for (int axis = 0; axis < kAxisCount && enter <= leave; ++axis) {
      if (std::abs(delta[axis]) < kParallelEpsilon) {
        // この軸に平行な線分は、幅の外にあれば箱に当たらない
        if (std::abs(start[axis]) > 1.0f) {
          leave = -1.0f;
        }
        continue;
      }
      float t1 = (-1.0f - start[axis]) / delta[axis];
      float t2 = (1.0f - start[axis]) / delta[axis];
      if (t1 > t2) {
        std::swap(t1, t2);
      }
      enter = (std::max)(enter, t1);
      leave = (std::min)(leave, t2);
    }
    if (enter <= leave) {
      return true;
    }
  }
  return false;
}

void LockOn::DrawConfigImGui() { ::DrawConfigImGui(kLockOnConfigPath, config_); }

void LockOn::Draw() {
  const float baseSize = config_.markerSize;
  const float convergeSeconds = config_.convergeSeconds;
  const float flyInRatio = config_.flyInRatio;

  size_t drawCount = std::min(targetInfos_.size(), reticles_.size());

  for (size_t i = 0; i < drawCount; ++i) {
    Engine::BaseActor *target = targetInfos_[i].actor.Get();
    if (!target)
      continue;

    Engine::Vector3 targetPos = target->GetTransform().translate;
    Engine::Vector2 screenPos =
        Engine::WorldToScreen(targetPos, viewProjectionMatrix_, Engine::WindowSystem::kClientWidthF, Engine::WindowSystem::kClientHeightF);

    reticles_[i]->SetPosition(screenPos);

    float elapsed = targetInfos_[i].lockTime;
    float currentSize = baseSize;
    float alpha = 1.0f;
    float rotation = 0.0f;

    if (targetInfos_[i].state == TargetState::Locking) {
      // --- 捕捉中（発射前）：画面手前から巨大マーカーが飛来し、激突（めり込み反発） ---
      const Engine::Vector3 &lockingColor = config_.lockingColor;
      if (elapsed < convergeSeconds) {
        float t = elapsed / convergeSeconds;

        if (t < flyInRatio) {
          // 前半：巨大な大きさから潰れた大きさまで猛スピードで飛んできて潰れる
          float t1 = t / flyInRatio;
          float easeIn = t1 * t1 * t1; // イージングイン（激突直前が最速）
          currentSize = Engine::Lerp(baseSize * config_.flyInStartScale, baseSize * config_.squashScale, easeIn);
          alpha = Engine::Lerp(0.0f, 1.0f, easeIn);
        } else {
          // 後半：潰れた大きさから基本の大きさに反発して戻る
          float t2 = (t - flyInRatio) / (1.0f - flyInRatio);
          float easeOut = Engine::EaseOutQuad(t2);
          currentSize = Engine::Lerp(baseSize * config_.squashScale, baseSize, easeOut);
          alpha = 1.0f;
        }

        rotation = (1.0f - t) * config_.flyInSpin; // 大きく回転しながら飛んでくる
        reticles_[i]->SetColor({lockingColor.x, lockingColor.y, lockingColor.z, alpha});
      } else {
        // --- 捕捉中（発射前）：収束完了後のループ（待機） ---
        float loopTime = elapsed - convergeSeconds;
        rotation = loopTime * config_.lockingSpinSpeed;
        float pulse = 1.0f + std::sin(loopTime * config_.lockingPulseSpeed) * config_.lockingPulseAmount;
        currentSize = baseSize * pulse;
        alpha = 1.0f;
        reticles_[i]->SetColor({lockingColor.x, lockingColor.y, lockingColor.z, alpha});
      }
    } else {
      // --- 追尾中（発射後）：敵に吸着・追尾中を明示 ---
      float pulse = 1.0f + std::sin(elapsed * config_.trackingPulseSpeed) * config_.trackingPulseAmount;
      currentSize = (baseSize * config_.trackingScale) * pulse;
      rotation = config_.trackingAngle;
      reticles_[i]->SetColor(config_.trackingColor);
    }

    reticles_[i]->SetSize({currentSize, currentSize});
    reticles_[i]->SetRotation(rotation);

    Engine::Transform defaultUV;
    defaultUV.scale = {1.0f, 1.0f, 1.0f};
    defaultUV.rotate = {0.0f, 0.0f, 0.0f};
    defaultUV.translate = {0.0f, 0.0f, 0.0f};
    reticles_[i]->Update(defaultUV);

    reticles_[i]->Draw();
  }
}
