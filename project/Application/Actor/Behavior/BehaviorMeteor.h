#pragma once
#include "IEnemyBehavior.h"
#include "Math/Vector3.h"

class BehaviorMeteor : public IEnemyBehavior {
public:
  /// <summary>
  /// 突撃の調整値
  /// </summary>
  struct Config {
    float waitSeconds = 1.0f;      // 出てから突撃を始めるまでの秒
    float chargeSpeedScale = 5.0f; // 突撃の速さの、プレハブの speed に掛ける倍率

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("waitSeconds", waitSeconds);
      visit("chargeSpeedScale", chargeSpeedScale);
    }
  };

  BehaviorMeteor();
  explicit BehaviorMeteor(Config config);
  ~BehaviorMeteor() override = default;

  void Update(Enemy* enemy) override;

private:
  Config config_;
  enum class State { Wait, Charge };
  State state_ = State::Wait;
  float stateTimer_ = 0.0f;
  Engine::Vector3 chargeVelocity_ = {0.0f, 0.0f, 0.0f};

  bool isFirstFrame_ = true;
  Engine::Vector3 previousCameraPos_ = {0.0f, 0.0f, 0.0f};
};
