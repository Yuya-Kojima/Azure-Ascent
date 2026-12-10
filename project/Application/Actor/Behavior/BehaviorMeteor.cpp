#include "BehaviorMeteor.h"
#include "Core/GameTime.h"
#include "Actor/Enemy.h"
#include "Actor/Player.h"
#include "Camera/RailCamera.h"
#include "Math/MathUtil.h"
#include <cmath>

BehaviorMeteor::BehaviorMeteor() : stateTimer_(0.0f) {}
BehaviorMeteor::BehaviorMeteor(Config config) : config_(config), stateTimer_(0.0f) {}

void BehaviorMeteor::Update(Enemy* enemy) {
  if (!enemy) return;

  stateTimer_ += Engine::kFixedDeltaTime;

  auto camera = enemy->GetCamera();
  auto player = enemy->GetPlayer();
  if (!camera || !player) return;

  Engine::Vector3 currentCameraPos = camera->GetTranslate();
  if (isFirstFrame_) {
    previousCameraPos_ = currentCameraPos;
    isFirstFrame_ = false;
  }
  Engine::Vector3 cameraDelta = {
      currentCameraPos.x - previousCameraPos_.x,
      currentCameraPos.y - previousCameraPos_.y,
      currentCameraPos.z - previousCameraPos_.z
  };
  previousCameraPos_ = currentCameraPos;

  if (state_ == State::Wait) {
    // 待機中はカメラ相対位置を維持
    enemy->GetTransform().translate = enemy->BaseToWorld(enemy->GetSpawnOffset());

    // プレイヤーの方を向く
    Engine::Vector3 playerPos = player->GetTransform().translate;
    Engine::Vector3 myPos = enemy->GetTransform().translate;
    Engine::Vector3 dirToPlayer = {
        playerPos.x - myPos.x,
        playerPos.y - myPos.y,
        playerPos.z - myPos.z
    };
    enemy->GetTransform().rotate.y = std::atan2(dirToPlayer.x, dirToPlayer.z);

    // waitSeconds 後に突撃開始
    if (stateTimer_ >= config_.waitSeconds) {
      state_ = State::Charge;
      stateTimer_ = 0.0f;
      
      // 突撃速度の計算
      constexpr float kMinDirectionLength = 0.001f; // 向きとして扱える最小の長さ
      if (Length(dirToPlayer) > kMinDirectionLength) {
        float chargeSpeed = enemy->GetSpeed() * config_.chargeSpeedScale;
        chargeVelocity_ = Normalize(dirToPlayer) * chargeSpeed;
      }
    }
  } else if (state_ == State::Charge) {
    // 突撃状態（ワールド座標で等速直線運動 ＋ カメラの移動量を加算）
    // カメラの移動量を足すことで、自機が動かなければ必ず命中するようになる
    enemy->GetTransform().translate.x += chargeVelocity_.x + cameraDelta.x;
    enemy->GetTransform().translate.y += chargeVelocity_.y + cameraDelta.y;
    enemy->GetTransform().translate.z += chargeVelocity_.z + cameraDelta.z;
  }
}
