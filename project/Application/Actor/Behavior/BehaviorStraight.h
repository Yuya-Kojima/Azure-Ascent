#pragma once
#include "IEnemyBehavior.h"
#include "Math/Vector3.h"

// 前方へ直進するだけの基本的なAI
class BehaviorStraight : public IEnemyBehavior {
public:
    /// <summary>
    /// 直進の調整値
    /// </summary>
    struct Config {
        float flySpeedScale = 1.25f;     // 進む速さの、プレハブの speed に掛ける倍率
        float cruiseSpeed = 0.88f;       // レールと同じ向きへ進むときの速さ（m/フレーム）
        float swayRollSpeed = 3.0f;      // 飛びながら左右に傾く速さ（rad/秒）
        float swayRollAmount = 0.05f;    // 飛びながら左右に傾く角度（rad）
        float boostSeconds = 1.5f;       // 背後から出た敵が自機を追い抜くために加速する秒
        float boostSpeed = 2.25f;        // 加速の始まりに足す速さ（m/フレーム）
        float escapeStartSeconds = 4.5f; // 背後から出た敵が上へ逃げ始める秒
        float escapeRise = 0.8f;         // 逃げ始めてから 1 秒ごとに足す上向きの割合
        float escapeAccel = 0.4f;        // 逃げ始めてから 1 秒ごとに足す速さ（m/フレーム）
        float escapePitchRate = 0.4f;    // 逃げ始めてから 1 秒ごとに機首を上げる角度（rad）
        float escapeMaxPitch = 0.35f;    // 機首を上げるいちばん大きな角度（rad）
        float leaveCheckSeconds = 2.0f;  // 画面の外に出たら消える判定を始める秒
        float maxLifeSeconds = 10.0f;    // 出てから必ず消える秒

        template <class Visitor> void Visit(Visitor&& visit) {
            visit("flySpeedScale", flySpeedScale);
            visit("cruiseSpeed", cruiseSpeed);
            visit("swayRollSpeed", swayRollSpeed);
            visit("swayRollAmount", swayRollAmount);
            visit("boostSeconds", boostSeconds);
            visit("boostSpeed", boostSpeed);
            visit("escapeStartSeconds", escapeStartSeconds);
            visit("escapeRise", escapeRise);
            visit("escapeAccel", escapeAccel);
            visit("escapePitchRate", escapePitchRate);
            visit("escapeMaxPitch", escapeMaxPitch);
            visit("leaveCheckSeconds", leaveCheckSeconds);
            visit("maxLifeSeconds", maxLifeSeconds);
        }
    };

    BehaviorStraight() = default;
    explicit BehaviorStraight(const Config& config) : config_(config) {}
    void Update(Enemy* enemy) override;

private:
    Config config_;
    bool isInitialized_ = false;
    Engine::Vector3 moveDirection_ = {0.0f, 0.0f, 0.0f};
};
