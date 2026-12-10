#include "Actor/BossBit.h"
#include "Actor/Boss.h"
#include "Actor/BossConfig.h"
#include "Collision/SphereCollider.h"

BossBit::BossBit() {}
BossBit::~BossBit() {}

void BossBit::Initialize() {
    Enemy::Initialize();

    if (boss_) {
        SetColliderRadius(boss_->GetConfig().bitColliderRadius);
    }
}

void BossBit::SetOffset(const Engine::Vector3& offset) {
    baseOffset_ = offset;
    offset_ = offset;
}

void BossBit::SpreadOut() {
    isSpreadingOut_ = true; // ロックオン不可にする
    if (boss_) {
        SetBaseColor(boss_->GetConfig().bitSpreadColor); // 退避中の色
    }
}

void BossBit::ResetPosition() {
    isSpreadingOut_ = false; // ロックオン可能に戻す
    SetBaseColor({1.0f, 1.0f, 1.0f, 1.0f}); // 元の色に戻す
}

void BossBit::TakeDamage(int damage, bool isSelfDestruct) {
    if (isSpreadingOut_) {
        return; // 退避中はダメージ無効
    }
    Enemy::TakeDamage(damage, isSelfDestruct);
}

void BossBit::Update() {
    // 親が死んでいるか存在しなければ自壊
    if (!boss_ || boss_->GetHP() <= 0) {
        Destroy();
    }

    if (!isDead_ && boss_) {
        // 親のスケールと向きを取得
        Engine::Vector3 bossScale = boss_->GetTransform().scale;
        Engine::Vector3 bossRot = boss_->GetTransform().rotate;
        
        // 退避中であっても物理的な移動は行わず、元の位置を維持する
        Engine::Vector3 targetOffset = baseOffset_;
        
        // 滑らかに移動させる
        const BossConfig &config = boss_->GetConfig();
        offset_.x += (targetOffset.x - offset_.x) * config.bitFollowRate;
        offset_.y += (targetOffset.y - offset_.y) * config.bitFollowRate;
        offset_.z += (targetOffset.z - offset_.z) * config.bitFollowRate;

        // ボスの大きさと向きに合わせて付ける
        transform_.translate = boss_->ToPartWorldPosition(offset_);
        
        // 向きもボスに合わせる
        transform_.rotate = bossRot;
        
        // 自身のスケールもボスの大きさに合わせる
        transform_.scale.x = bossScale.x * config.bitScaleRate;
        transform_.scale.y = bossScale.y * config.bitScaleRate;
        transform_.scale.z = bossScale.z * config.bitScaleRate;
    }

    Enemy::Update();
}
