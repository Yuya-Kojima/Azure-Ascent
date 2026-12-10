#include "Actor/Enemy.h"
#include "Core/WindowSystem.h"
#include "Actor/EnemyLights.h"
#include "Actor/Player.h"
#include "Audio/SoundManager.h"
#include "Behavior/IEnemyBehavior.h"
#include "Camera/RailCamera.h"
#include "Collision/CollisionManager.h"
#include "Collision/SphereCollider.h"
#include "Core/GameTime.h"
#include "Debug/Logger.h"
#include "Effect/EffectManager.h"
#include "Effect/EnemyDebris.h"
#include "Effect/FractureCache.h"
#include "Effect/FractureDebris.h"
#include "Framework/ActorManager.h"
#include "Framework/PrefabManager.h"
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include "Render/Particle/IParticleEmitter.h"
#include "Render/Particle/ParticleEmitter.h"
#include "Render/Particle/ParticleManager.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {
constexpr float kDefaultColliderRadius = 0.8f;   // 敵の当たり判定の半径（モデルの大きさに対する割合）
constexpr float kDespawnScreenMargin = 80.0f;    // 自動消滅で画面内とみなす余白（ピクセル）
constexpr float kDespawnMinAliveTime = 2.0f;     // 自動消滅できるまでの出現からの時間（秒）
constexpr float kDespawnBehindDistance = -10.0f; // 自動消滅するカメラ前方向の距離（m、負は後ろ）
constexpr float kMinFaceDistance = 0.001f;       // 自機へ向きを合わせる最小の距離
constexpr float kPopInSeconds = 0.25f;           // 出現時に拡大して現れる時間（秒）
constexpr int kSelfDestructDamage = 999;         // 自機に体当たりしたときに自分が受けるダメージ
constexpr float kBehindCameraScreenPos = -5000.0f; // カメラ後方とみなすスクリーン座標のしきい値（ピクセル）
} // namespace

Enemy::Enemy() = default;

Enemy::~Enemy() {
  if (collider_) {
    Engine::CollisionManager::GetInstance()->Remove(collider_.get());
  }
}

void Enemy::Initialize() {
  // 敵のコライダーの初期化
  collider_ = std::make_unique<Engine::SphereCollider>(this);
  collider_->SetRadius(
      kDefaultColliderRadius); // 敵の当たり判定の大きさをモデルより少し小さめに設定
  collider_->SetAttribute(Engine::kCollisionAttributeEnemy); // 自機から見て「敵」
  collider_->SetMask(Engine::kCollisionAttributePlayer |
                     Engine::kCollisionAttributePlayerBullet); // 自機や自機の弾と当たる
  Engine::CollisionManager::GetInstance()->Register(collider_.get());
}

void Enemy::Update() {
  // 死んでいる場合は当たり判定を消して何もさせない
  if (isDead_) {
    if (collider_) {
      collider_->SetEnable(false); // コライダーを無効化（メモリは破棄しない）
    }
    return;
  }

  // --- カメラ基準値の毎フレーム更新 ---
  if (camera_) {
    basePos_ = camera_->GetRailPosition();
    baseForward_ = camera_->GetRailForward();
    baseRight_ = camera_->GetRailRight();
    baseUp_ = camera_->GetRailUp();
  }

  // 完全に画面外に出て、かつカメラ後方に取り残された場合のみ自動消滅（ボスは除く）
  if (CanDespawnBehindCamera() && camera_) {
    // 画面内に映っている間は絶対に消さない（視界内での急な消滅を防止）
    if (!IsInScreen(kDespawnScreenMargin)) {
      Engine::Vector3 diff = {transform_.translate.x - basePos_.x,
                      transform_.translate.y - basePos_.y,
                      transform_.translate.z - basePos_.z};
      float forwardDist = diff.x * baseForward_.x + diff.y * baseForward_.y +
                          diff.z * baseForward_.z;
      // 画面外かつカメラの後方（-10m以上後ろ）で、出現から2秒以上経過していれば安全にデスポーン
      if (aliveTime_ > kDespawnMinAliveTime && forwardDist < kDespawnBehindDistance) {
        if (collider_) {
          collider_->SetEnable(false);
        }
        Destroy();
        return;
      }
    }
  }

  AdvanceAliveTime();

  // 画面の外に続けている時間を数える（画面に戻ったら 0 に戻す）
  if (camera_ && !IsInScreen(kLeaveScreenMargin_)) {
    offScreenTime_ += Engine::kFixedDeltaTime;
  } else {
    offScreenTime_ = 0.0f;
  }

  if (behavior_) {
    behavior_->Update(this);
  }
  if (facePlayer_) {
    FacePlayer();
  }

  // 被弾中は被弾の色（hitFlashColor_）で塗り、終わったら基本色に戻す
  if (TickHitFlash()) {
    if (model_) {
      model_->SetColor(hitFlashColor_);
    }
  } else {
    if (model_) {
      model_->SetColor(baseColor_); // 元の色
    }
  }
  // モデルの更新
  UpdateTransform();

  // 直前の1フレームで動いた量を求める
  // コライダーと、撃破時に破片へ勢いを引き継ぐのに使う
  frameMovement_ = CalculateVelocityForCollision();
  if (collider_) {
    collider_->SetVelocity(frameMovement_);
  }
}

