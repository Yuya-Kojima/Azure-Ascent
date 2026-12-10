#pragma once
#include "IEnemyBehavior.h"

class BehaviorStrafe : public IEnemyBehavior {
public:
  /// <summary>
  /// 横切りながら撃つ動きの調整値
  /// </summary>
  struct Config {
    int fireIntervalFrames = 45; // 弾を撃つ間隔（フレーム）
    float bulletSpeed = 1.5f;    // 弾の速さ（m/フレーム）

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("fireIntervalFrames", fireIntervalFrames);
      visit("bulletSpeed", bulletSpeed);
    }
  };

  BehaviorStrafe();
  explicit BehaviorStrafe(const Config &config);
  ~BehaviorStrafe() override = default;

  void Update(Enemy* enemy) override;

private:
  Config config_;
  float stateTimer_ = 0.0f;
  int shotTimer_ = 0;
};
