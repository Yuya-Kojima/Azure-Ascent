#include "HomingBullet.h"
#include "Actor/IPlayerBulletHittable.h"
#include "Collision/CollisionConfig.h"
#include "Camera/RailCamera.h"
#include "Collision/SphereCollider.h"
#include "Debug/Logger.h"
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include "Render/Renderer/LineRenderer.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <utility>

#include "Collision/CollisionManager.h"
#include "Renderer/TrailRenderer.h"
#include "Render/Camera/ICamera.h"
#include "Render/Renderer/Object3dRenderer.h"
#include "Effect/EffectManager.h"

namespace {

// 構図から見た位置（右・上・前の m）をワールドの位置へ直す
Engine::Vector3 FramingToWorld(const RailCamera::Framing &frame, const Engine::Vector3 &local) {
  return frame.position + frame.right * local.x + frame.up * local.y +
         frame.forward * local.z;
}

constexpr float kMinDirectionLengthSq = 0.0001f; // 向きを決められる動いた量の長さの 2 乗の下限
constexpr size_t kMinTrailPointsToDraw = 2;      // トレイルを描くのに要る履歴の点の数

} // namespace

HomingBullet::HomingBullet() {}
HomingBullet::~HomingBullet() {
  if (onDestroyCallback_) {
    onDestroyCallback_(originalTarget_.Get());
  }
  if (collider_) {
    Engine::CollisionManager::GetInstance()->Remove(collider_.get());
  }
}

void HomingBullet::Initialize(Engine::Object3dRenderer *renderer,
                              const RailCamera *camera,
                              const Engine::Vector3 &localStart,
                              const Engine::Vector3 &localBulge, Engine::BaseActor *target,
                              float flightSeconds,
                              const HomingShotConfig &config) {
  config_ = config;
  renderer_ = renderer;
  camera_ = camera;
  localStart_ = localStart;
  localBulge_ = localBulge;
  target_ = target;
  originalTarget_ = target;
  // 0 秒で割らないよう、届く秒は 1 フレーム以上にする
  flightSeconds_ = (std::max)(flightSeconds, kFrameTime_);
  elapsedSeconds_ = 0.0f;

  const RailCamera::Framing &frame = camera_->GetFraming();
  const Engine::Vector3 startPos = FramingToWorld(frame, localStart_);
  const Engine::Vector3 bulgePos = FramingToWorld(frame, localBulge_);
  if (target) {
    endPoint_ = target->GetTransform().translate;
  } else {
    // 狙う敵がいなければ、P0 から P1 の向きへ同じだけ先へ進んだ所を終わりの点にする
    endPoint_ = bulgePos + (bulgePos - startPos);
  }

  // 見た目は最初の 1 回だけ作り、入れ物から取り出して使い回すときは作り直さない
  if (!object3d_) {
    object3d_ = std::make_unique<Engine::Object3d>();
    object3d_->Initialize(renderer);
  }
  trailHistory_.clear();

  object3d_->SetModel("__builtin_capsule");
  // 弾頭モデル：トレイル先端と繋げるためのコア
  object3d_->SetScale(config_.scale);
  object3d_->SetEnableLighting(false);
  object3d_->SetColor(config_.color);
  object3d_->SetTranslation(startPos);
  transform_.translate = startPos;

  // コライダーの設定（作るのは最初の 1 回だけ）
  if (!collider_) {
    collider_ = std::make_unique<Engine::SphereCollider>(this);
  }
  collider_->SetRadius(config_.colliderRadius);
  collider_->SetAttribute(Engine::kCollisionAttributePlayerBullet);
  collider_->SetMask(Engine::kCollisionAttributeEnemy | Engine::kCollisionAttributeEnemyBullet);
  Engine::CollisionManager::GetInstance()->Register(collider_.get());

  // 撃った瞬間は、ふくらみの点へ向ける（ベジェの s=0 の向き）
  FaceDirection(bulgePos - startPos);

  object3d_->Update();
}

void HomingBullet::OnReturnToPool() {
  // 破棄されるときと同じ順に、消えたことを知らせ、当たり判定を外し、射撃のチケットを返す
  if (std::function<void(Engine::BaseActor *)> onDestroy = std::exchange(onDestroyCallback_, nullptr)) {
    onDestroy(originalTarget_.Get());
  }
  Engine::CollisionManager::GetInstance()->Remove(collider_.get());
  volleyTicket_ = VolleyTicket();
  target_.Reset();
  originalTarget_.Reset();
}

