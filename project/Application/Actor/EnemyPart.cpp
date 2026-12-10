#include "Actor/EnemyPart.h"
#include "Actor/Behavior/BehaviorTurret.h"
#include "Actor/EnemyBullet.h"
#include "Actor/Player.h"
#include "Camera/RailCamera.h"
#include "Collision/SphereCollider.h"
#include "Framework/ActorManager.h"
#include "Framework/ConfigValue.h"
#include "Framework/PrefabManager.h"
#include "Math/MathUtil.h"
#include <algorithm>

namespace {
// 部品の調整値のファイル
const char *const kEnemyPartConfigPath = "resources/config/EnemyPartConfig.json";
constexpr float kMinAimLength = 0.001f; // 狙う向きとして扱える最小の長さ
} // namespace

EnemyPart::Config EnemyPart::config_;

void EnemyPart::LoadConfig() { LoadConfigFile(kEnemyPartConfigPath, config_); }

void EnemyPart::DrawConfigImGui() { ::DrawConfigImGui(kEnemyPartConfigPath, config_); }

EnemyPart::EnemyPart() = default;
EnemyPart::~EnemyPart() = default;

void EnemyPart::Setup(IEnemyPartOwner *owner, int index, Role role,
                      const Engine::Vector3 &localPosition, const Engine::Vector3 &halfSize) {
  owner_ = owner;
  index_ = index;
  role_ = role;
  localPosition_ = localPosition;
  SetHP(config_.hp);
  transform_.scale = halfSize * 2.0f;
  baseScale_ = transform_.scale;
  fireTimer_ = config_.fireInterval - config_.firstShotDelay;
  {
    // 当たりの半径は自分の大きさ（transform_.scale）の最大の辺で掛けられるので、割っておいて一番短い半分の長さにする
    const float maxScale = (std::max)({transform_.scale.x, transform_.scale.y, transform_.scale.z});
    const float minHalf = (std::min)({halfSize.x, halfSize.y, halfSize.z});
    SetColliderRadius(minHalf / maxScale);
  }
  if (owner_) {
    transform_.translate = TransformPoint(localPosition_, owner_->GetPartFrame(index_));
    transform_.rotate = owner_->GetPartRotation(index_);
  }
}

bool EnemyPart::IsActive() const { return !owner_ || owner_->IsPartActive(index_); }

void EnemyPart::Update() {
  if (!IsDead() && owner_) {
    transform_.translate = TransformPoint(localPosition_, owner_->GetPartFrame(index_));
    transform_.rotate = owner_->GetPartRotation(index_);
    UpdateFire();
  }
  Enemy::Update();
  // 撃てない間は、自機の弾が当たらない
  if (!IsDead()) {
    SetColliderEnabled(IsActive());
  }
}

void EnemyPart::TakeDamage(int damage, bool isSelfDestruct) {
  if (IsDead() || (!isSelfDestruct && !IsActive())) {
    return;
  }
  Enemy::TakeDamage(damage, isSelfDestruct);
  if (IsDead() && owner_) {
    IEnemyPartOwner *owner = owner_;
    owner_ = nullptr;
    owner->OnPartDestroyed(index_);
  }
}

void EnemyPart::Vanish() {
  owner_ = nullptr;
  SetColliderEnabled(false);
  Destroy();
}

void EnemyPart::UpdateFire() {
  if (role_ != Role::Turret || !owner_->CanPartFire() || !GetPlayer()) {
    return;
  }
  const RailCamera *rail = GetCamera();
  const Engine::Vector3 myPos = transform_.translate;
  const Player *player = GetPlayer();
  const Engine::Vector3 playerPos = player->GetTransform().translate;

  // 自機より十分前にいて、弾が消えない距離にいて、画面に映り、カメラから見て陰にいないときだけ撃つ
  const Engine::Vector3 toPlayer = playerPos - myPos;
  const float forwardFromPlayer = -Dot(toPlayer, GetBaseForward());
  const bool canShoot = forwardFromPlayer >= config_.minFairDistance &&
                        Length(toPlayer) <= config_.maxShotDistance &&
                        IsInScreen() && !player->IsHiddenFromCamera(myPos);
  if (!canShoot) {
    return;
  }

  fireTimer_ += kFrameTime_;
  if (fireTimer_ < config_.fireInterval) {
    return;
  }
  fireTimer_ = 0.0f;

  // 弾が届くころの自機の位置へ撃つ（BehaviorTurret と同じ先読み）
  const Engine::Vector3 aim =
      BehaviorTurret::PredictPlayerPos(rail, myPos, playerPos, config_.bulletSpeed) - myPos;
  const float aimLength = Length(aim);
  if (aimLength <= kMinAimLength) {
    return;
  }
  EnemyBullet::Spawn(myPos, aim * (config_.bulletSpeed / aimLength), player, EnemyBulletType::NormalDestructible);
}
