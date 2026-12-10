#include "Actor/BossBit.h"
#include "Actor/Boss.h"
#include "Collision/SphereCollider.h"

BossBit::BossBit() {}
BossBit::~BossBit() {}

void BossBit::Initialize() {
    Enemy::Initialize();

    SetColliderRadius(1.2f); // 装甲板として少し大きめの当たり判定
}

void BossBit::SetOffset(const Vector3& offset) {
    baseOffset_ = offset;
    offset_ = offset;
}

void BossBit::SpreadOut() {
    isSpreadingOut_ = true; // ロックオン不可にする
    SetBaseColor({0.3f, 0.3f, 0.3f, 1.0f}); // 退避中の色（暗い灰色）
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
        Vector3 bossScale = boss_->GetTransform().scale;
        Vector3 bossRot = boss_->GetTransform().rotate;
        
        // 退避中であっても物理的な移動は行わず、元の位置を維持する
        Vector3 targetOffset = baseOffset_;
        
        // 滑らかに移動させる
        offset_.x += (targetOffset.x - offset_.x) * 0.1f;
        offset_.y += (targetOffset.y - offset_.y) * 0.1f;
        offset_.z += (targetOffset.z - offset_.z) * 0.1f;

        // ボスの大きさと向きに合わせて付ける
        transform_.translate = boss_->ToPartWorldPosition(offset_);
        
        // 向きもボスに合わせる
        transform_.rotate = bossRot;
        
        // 自身のスケールもボスの大きさに合わせる
        transform_.scale.x = bossScale.x * 0.6f;
        transform_.scale.y = bossScale.y * 0.6f;
        transform_.scale.z = bossScale.z * 0.6f;
    }

    Enemy::Update();
}
