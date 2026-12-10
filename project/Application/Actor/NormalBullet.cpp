#include "NormalBullet.h"
#include "Render/Object3d/Object3d.h"
#include "Model/Model.h"
#include "Model/ModelManager.h"
#include "Renderer/Object3dRenderer.h"
#include "Renderer/ModelRenderer.h"
#include "Math/MathUtil.h"
#include "Debug/Logger.h"
#include <Windows.h>
#include "Actor/IPlayerBulletHittable.h"
#include "Score/VolleyId.h"
#include "Render/Renderer/LineRenderer.h"
#include <cmath>
#include "Collision/SphereCollider.h"

#include "Collision/CollisionManager.h"
#include "Effect/EffectManager.h"

namespace {
constexpr float kMinDirectionLengthSq = 0.0001f; // 向きを決められる速さの長さの 2 乗の下限
} // namespace

NormalBullet::NormalBullet() {}
NormalBullet::~NormalBullet() {
  if (collider_) {
    Engine::CollisionManager::GetInstance()->Remove(collider_.get());
  }
}

void NormalBullet::Initialize(Engine::Object3dRenderer* renderer, const Engine::Vector3& startPos, const Engine::Vector3& velocity,
                              const NormalShotConfig& config) {
  config_ = config;

  // 見た目は最初の 1 回だけ作り、入れ物から取り出して使い回すときは作り直さない
  if (!object3d_) {
    object3d_ = std::make_unique<Engine::Object3d>();
    object3d_->Initialize(renderer);
  }
  object3d_->SetRotation({0.0f, 0.0f, 0.0f});
  
  // エンジンのビルトインカプセルモデルを使用
  object3d_->SetModel("__builtin_capsule");
  object3d_->SetScale(config_.scale);
  object3d_->SetEnableLighting(false);           // ライティングOFF（自己発光モード）
  object3d_->SetColor(config_.color);
  object3d_->SetTranslation(startPos);

  velocity_ = velocity; // 目標へのベクトル
  lifeTimer_ = config_.lifeFrames;

  // 進行方向（初速）へ弾頭を向ける（縦向きY軸モデルを倒してベクトルへ向ける）
  float lenSq = velocity_.x * velocity_.x + velocity_.y * velocity_.y + velocity_.z * velocity_.z;
  if (lenSq > kMinDirectionLengthSq) {
    Engine::Vector3 rot = DirectionToRotation(velocity_);
    // 初期状態が上向き(+Y)のカプセルの頭を進行方向(+Z方向基準)へ90度倒す
    rot.x += Engine::kHalfPi;
    object3d_->SetRotation(rot);
    transform_.rotate = rot;
  }

  // コライダーの設定（作るのは最初の 1 回だけ）
  if (!collider_) {
    collider_ = std::make_unique<Engine::SphereCollider>(this);
  }
  collider_->SetRadius(config_.colliderRadius);
  collider_->SetAttribute(Engine::kCollisionAttributePlayerBullet);
  collider_->SetMask(Engine::kCollisionAttributeEnemy | Engine::kCollisionAttributeEnemyBullet);
  collider_->SetVelocity(velocity_);
  Engine::CollisionManager::GetInstance()->Register(collider_.get());
}

void NormalBullet::OnReturnToPool() {
  Engine::CollisionManager::GetInstance()->Remove(collider_.get());
}

void NormalBullet::Update() {
  if (isDead_) return;

  lifeTimer_--;
  if (lifeTimer_ <= 0) {
    isDead_ = true;
  }

  // 座標を更新（ホーミングせず直進のみ）
  Engine::Vector3 pos = object3d_->GetTranslation();
  pos.x += velocity_.x;
  pos.y += velocity_.y;
  pos.z += velocity_.z;
  object3d_->SetTranslation(pos);
  // コライダーの中心座標を同期させる
  transform_.translate = pos;

  // コライダーへの速度反映
  if (collider_) {
    collider_->SetVelocity(velocity_);
  }

  object3d_->Update();
}