void HomingBullet::Update() {
  if (isDead_)
    return;

  // 狙った敵が先に倒れた・消えたら、最後にいた所（endPoint_）をそのまま終わりの点にする
  Engine::BaseActor *target = target_.Get();
  if (target && target->IsDead()) {
    target_.Reset();
    target = nullptr;
  }
  if (target) {
    endPoint_ = target->GetTransform().translate;
  }

  // 撃ってからの秒を進め、ベジェの上の今の位置へ動かす
  // 届く秒にいちばん近いフレームで s=1 にする
  elapsedSeconds_ += kFrameTime_;
  const bool arrived = elapsedSeconds_ + kFrameTime_ * 0.5f >= flightSeconds_;
  const float s = arrived ? 1.0f : elapsedSeconds_ / flightSeconds_;

  const Engine::Vector3 prevPos = object3d_->GetTranslation();
  const Engine::Vector3 pos = CalcPosition(s);
  const Engine::Vector3 moved = pos - prevPos;
  object3d_->SetTranslation(pos);
  // コライダーの中心座標を同期させる
  transform_.translate = pos;
  if (collider_) {
    collider_->SetVelocity(moved);
  }

  // 弾の向きは、前のフレームから今のフレームへの向き
  FaceDirection(moved);
  object3d_->Update();

  // レーザートレイル履歴の記録（弾頭位置）
  trailHistory_.insert(trailHistory_.begin(), pos);
  if (trailHistory_.size() > kMaxTrailPoints) {
    trailHistory_.pop_back();
  }

  // s=1 で終わりの点に着く
  if (arrived) {
    Arrive();
  }
}

Engine::Vector3 HomingBullet::CalcPosition(float s) const {
  // P0・P1 は今の構図の上に置き直す
  const RailCamera::Framing &frame = camera_->GetFraming();
  const Engine::Vector3 p0 = FramingToWorld(frame, localStart_);
  const Engine::Vector3 p1 = FramingToWorld(frame, localBulge_);

  // 2 次ベジェ: (1-s)^2 P0 + 2(1-s)s P1 + s^2 P2
  const float u = 1.0f - s;
  return p0 * (u * u) + p1 * (2.0f * u * s) + endPoint_ * (s * s);
}

void HomingBullet::FaceDirection(const Engine::Vector3 &direction) {
  float lenSq = direction.x * direction.x + direction.y * direction.y +
                direction.z * direction.z;
  if (lenSq <= kMinDirectionLengthSq) {
    return;
  }
  Engine::Vector3 rot = Engine::DirectionToRotation(direction);
  rot.x += Engine::kHalfPi;
  object3d_->SetRotation(rot);
  transform_.rotate = rot;
}

void HomingBullet::Arrive() {
  isDead_ = true;

  Engine::BaseActor *target = target_.Get();

  // 射撃の券を返すとその射撃の点が決まるので、先にダメージを与えて倒した数を射撃に足しておく
  auto *hittable = dynamic_cast<IPlayerBulletHittable *>(target);
  if (hittable && !target->IsDead()) {
    hittable->OnPlayerBulletHit(config_.damage, volleyTicket_.GetVolleyId());
    volleyTicket_.Finish();

    // ホーミング専用着弾演出（太く鋭い十字グリント＋高速プラズマリング）
    EffectManager::GetInstance()->PlayEffect(
        EffectType::HomingHit, object3d_->GetTranslation(), config_.hitColor);

    Engine::Logger::Log("Homing Bullet Hit Target!\n");
    return;
  }

  // 狙った敵がいないときは、終わりの点で小さく散る
  volleyTicket_.Finish();
  EffectManager::GetInstance()->PlayEffect(
      EffectType::HitSpark, object3d_->GetTranslation(), config_.hitColor);
}

void HomingBullet::OnCollision(Engine::Collider *other) {
  if (isDead_)
    return;

  Engine::BaseActor *owner = other->GetOwner();
  if (!owner)
    return;

  // 狙った敵がいる間は、何にも当たらずにすり抜ける（狙った敵には s=1 で当てる）
  if (target_.Get()) {
    return;
  }

  // 狙った敵を失った弾は、途中でぶつかった敵・敵の弾に当たる
  // 当て方は狙った敵と同じ（射撃番号を覚えさせてからダメージ）
  if (other->GetAttribute() & Engine::kCollisionAttributeEnemy) {
    auto *hittable = dynamic_cast<IPlayerBulletHittable *>(owner);
    if (hittable && !owner->IsDead()) {
      hittable->OnPlayerBulletHit(config_.damage, volleyTicket_.GetVolleyId());
      isDead_ = true;
      volleyTicket_.Finish();

      // ホーミング専用着弾演出（太く鋭い十字グリント＋高速プラズマリング）
      EffectManager::GetInstance()->PlayEffect(
          EffectType::HomingHit, object3d_->GetTranslation(), config_.hitColor);

      Engine::Logger::Log("Homing Bullet Hit Enemy!\n");
    }
  } else if (other->GetAttribute() & Engine::kCollisionAttributeEnemyBullet) {
    if (auto *hittable = dynamic_cast<IPlayerBulletHittable *>(owner)) {
      hittable->OnPlayerBulletHit(config_.enemyBulletDamage, volleyTicket_.GetVolleyId());
    }
    isDead_ = true;
    volleyTicket_.Finish();

    // ホーミング専用着弾演出（迎撃時）
    EffectManager::GetInstance()->PlayEffect(
        EffectType::HomingHit, object3d_->GetTranslation(), config_.hitColor);

    Engine::Logger::Log("Homing Bullet Intercepted EnemyBullet!\n");
  }
}

