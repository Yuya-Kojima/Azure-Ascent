#include "EnemyBullet.h"
#include "Actor/Player.h"
#include "Collision/CollisionConfig.h"
#include "Collision/CollisionManager.h"
#include "Collision/SphereCollider.h"
#include "Debug/Logger.h"
#include "Effect/EffectManager.h"
#include "Framework/ConfigValue.h"
#include "Framework/ActorManager.h"
#include "Framework/PrefabManager.h"
#include "Math/MathUtil.h"
#include "Render/Camera/ICamera.h"
#include "Render/Object3d/Object3d.h"
#include "Render/Renderer/Object3dRenderer.h"
#include "Renderer/TrailRenderer.h"
#include <array>
#include <cmath>
#include <numbers>

namespace {
// 敵の弾の調整値のファイル
const char *const kEnemyBulletConfigPath = "resources/config/EnemyBulletConfig.json";
constexpr float kMinDirectionLengthSq = 0.0001f; // 向きを変えるのに必要な向きの長さの 2 乗の最小値
constexpr size_t kMinTrailPointsToDraw = 2;      // 軌跡を描くのに必要な点の数
} // namespace

EnemyBullet::Config EnemyBullet::config_;

void EnemyBullet::LoadConfig() { LoadConfigFile(kEnemyBulletConfigPath, config_); }

void EnemyBullet::DrawConfigImGui() { ::DrawConfigImGui(kEnemyBulletConfigPath, config_); }

const EnemyBullet::Look &EnemyBullet::GetLook(EnemyBulletType type) {
  switch (type) {
  case EnemyBulletType::LockOnDestructible:
    return config_.lockOn;
  case EnemyBulletType::Indestructible:
    return config_.indestructible;
  default:
    return config_.normal;
  }
}

EnemyBullet::EnemyBullet() {}
EnemyBullet::~EnemyBullet() {
  if (collider_) {
    Engine::CollisionManager::GetInstance()->Remove(collider_.get());
  }
}

void EnemyBullet::Initialize(Engine::Object3dRenderer *renderer,
                             const Engine::Vector3 &startPos, const Engine::Vector3 &velocity,
                             const Player *player, EnemyBulletType type) {
  renderer_ = renderer;
  // 見た目は最初の 1 回だけ作り、入れ物から取り出して使い回すときは作り直さない
  if (!object3d_) {
    object3d_ = std::make_unique<Engine::Object3d>();
    object3d_->Initialize(renderer);
  }

  // 撃つたびに、動きの値を最初の値へ戻す
  object3d_->SetRotation({0.0f, 0.0f, 0.0f});
  rollAngle_ = 0.0f;
  homingStrength_ = 0.0f;
  aliveFrames_ = 0;
  swarmWaitFrames_ = 0;
  trailHistory_.clear();

  type_ = type;
  velocity_ = velocity;
  player_ = player;
  lifeTimer_ = config_.lifeFrames; // 安全装置としての寿命

  // 自己発光モード（周囲の光に影響されず美しく発光）
  object3d_->SetEnableLighting(false);

  // 種類ごとの見た目・当たりの半径・HP を表から引く
  const Look &look = GetLook(type_);
  if (type_ == EnemyBulletType::LockOnDestructible) {
    // 親オブジェクト（姿勢・移動）：メッシュ描画は行わない
    object3d_->SetScale({1.0f, 1.0f, 1.0f});

    // 子オブジェクト（結晶メッシュ）：進行軸周りの自転を担当
    if (!crystalObject_) {
      crystalObject_ = std::make_unique<Engine::Object3d>();
      crystalObject_->Initialize(renderer);
      crystalObject_->SetModel("__builtin_crystal");
    }
    crystalObject_->SetScale(look.scale);
    crystalObject_->SetColor(look.color);
    crystalObject_->SetParent(object3d_.get());
  } else {
    object3d_->SetModel("__builtin_sphere");
    object3d_->SetScale(look.scale);
    object3d_->SetColor(look.color);
  }
  const float colliderRadius = look.colliderRadius;
  hp_ = look.hp;
  if (type_ == EnemyBulletType::NormalDestructible) {
    SetTag(Engine::ActorTag::ShotTarget); // 通常ショットの狙いの助けの対象としてタグ付け
  }

  object3d_->SetTranslation(startPos);

  // 初速ベクトルから初期回転を計算（+Z軸が進行方向）
  FaceDirection(velocity_);

  // 初回フレームの描画前にワールド行列を即時確定させる
  object3d_->Update();
  if (type_ == EnemyBulletType::LockOnDestructible && crystalObject_) {
    crystalObject_->Update();
  }

  // コライダーの設定（作るのは最初の 1 回だけ）
  if (!collider_) {
    collider_ = std::make_unique<Engine::SphereCollider>(this);
  }
  collider_->SetRadius(colliderRadius);
  collider_->SetAttribute(Engine::kCollisionAttributeEnemyBullet);
  // プレイヤー自身と、プレイヤーの弾の両方と衝突判定を行う
  collider_->SetMask(Engine::kCollisionAttributePlayer |
                     Engine::kCollisionAttributePlayerBullet);
  collider_->SetVelocity(velocity_);
  Engine::CollisionManager::GetInstance()->Register(collider_.get());
}