void Enemy::FacePlayer() {
  if (!player_) {
    return;
  }
  // 自機への向き
  const Engine::Vector3 &playerPos = player_->GetTransform().translate;
  Engine::Vector3 toPlayer = {playerPos.x - transform_.translate.x,
                      playerPos.y - transform_.translate.y,
                      playerPos.z - transform_.translate.z};
  float distance = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y +
                             toPlayer.z * toPlayer.z);
  if (distance < kMinFaceDistance) {
    return;
  }
  // 左右は Y 軸の回転、上下は X 軸の回転（X 軸の回転は正で前が下を向くので、上へ向けるときは負）
  transform_.rotate.y = std::atan2(toPlayer.x, toPlayer.z);
  transform_.rotate.x = -std::asin(std::clamp(toPlayer.y / distance, -1.0f, 1.0f));
}

void Enemy::UpdateTransform() {
  // モデルが存在していれば、敵の座標をモデルに反映して更新
  if (model_) {
    model_->SetTranslation(transform_.translate);
    model_->SetRotation(transform_.rotate);

    // 出現時ポップイン演出（スポーン直後の0.25秒間で 0.0 -> 1.0 へ拡大実体化）
    Engine::Vector3 finalScale = transform_.scale;
    if (aliveTime_ < kPopInSeconds) {
      float t = aliveTime_ / kPopInSeconds;
      float scaleFactor = std::sin(t * Engine::kHalfPi);
      finalScale = {transform_.scale.x * scaleFactor,
                    transform_.scale.y * scaleFactor,
                    transform_.scale.z * scaleFactor};
    }

    model_->SetScale(finalScale);
    model_->Update();
  }

  // 光る部品は体の行列を使うので、体の後に更新する
  if (lights_) {
    lights_->Update();
  }
}

void Enemy::Draw3D() {
  // 3Dモデルの描画
  if (model_) {
    model_->Draw();
  }
  if (lights_) {
    lights_->Draw();
  }
}

void Enemy::SetRimLight(const Engine::Vector3 &color, float intensity, float power) {
  rimColor_ = color;
  rimIntensity_ = intensity;
  rimPower_ = power;
  if (model_) {
    model_->SetRimLight(color, intensity, power);
  }
}

void Enemy::SetSpecularScale(float scale) {
  specularScale_ = scale;
  if (model_) {
    model_->SetSpecularScale(scale);
  }
}

void Enemy::SetLights(std::unique_ptr<EnemyLights> lights) {
  lights_ = std::move(lights);
}

void Enemy::OnHitPlayer() {
  Engine::Logger::Log("Enemy Self-Destruct into Player!\n");
  TakeDamage(kSelfDestructDamage, true); // true を渡して自爆であることを知らせる
}