void HomingBullet::Draw3D() {
  if (!isDead_ && object3d_) {
    object3d_->Draw();

#ifdef USE_IMGUI
    // ==== デバッグ描画 ====
    if (Engine::CollisionManager::GetInstance()->IsDebugDrawEnabled()) {
      constexpr int kDebugCircleSegments = 16;                 // デバッグの円の分割数
      constexpr float kDebugCircleRadius = 0.5f;               // デバッグの円の半径（m）
      const Engine::Vector4 kDebugCircleColor = {0.0f, 1.0f, 1.0f, 1.0f}; // デバッグの円の色（水色）
      Engine::LineRenderer *lineRenderer = Engine::LineRenderer::GetInstance();
      int segments = kDebugCircleSegments;
      float angleStep = Engine::kTwoPi / segments;
      Engine::Vector4 color = kDebugCircleColor;
      float radius = kDebugCircleRadius;
      Engine::Vector3 pos = object3d_->GetTranslation();

      for (int i = 0; i < segments; ++i) {
        float angle1 = i * angleStep;
        float angle2 = (i + 1) * angleStep;

        // XY plane
        Engine::Vector3 p1_xy = {pos.x + std::cos(angle1) * radius,
                         pos.y + std::sin(angle1) * radius, pos.z};
        Engine::Vector3 p2_xy = {pos.x + std::cos(angle2) * radius,
                         pos.y + std::sin(angle2) * radius, pos.z};
        lineRenderer->DrawLine(p1_xy, p2_xy, color);

        // XZ plane
        Engine::Vector3 p1_xz = {pos.x + std::cos(angle1) * radius, pos.y,
                         pos.z + std::sin(angle1) * radius};
        Engine::Vector3 p2_xz = {pos.x + std::cos(angle2) * radius, pos.y,
                         pos.z + std::sin(angle2) * radius};
        lineRenderer->DrawLine(p1_xz, p2_xz, color);

        // YZ plane
        Engine::Vector3 p1_yz = {pos.x, pos.y + std::cos(angle1) * radius,
                         pos.z + std::sin(angle1) * radius};
        Engine::Vector3 p2_yz = {pos.x, pos.y + std::cos(angle2) * radius,
                         pos.z + std::sin(angle2) * radius};
        lineRenderer->DrawLine(p1_yz, p2_yz, color);
      }
    }
#endif
  }

  // レーザーのリボントレイル描画登録
  if (trailHistory_.size() >= kMinTrailPointsToDraw) {
    std::vector<Engine::TrailRenderer::TrailNode> nodes;
    nodes.reserve(trailHistory_.size());

    size_t count = trailHistory_.size();
    for (size_t i = 0; i < count; ++i) {
      float t = static_cast<float>(i) / static_cast<float>(count - 1); // 0.0(弾頭) 〜 1.0(末尾)
      // 太さ：弾頭直後から末尾へ線形補間
      float width = Engine::Lerp(config_.trailHeadWidth, config_.trailTailWidth, t);
      // アルファ：末尾に向かって滑らかに減衰
      float alpha = 1.0f - t;
      // 末尾へ向かって薄くする
      const Engine::Vector3 &trailColor = config_.trailColor;
      Engine::Vector4 color = {trailColor.x * alpha, trailColor.y * alpha, trailColor.z * alpha, alpha};

      nodes.push_back({trailHistory_[i], width, color});
    }

    // カメラ座標の取得
    Engine::Vector3 cameraPos = {0.0f, 0.0f, 0.0f};
    if (renderer_ && renderer_->GetDefaultCamera()) {
      cameraPos = renderer_->GetDefaultCamera()->GetTranslate();
    }

    Engine::TrailRenderer::GetInstance()->AddTrail(nodes, cameraPos);
  }
}
