#include "BehaviorSpline.h"
#include "Actor/Enemy.h"
#include "Actor/Player.h"
#include "Actor/EnemyBullet.h"
#include "Framework/ActorManager.h"
#include "Framework/PrefabManager.h"
#include <cmath>
#include <algorithm>

namespace {
// Catmull-Rom スプラインに必要な最小制御点数
constexpr size_t kMinSplineWaypoints = 4;
// 進行方向を計算するための先読み補間量
constexpr float kLookAheadStep = 0.05f;
// 向き・距離のゼロ判定しきい値
constexpr float kDirectionEpsilon = 0.001f;
} // namespace

BehaviorSpline::BehaviorSpline(const std::vector<Engine::Vector3>& waypoints, float duration, bool isWorldSpace, int fireInterval,
                               Config config)
    : config_(config), waypoints_(waypoints), duration_(duration), isWorldSpace_(isWorldSpace), fireInterval_(fireInterval), fireTimer_(0) {
}

void BehaviorSpline::Update(Enemy* enemy) {
    if (!enemy || waypoints_.size() < kMinSplineWaypoints) return;

    float aliveTime = enemy->GetAliveTime();

    int maxSegments = static_cast<int>(waypoints_.size()) - 1;
    if (maxSegments < 1) return;

    if (duration_ <= 0.0f) duration_ = 1.0f; // ゼロ割防止
    float totalT = (aliveTime / duration_) * static_cast<float>(maxSegments);

    
    // 走り終わったら、爆発させずに消す（撃破に数えないので、点数では逃した敵になる）
    if (totalT >= maxSegments) {
        enemy->Destroy();
        return;
    }

    int segmentIndex = static_cast<int>(totalT);
    if (segmentIndex >= maxSegments) {
        segmentIndex = maxSegments - 1;
    }

    float t = totalT - segmentIndex;

    auto getWaypoint = [&](int index) -> const Engine::Vector3& {
        return waypoints_[(std::max)(0, (std::min)(index, static_cast<int>(waypoints_.size() - 1)))];
    };

    const Engine::Vector3& p0 = getWaypoint(segmentIndex - 1);
    const Engine::Vector3& p1 = getWaypoint(segmentIndex);
    const Engine::Vector3& p2 = getWaypoint(segmentIndex + 1);
    const Engine::Vector3& p3 = getWaypoint(segmentIndex + 2);

    // Spline座標の計算 (MathUtil.hのCatmullRomを使用)
    Engine::Vector3 localPos = CatmullRom(p0, p1, p2, p3, t);

    // 向きの計算 (少し先の未来の座標を見てそこを向く)
    float tNext = t + kLookAheadStep;
    Engine::Vector3 nextLocalPos;
    if (tNext >= 1.0f && segmentIndex + 1 < maxSegments) {
        const Engine::Vector3& np0 = getWaypoint(segmentIndex);
        const Engine::Vector3& np1 = getWaypoint(segmentIndex + 1);
        const Engine::Vector3& np2 = getWaypoint(segmentIndex + 2);
        const Engine::Vector3& np3 = getWaypoint(segmentIndex + 3);
        nextLocalPos = CatmullRom(np0, np1, np2, np3, tNext - 1.0f);
    } else {
        tNext = std::min(1.0f, tNext);
        nextLocalPos = CatmullRom(p0, p1, p2, p3, tNext);
    }
    
    Engine::Vector3 nextWorldPos;

    if (isWorldSpace_) {
        enemy->GetTransform().translate = localPos;
        nextWorldPos = nextLocalPos;
    } else {
        // カメラ相対座標系へ変換
        // スポーンオフセットも加味する（軌道全体をオフセットぶんずらす）
        const Engine::Vector3 finalLocal = localPos + enemy->GetSpawnOffset();
        enemy->GetTransform().translate = enemy->BaseToWorld(finalLocal);
        
        nextWorldPos = enemy->BaseToWorld(nextLocalPos + enemy->GetSpawnOffset());
    }

    Engine::Vector3 dir = {
        nextWorldPos.x - enemy->GetTransform().translate.x,
        nextWorldPos.y - enemy->GetTransform().translate.y,
        nextWorldPos.z - enemy->GetTransform().translate.z
    };
    
    if (std::abs(dir.x) > kDirectionEpsilon || std::abs(dir.z) > kDirectionEpsilon) {
        enemy->GetTransform().rotate.y = std::atan2(dir.x, dir.z);
    }
    
    // 射撃処理
    if (fireInterval_ >= 0) {
        fireTimer_++;
        if (fireTimer_ >= fireInterval_) {
            fireTimer_ = 0;
            const Player* player = enemy->GetPlayer();
            if (player) {
                Engine::Vector3 pPos = player->GetTransform().translate;
                Engine::Vector3 mPos = enemy->GetTransform().translate;
                Engine::Vector3 bulletDir = {pPos.x - mPos.x, pPos.y - mPos.y, pPos.z - mPos.z};
                float dist = std::sqrt(bulletDir.x*bulletDir.x + bulletDir.y*bulletDir.y + bulletDir.z*bulletDir.z);
                if (dist > kDirectionEpsilon) {
                    bulletDir.x /= dist; bulletDir.y /= dist; bulletDir.z /= dist;
                    float bulletSpeed = config_.bulletSpeed;
                    Engine::Vector3 bulletVel = {bulletDir.x * bulletSpeed, bulletDir.y * bulletSpeed, bulletDir.z * bulletSpeed};
                    EnemyBullet::Spawn(mPos, bulletVel, player, EnemyBulletType::NormalDestructible);
                }
            }
        }
    }
}
