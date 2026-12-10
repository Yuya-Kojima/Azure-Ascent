#pragma once
#include "IEnemyBehavior.h"
#include "Math/MathUtil.h"
#include <vector>

// Catmull-Rom曲線に沿って移動するAI
class BehaviorSpline : public IEnemyBehavior {
public:
    // duration: レールを走り切る秒数
    // isWorldSpace: true=ワールド空間として評価, false=カメラからのローカル空間として評価
    /// <summary>
    /// 道筋に沿う動きの調整値
    /// </summary>
    struct Config {
        float bulletSpeed = 2.0f; // 弾の速さ（m/フレーム）

        template <class Visitor> void Visit(Visitor&& visit) {
            visit("bulletSpeed", bulletSpeed);
        }
    };

    BehaviorSpline(const std::vector<Engine::Vector3>& waypoints, float duration, bool isWorldSpace = false, int fireInterval = -1,
                   Config config = Config{});
    void Update(Enemy* enemy) override;

private:
    Config config_;
    std::vector<Engine::Vector3> waypoints_;
    float duration_;
    bool isWorldSpace_;
    int fireInterval_ = -1;
    int fireTimer_ = 0;
};
