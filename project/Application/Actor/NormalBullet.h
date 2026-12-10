#pragma once
#include "Framework/BaseActor.h"
#include "Actor/PlayerConfig.h"
#include "Math/Vector3.h"
#include <memory>
#include <vector>

class Object3d;
class Object3dRenderer;
class SphereCollider;
class Collider;
class Model;

class NormalBullet : public BaseActor {
public:
  NormalBullet();
  ~NormalBullet() override;

  /// <summary>
  /// 通常弾の初期化
  /// </summary>
  /// <param name="config">ダメージ・寿命・見た目（撃つ自機が持つ値）</param>
  void Initialize(Object3dRenderer* renderer, const Vector3& startPos, const Vector3& velocity,
                  const NormalShotConfig& config);
  
  void Update() override;
  void Draw3D() override;
  
  void OnCollision(Collider* other) override;

private:
  // 入れ物へしまう前に、当たり判定を外す
  void OnReturnToPool() override;

  std::unique_ptr<Object3d> object3d_;
  std::unique_ptr<SphereCollider> collider_;
  
  Vector3 velocity_;
  NormalShotConfig config_; // ダメージ・寿命・見た目
  int lifeTimer_ = 0;       // 消えるまでの残りのフレーム数
};