void EnemyBullet::Spawn(const Engine::Vector3 &startPos, const Engine::Vector3 &velocity,
                        const Player *player, EnemyBulletType type,
                        int swarmWaitFrames) {
  std::unique_ptr<EnemyBullet> bullet = Engine::ActorManager::GetInstance()->Acquire<EnemyBullet>();
  bullet->Initialize(PrefabManager::GetInstance()->GetObject3dRenderer(),
                     startPos, velocity, player, type);
  bullet->SetSwarmWait(swarmWaitFrames);
  Engine::ActorManager::GetInstance()->AddActor(std::move(bullet));
}

void EnemyBullet::FaceDirection(const Engine::Vector3 &direction) {
  if (Engine::Dot(direction, direction) <= kMinDirectionLengthSq) {
    return;
  }
  const Engine::Vector3 rot = Engine::DirectionToRotation(direction);
  object3d_->SetRotation(rot);
  transform_.rotate = rot;
}

void EnemyBullet::OnReturnToPool() {
  Engine::CollisionManager::GetInstance()->Remove(collider_.get());
}

void EnemyBullet::Update() {
  if (isDead_)
    return;

  lifeTimer_--;
  if (lifeTimer_ <= 0) {
    isDead_ = true;
  }

  // 描画限界距離（カリング距離）による消滅判定
  if (player_ && !player_->IsDead()) {
    Engine::Vector3 currentPos = object3d_->GetTranslation();
    Engine::Vector3 playerPos = player_->GetTransform().translate;
    Engine::Vector3 toPlayer = {playerPos.x - currentPos.x, playerPos.y - currentPos.y,
                        playerPos.z - currentPos.z};
    float distSq = toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y +
                   toPlayer.z * toPlayer.z;
    if (distSq > config_.despawnDistance * config_.despawnDistance) { // プレイヤーから離れすぎたら消滅
      isDead_ = true;
      return;
    }
  }

  // 位置の更新の前に、ミサイル特有の誘導処理を入れる
  aliveFrames_++;
  if (type_ == EnemyBulletType::LockOnDestructible) {
    if (player_ && !player_->IsDead()) {
      Engine::Vector3 currentPos = object3d_->GetTranslation();
      Engine::Vector3 playerPos = player_->GetTransform().translate;

      Engine::Vector3 toPlayer = {playerPos.x - currentPos.x,
                          playerPos.y - currentPos.y,
                          playerPos.z - currentPos.z};
      const float dist = Engine::Length(toPlayer);
      toPlayer = Engine::Normalize(toPlayer);

      if (aliveFrames_ < swarmWaitFrames_) {
        int framesLeft = swarmWaitFrames_ - aliveFrames_;
        if (framesLeft == 1) {
          // タメから解放され、発射されるまさにその瞬間
          // カメラ空間のRightとUpを取得して、画面の視野枠（端）に向けて散開させる
          Engine::Vector3 camRight = {1.0f, 0.0f, 0.0f};
          Engine::Vector3 camUp = {0.0f, 1.0f, 0.0f};
          if (renderer_ && renderer_->GetDefaultCamera()) {
            Engine::Matrix4x4 viewMat = renderer_->GetDefaultCamera()->GetViewMatrix();
            Engine::Matrix4x4 camWorld = Engine::Inverse(viewMat);
            camRight = {camWorld.m[0][0], camWorld.m[0][1], camWorld.m[0][2]};
            camUp = {camWorld.m[1][0], camWorld.m[1][1], camWorld.m[1][2]};
          }

          // 自機から見てミサイルが左右どちら側にいるかを判定
          Engine::Vector3 diff = {currentPos.x - playerPos.x, currentPos.y - playerPos.y, currentPos.z - playerPos.z};
          float sideSign = (Engine::Dot(diff, camRight) >= 0.0f) ? 1.0f : -1.0f;

          // プレイヤー方向へまっすぐ発射し、画面外への飛び出しを完全に防止
          Engine::Vector3 spreadDir = toPlayer;

          float burstSpeed = config_.missileBurstSpeed;
          velocity_ = {spreadDir.x * burstSpeed, spreadDir.y * burstSpeed,
                       spreadDir.z * burstSpeed};

          // 旋回開始の初期値を設定
          homingStrength_ = config_.missileStartHoming;

          // 発射時の衝撃波リングエフェクト（真っ白）を発生
          EffectManager::GetInstance()->PlayEffect(
              EffectType::MuzzleRing, object3d_->GetTranslation(),
              config_.missileMuzzleColor);
        } else if (framesLeft < config_.missileHoldFrames) {
          // 発射直前は完全に静止してタメを作る
          velocity_ = {0.0f, 0.0f, 0.0f};
        } else {
          // 展開中は急ブレーキをかける
          velocity_.x *= config_.missileBrake;
          velocity_.y *= config_.missileBrake;
          velocity_.z *= config_.missileBrake;
          // ほんの少しだけ重力で落とす
          velocity_.y -= config_.missileFall;
        }
      } else {
        // 現在の進行方向と、プレイヤーへの方向の内積を計算
        Engine::Vector3 vNorm = Engine::Normalize(velocity_);
        float dot =
            vNorm.x * toPlayer.x + vNorm.y * toPlayer.y + vNorm.z * toPlayer.z;

        // プレイヤーに十分近づき、すれ違ったなら誘導終了
        if (dist < config_.missileGiveUpDistance && dot < 0.0f) {
          homingStrength_ = -1.0f; // 負の数を入れて誘導終了フラグとする
        }

        // homingStrength_ が 0 以上なら誘導を続ける（-1ならそのまま直進）
        if (homingStrength_ >= 0.0f) {
          homingStrength_ += config_.missileHomingGain; // 画面外に逃げずしっかり自機へ向く
          if (homingStrength_ > config_.missileMaxHoming)
            homingStrength_ = config_.missileMaxHoming;

          float missileSpeed = config_.missileSpeed;
          Engine::Vector3 desiredVelocity = {toPlayer.x * missileSpeed,
                                     toPlayer.y * missileSpeed,
                                     toPlayer.z * missileSpeed};

          velocity_.x = Engine::Lerp(velocity_.x, desiredVelocity.x, homingStrength_);
          velocity_.y = Engine::Lerp(velocity_.y, desiredVelocity.y, homingStrength_);
          velocity_.z = Engine::Lerp(velocity_.z, desiredVelocity.z, homingStrength_);
        }
      }
    }
  }

  // 位置の更新
  Engine::Vector3 pos = object3d_->GetTranslation();
  pos.x += velocity_.x;
  pos.y += velocity_.y;
  pos.z += velocity_.z;
  object3d_->SetTranslation(pos);
  transform_.translate = pos;

  // コライダーの更新
  if (collider_) {
    collider_->SetVelocity(velocity_);
  }

  // 弾の向き（回転）の計算
  Engine::Vector3 forwardDir = velocity_;

  // ミサイルのタメ・展開ホバリング中は、速度ではなくプレイヤーの方向を向いて狙いを定める
  if (type_ == EnemyBulletType::LockOnDestructible && aliveFrames_ < swarmWaitFrames_) {
    if (player_ && !player_->IsDead()) {
      Engine::Vector3 playerPos = player_->GetTransform().translate;
      forwardDir = {playerPos.x - pos.x, playerPos.y - pos.y, playerPos.z - pos.z};
    }
  }

  // 弾の向き（forwardDir）へ親オブジェクトを向ける（Pitch, Yawのみ）
  FaceDirection(forwardDir);

  // 親（姿勢・位置）のワールド行列を確定
  object3d_->Update();

  // 誘導弾の場合、子オブジェクトを親の進行軸（ローカルZ軸）周りに自転（Roll）させる
  if (type_ == EnemyBulletType::LockOnDestructible && crystalObject_) {
    rollAngle_ += config_.missileSpinSpeed;
    if (rollAngle_ > Engine::kTwoPi) {
      rollAngle_ -= Engine::kTwoPi;
    }
    crystalObject_->SetRotation({0.0f, 0.0f, rollAngle_});
    crystalObject_->Update();
  }

  // 誘導弾の発射後（待機終了後）、後端からトレイル履歴を追加
  if (type_ == EnemyBulletType::LockOnDestructible && aliveFrames_ >= swarmWaitFrames_ && crystalObject_) {
    // 結晶の後端（ローカル Z = -1.0）のワールド座標を取得
    const Engine::Matrix4x4& world = crystalObject_->GetWorldMatrix();
    Engine::Vector3 crystalTailPos = {
        world.m[3][0] - world.m[2][0] * 1.0f,
        world.m[3][1] - world.m[2][1] * 1.0f,
        world.m[3][2] - world.m[2][2] * 1.0f
    };

    trailHistory_.insert(trailHistory_.begin(), crystalTailPos);
    if (trailHistory_.size() > kMaxTrailPoints) {
      trailHistory_.pop_back();
    }
  }
}

