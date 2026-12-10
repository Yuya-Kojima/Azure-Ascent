#pragma once
#include "IEnemyBehavior.h"
#include "Math/Vector3.h"

// 波打ちながら進むAI
class BehaviorSineWave : public IEnemyBehavior {
public:
    /// <summary>
    /// 波打ちの調整値
    /// </summary>
    struct Config {
        float flySpeedScale = 1.15f;     // カメラがないときに進む速さの、プレハブの speed に掛ける倍率
        float lateralSpeed = 0.85f;      // 画面を横切る速さ（m/フレーム）
        float waveFrequency = 1.4f;      // 上下にうねる速さ（rad/秒）
        float waveSpeed = 0.18f;         // 上下にうねる速さのいちばん大きな値（m/フレーム）
        float formationStartX = 130.0f;  // 群れの先頭機の、配置の横のずれ（m）
        float formationSpacingX = 10.0f; // 群れの隣どうしの、配置の横の間隔（m）
        float phaseDelayPerRank = 0.36f; // 群れの 1 機ごとに動き始めを遅らせる秒
        float crossRoll = 0.35f;         // 横切る向きへ傾く角度（rad）
        float waveRoll = 0.15f;          // うねりに合わせて傾く角度（rad）
        float pitchPerWave = 0.5f;       // 上下の速さに掛けて機首を上下させる割合
        float lifeSeconds = 12.0f;       // 出てから消えるまでの秒

        template <class Visitor> void Visit(Visitor&& visit) {
            visit("flySpeedScale", flySpeedScale);
            visit("lateralSpeed", lateralSpeed);
            visit("waveFrequency", waveFrequency);
            visit("waveSpeed", waveSpeed);
            visit("formationStartX", formationStartX);
            visit("formationSpacingX", formationSpacingX);
            visit("phaseDelayPerRank", phaseDelayPerRank);
            visit("crossRoll", crossRoll);
            visit("waveRoll", waveRoll);
            visit("pitchPerWave", pitchPerWave);
            visit("lifeSeconds", lifeSeconds);
        }
    };

    BehaviorSineWave() = default;
    explicit BehaviorSineWave(const Config& config) : config_(config) {}
    void Update(Enemy* enemy) override;

private:
    Config config_;
    bool isInitialized_ = false;
    Engine::Vector3 moveDirection_ = {0.0f, 0.0f, 0.0f};
    Engine::Vector3 rightDirection_ = {0.0f, 0.0f, 0.0f};
    Engine::Vector3 initialPos_ = {0.0f, 0.0f, 0.0f};
    Engine::Vector3 prevBasePos_ = {0.0f, 0.0f, 0.0f}; // 前のフレームのレールの基準位置
};