void NormalBullet::OnCollision(Engine::Collider* other) {
  if (isDead_) return;

  if (other->GetAttribute() & Engine::kCollisionAttributeEnemy) {
    Engine::BaseActor* owner = other->GetOwner();
    auto* hittable = dynamic_cast<IPlayerBulletHittable*>(owner);
    if (hittable && !owner->IsDead()) {
      hittable->OnPlayerBulletHit(config_.damage, kNoVolleyId);
      isDead_ = true;

      // 着弾ヒットスパーク（通常弾：ゴールド/オレンジ系の火花）
      EffectManager::GetInstance()->PlayEffect(
          EffectType::HitSpark,
          object3d_->GetTranslation(),
          config_.hitSparkColor
      );

      Engine::Logger::Log("Normal Bullet Hit Enemy!\n");
    }
  }
  else if (other->GetAttribute() & Engine::kCollisionAttributeEnemyBullet) {
    if (auto* hittable = dynamic_cast<IPlayerBulletHittable*>(other->GetOwner())) {
      hittable->OnPlayerBulletHit(config_.enemyBulletDamage, kNoVolleyId);
    }
    isDead_ = true;

    // 着弾ヒットスパーク（通常弾：ゴールド/オレンジ系の火花）
    EffectManager::GetInstance()->PlayEffect(
        EffectType::HitSpark,
        object3d_->GetTranslation(),
        config_.hitSparkColor
    );

    Engine::Logger::Log("Normal Bullet Intercepted EnemyBullet!\n");
  }
}

void NormalBullet::Draw3D() {
  if (!isDead_ && object3d_) {
    object3d_->Draw();

#ifdef USE_IMGUI
    // ==== デバッグ描画 ====
    if (Engine::CollisionManager::GetInstance()->IsDebugDrawEnabled()) {
      constexpr int kDebugCircleSegments = 16;                 // デバッグの円の分割数
      constexpr float kDebugCircleRadius = 0.5f;               // デバッグの円の半径（m）
      const Engine::Vector4 kDebugCircleColor = {0.0f, 0.0f, 1.0f, 1.0f}; // デバッグの円の色（青）
      Engine::LineRenderer* lineRenderer = Engine::LineRenderer::GetInstance();
      int segments = kDebugCircleSegments;
      float angleStep = Engine::kTwoPi / segments;
      Engine::Vector4 color = kDebugCircleColor; 
      float radius = kDebugCircleRadius;
      Engine::Vector3 pos = object3d_->GetTranslation();

      for (int i = 0; i < segments; ++i) {
        float angle1 = i * angleStep;
        float angle2 = (i + 1) * angleStep;

        // XY plane
        Engine::Vector3 p1_xy = {pos.x + std::cos(angle1) * radius, pos.y + std::sin(angle1) * radius, pos.z};
        Engine::Vector3 p2_xy = {pos.x + std::cos(angle2) * radius, pos.y + std::sin(angle2) * radius, pos.z};
        lineRenderer->DrawLine(p1_xy, p2_xy, color);

        // XZ plane
        Engine::Vector3 p1_xz = {pos.x + std::cos(angle1) * radius, pos.y, pos.z + std::sin(angle1) * radius};
        Engine::Vector3 p2_xz = {pos.x + std::cos(angle2) * radius, pos.y, pos.z + std::sin(angle2) * radius};
        lineRenderer->DrawLine(p1_xz, p2_xz, color);

        // YZ plane
        Engine::Vector3 p1_yz = {pos.x, pos.y + std::cos(angle1) * radius, pos.z + std::sin(angle1) * radius};
        Engine::Vector3 p2_yz = {pos.x, pos.y + std::cos(angle2) * radius, pos.z + std::sin(angle2) * radius};
        lineRenderer->DrawLine(p1_yz, p2_yz, color);
      }
    }
#endif
  }
}
