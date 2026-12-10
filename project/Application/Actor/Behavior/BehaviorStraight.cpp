#include "BehaviorStraight.h"
#include "Actor/Enemy.h"
#include "Math/MathUtil.h"
#include <algorithm>

void BehaviorStraight::Update(Enemy* enemy) {
    if (!enemy) return;

    float aliveTime = enemy->GetAliveTime();
    float speed = enemy->GetSpeed();
    float flySpeed = speed * config_.flySpeedScale;

    // 指定された移動方向ベクトル（カメラ基準）に従って純粋に直線移動
    Engine::Vector3 localDir = enemy->GetMoveDirection();
    if (localDir.x == 0.0f && localDir.y == 0.0f && localDir.z == 0.0f) {
        localDir = { 0.0f, 0.0f, 1.0f };
    }
    localDir = Normalize(localDir);

    if (enemy->GetCamera()) {
        Engine::Vector3 camFwd = enemy->GetBaseForward();
        Engine::Vector3 camRight = enemy->GetBaseRight();
        Engine::Vector3 camUp = enemy->GetBaseUp();
        moveDirection_ = {
            camRight.x * localDir.x + camUp.x * localDir.y + camFwd.x * localDir.z,
            camRight.y * localDir.x + camUp.y * localDir.y + camFwd.y * localDir.z,
            camRight.z * localDir.x + camUp.z * localDir.y + camFwd.z * localDir.z
        };
    } else {
        moveDirection_ = localDir;
    }
    isInitialized_ = true;

    // レールの向きと移動ベクトルに合わせてモデルのY軸回転を合わせる
    enemy->GetTransform().rotate.y = std::atan2(moveDirection_.x, moveDirection_.z);

    // 飛行中の姿勢変化を表現する微小ロール角（サイン波）の付加
    float swayRoll = std::sin(aliveTime * config_.swayRollSpeed) * config_.swayRollAmount;
    enemy->GetTransform().rotate.z = swayRoll;
    enemy->GetTransform().rotate.x = 0.0f;

    // 前方への巡航速度の計算
    // レールと同じ向きへ進むときは、自機に追いつかれない巡航速度で進む
    float cruiseSpeed = (enemy->GetCamera() && localDir.z > 0.0f) ? config_.cruiseSpeed : flySpeed;
    float currentSpeed = cruiseSpeed;

    // 背後から出現した敵は、最初の boostSeconds の間に加速して自機を一気に追い抜く
    if (enemy->GetSpawnOffset().z < 0.0f && localDir.z > 0.0f && aliveTime < config_.boostSeconds) {
        float boostRatio = (config_.boostSeconds - aliveTime) / config_.boostSeconds;
        currentSpeed += boostRatio * boostRatio * config_.boostSpeed;
    }

    // 背後から自機を追い抜いた敵は、escapeStartSeconds の後に上空へ逃げて画面の外へ去る
    if (enemy->GetSpawnOffset().z < 0.0f && localDir.z > 0.0f && aliveTime >= config_.escapeStartSeconds) {
        float escapeRatio = aliveTime - config_.escapeStartSeconds;
        moveDirection_.y += escapeRatio * config_.escapeRise;
        currentSpeed += escapeRatio * config_.escapeAccel;
        enemy->GetTransform().rotate.x = -std::min(escapeRatio * config_.escapePitchRate, config_.escapeMaxPitch); // 機首を上げる
    }

    // 指定されたベクトルに沿って移動
    enemy->GetTransform().translate.x += moveDirection_.x * currentSpeed;
    enemy->GetTransform().translate.y += moveDirection_.y * currentSpeed;
    enemy->GetTransform().translate.z += moveDirection_.z * currentSpeed;

    // 出現から leaveCheckSeconds たったあと、画面の外に出続けていたら消滅
    if (aliveTime > config_.leaveCheckSeconds && enemy->HasLeftScreen()) {
        enemy->Destroy();
        return;
    }
    // 保険としての最大寿命判定
    else if (aliveTime > config_.maxLifeSeconds) {
        enemy->Destroy();
        return;
    }
}
