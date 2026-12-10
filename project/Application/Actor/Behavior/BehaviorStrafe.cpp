#include "BehaviorStrafe.h"
#include "Core/GameTime.h"
#include "Actor/Enemy.h"
#include "Actor/Player.h"
#include "Camera/RailCamera.h"
#include "Actor/EnemyBullet.h"
#include "Framework/ActorManager.h"
#include "Framework/PrefabManager.h"
#include "Math/MathUtil.h"
#include <cmath>

BehaviorStrafe::BehaviorStrafe() : stateTimer_(0.0f), shotTimer_(0) {}
BehaviorStrafe::BehaviorStrafe(Config config) : config_(config), stateTimer_(0.0f), shotTimer_(0) {}

void BehaviorStrafe::Update(Enemy* enemy) {
  if (!enemy) return;

  stateTimer_ += Engine::kFixedDeltaTime;
  shotTimer_++;

  auto camera = enemy->GetCamera();
  auto player = enemy->GetPlayer();
  if (!camera || !player) return;

  float aliveTime = enemy->GetAliveTime();
  float speed = enemy->GetSpeed(); 
  const Engine::Vector3& spawnOffset = enemy->GetSpawnOffset();

  // 横断方向の決定 (右からなら左へ、左からなら右へ)
  float direction = (spawnOffset.x > 0.0f) ? -1.0f : 1.0f;
  float currentXOffset = spawnOffset.x + (direction * speed * aliveTime * Engine::kFixedFps);
  
  enemy->GetTransform().translate = enemy->BaseToWorld({currentXOffset, spawnOffset.y, spawnOffset.z});

  // 正面（手前）を向かせる
  enemy->GetTransform().rotate.y = Engine::kPi; 

  // 射撃（手前に向かって弾をばらまく）
  if (shotTimer_ >= config_.fireIntervalFrames) {
    shotTimer_ = 0;
    
    // カメラの前方（手前）へ向かうベクトル
    float bulletSpeed = config_.bulletSpeed;
    Engine::Vector3 bulletVelocity = enemy->GetBaseForward() * -bulletSpeed;

    EnemyBullet::Spawn(enemy->GetTransform().translate, bulletVelocity, player);
  }
}