void Enemy::TakeDamage(int damage, bool isSelfDestruct) {
  if (isDead_) {
    return;
  }

  ApplyDamage(damage);

  if (hp_ <= 0) {
    Engine::Logger::Log("Enemy Destroyed!\n");

    // 自爆でない場合、自律的に爆発する
    if (!isSelfDestruct) {
      Engine::SoundManager::GetInstance()->PlaySE("enemy_destroy");
      // 死亡時エフェクト
      // 光る部品があれば、部品の場所から光の色ではじけさせる（部品は敵と一緒に消える）
      // 場所の指定がない部品なら、敵の中心から光の色ではじけさせる
      if (lights_) {
        const Engine::Vector4 burstColor = lights_->GetBurstColor();
        std::vector<Engine::Vector3> positions = lights_->GetBurstPositions();
        if (positions.empty()) {
          positions.push_back(transform_.translate);
        }
        for (const Engine::Vector3 &position : positions) {
          EffectManager::GetInstance()->PlayEnemyDeathSimpleEffect(position,
                                                                   burstColor);
        }
      } else {
        EffectManager::GetInstance()->PlayEnemyDeathSimpleEffect(
            transform_.translate, baseColor_);
      }

      // 敵のカラーとサイズを引き継いだ破片（デブリ）を発生させて四方に弾け飛ばす
      auto renderer = PrefabManager::GetInstance()->GetObject3dRenderer();
      if (renderer) {
        // 自分のモデルの形セットを探す
        const FracturePieceSet *pieceSet =
            FractureCache::GetInstance()->Find(GetModel()->GetModel());

        if (pieceSet) {
          // 割った形セットがあれば、ボロノイの破片を飛ばす
          // 破片は敵と同じ色・ふちの光・向きで置く
          FractureDebris::Look look;
          look.color = baseColor_;
          look.rimColor = rimColor_;
          look.rimIntensity = rimIntensity_;
          look.rimPower = rimPower_;
          look.specularScale = specularScale_;
          auto debris = std::make_unique<FractureDebris>(
              renderer, *pieceSet, transform_.translate, transform_.rotate,
              transform_.scale, look,
              frameMovement_ * (1.0f / Engine::kFixedDeltaTime),
              FractureCache::GetInstance()->GetDebrisParams());
          Engine::ActorManager::GetInstance()->AddActor(std::move(debris));
        } else {
          // なければ旧演出の箱破片にフォールバック
          auto debris = std::make_unique<EnemyDebris>(
              renderer, transform_.translate, transform_.scale, baseColor_);
          Engine::ActorManager::GetInstance()->AddActor(std::move(debris));
        }
      }
    }

    NotifyDestroyed(isSelfDestruct);
    Destroy();
  } else {
    Engine::SoundManager::GetInstance()->PlaySE_Once("enemy_hit");
  }
}

void Enemy::ApplyDamage(int damage) {
  hp_ -= damage;
  StartHitFlash(kHitFlashFrames_);
}

bool Enemy::TickHitFlash() {
  if (hitFlashTimer_ <= 0) {
    return false;
  }
  hitFlashTimer_--;
  return true;
}

void Enemy::AdvanceAliveTime() { aliveTime_ += Engine::kFixedDeltaTime; }

void Enemy::SetColliderRadius(float radius) {
  if (collider_) {
    collider_->SetRadius(radius);
  }
}

void Enemy::SetColliderEnabled(bool isEnabled) {
  if (collider_) {
    collider_->SetEnable(isEnabled);
  }
}

void Enemy::NotifyDestroyed(bool isSelfDestruct) {
  if (onDestroyedCallback_) {
    onDestroyedCallback_(isSelfDestruct);
  }
}

bool Enemy::IsInScreen(float margin) const {
  if (!camera_) {
    return false;
  }
  Engine::Vector2 screenPos =
      Engine::WorldToScreen(transform_.translate, camera_->GetViewProjectionMatrix(),
                    Engine::WindowSystem::kClientWidthF, Engine::WindowSystem::kClientHeightF);
  // カメラの後方にいる場合（透視投影除算のw <= 0）は画面外
  if (screenPos.x < kBehindCameraScreenPos || screenPos.y < kBehindCameraScreenPos) {
    return false;
  }
  // 画面枠（マージン付き）に入っているか判定
  if (screenPos.x >= -margin && screenPos.x <= Engine::WindowSystem::kClientWidthF + margin &&
      screenPos.y >= -margin && screenPos.y <= Engine::WindowSystem::kClientHeightF + margin) {
    return true;
  }
  return false;
}
