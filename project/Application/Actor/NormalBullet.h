#pragma once
#include "Framework/BaseActor.h"
#include "Actor/PlayerConfig.h"
#include "Math/Vector3.h"
#include <memory>
#include <vector>

namespace Engine { class Object3d; }
namespace Engine { class Object3dRenderer; }
namespace Engine { class SphereCollider; }
namespace Engine { class Collider; }
namespace Engine { class Model; }

class NormalBullet : public Engine::BaseActor {
public:
  NormalBullet();
  ~NormalBullet() override;

  /// <summary>
  /// 通常弾の初期化
  /// </summary>
  /// <param name="config">ダメージ・寿命・見た目（撃つ自機が持つ値）</param>
  void Initialize(Engine::Object3dRenderer* renderer, const Engine::Vector3& startPos, const Engine::Vector3& velocity,
                  const NormalShotConfig& config);
  
  void Update() override;
  void Draw3D() override;
  
  void OnCollision(Engine::Collider* other) override;

private:
  // 入れ物へしまう前に、当たり判定を外す
  void OnReturnToPool() override;

  std::unique_ptr<Engine::Object3d> object3d_;
  std::unique_ptr<Engine::SphereCollider> collider_;
  
  Engine::Vector3 velocity_;
  NormalShotConfig config_; // ダメージ・寿命・見た目
  int lifeTimer_ = 0;       // 消えるまでの残りのフレーム数
};