void EnemyBullet::OnPlayerBulletHit(int damage, int /*volleyId*/) {
  if (isDead_ || type_ == EnemyBulletType::Indestructible)
    return;

  hp_ -= damage;
  Engine::Logger::Log("EnemyBullet: Hit by player bullet!\n");

  if (hp_ <= 0) {
    Engine::Logger::Log("EnemyBullet: Intercepted!\n");
    Explode(); // エフェクトを発生させて自身を破棄
  }
}

void EnemyBullet::Explode() {
    if (isDead_) return;
    isDead_ = true;
    
    // タイプに応じた色で爆発エフェクトを発生させる
    EffectManager::GetInstance()->PlayEnemyDeathSimpleEffect(object3d_->GetTranslation(), GetLook(type_).explodeColor);
}

void EnemyBullet::Draw3D() {
  if (!isDead_) {
    if (type_ == EnemyBulletType::LockOnDestructible && crystalObject_) {
      crystalObject_->Draw();
    } else if (object3d_) {
      object3d_->Draw();
    }
  }

  // 誘導弾のリボントレイル描画登録
  if (type_ == EnemyBulletType::LockOnDestructible && trailHistory_.size() >= kMinTrailPointsToDraw) {
    std::vector<Engine::TrailRenderer::TrailNode> nodes;
    nodes.reserve(trailHistory_.size());

    size_t count = trailHistory_.size();
    for (size_t i = 0; i < count; ++i) {
      float t = static_cast<float>(i) / static_cast<float>(count - 1); // 0.0(弾頭直後) 〜 1.0(末尾)
      // 太さ：弾頭のすぐ後ろから末尾へ補間
      float width = Engine::Lerp(config_.trailHeadWidth, config_.trailTailWidth, t);
      // アルファ：末尾に向かって線形フェードアウト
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
    } else if (player_) {
      cameraPos = player_->GetTransform().translate;
    }

    Engine::TrailRenderer::GetInstance()->AddTrail(nodes, cameraPos);
  }
}
