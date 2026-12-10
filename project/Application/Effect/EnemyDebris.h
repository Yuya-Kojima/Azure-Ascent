#pragma once
#include "Framework/BaseActor.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <memory>
#include <vector>

namespace Engine { class Object3d; }
namespace Engine { class Object3dRenderer; }

/// <summary>
/// 敵撃破時に飛び散る汎用ブロック破片（デブリ）演出
/// </summary>
class EnemyDebris : public Engine::BaseActor {
public:
  EnemyDebris(Engine::Object3dRenderer *renderer, const Engine::Vector3 &centerPos,
              const Engine::Vector3 &enemyScale, const Engine::Vector4 &color);
  ~EnemyDebris() override = default;

  void Initialize() override;
  void Update() override;
  void Draw3D() override;

private:
  struct Piece {
    std::unique_ptr<Engine::Object3d> model;
    Engine::Vector3 position;
    Engine::Vector3 velocity;
    Engine::Vector3 rotation;
    Engine::Vector3 angularVelocity;
    Engine::Vector3 baseScale;
  };

  std::vector<Piece> pieces_;
  float lifeTimer_ = 0.55f; // 0.55秒で消滅
  float maxLife_ = 0.55f;
};
