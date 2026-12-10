#include "Actor/BossWeakPoint.h"
#include "Actor/Boss.h"
#include "Collision/SphereCollider.h"
#include <cmath>

BossWeakPoint::BossWeakPoint() {}
BossWeakPoint::~BossWeakPoint() {}

void BossWeakPoint::Initialize() {
    Enemy::Initialize();
    
    SetHP(1); // 1発で壊れるように
    SetBaseColor({1.0f, 0.2f, 0.2f, 1.0f}); // 赤く発光する的
    transform_.scale = {3.0f, 3.0f, 3.0f};
    
    SetColliderRadius(1.5f); // 狙いやすいように少し大きめ
}

void BossWeakPoint::SetOffset(const Vector3& offset) {
    baseOffset_ = offset;
    offset_ = offset;
}

void BossWeakPoint::Update() {
    // 親が死んでいるか存在しなければ自壊
    if (!boss_ || boss_->GetHP() <= 0) {
        Destroy();
    }

    if (!isDead_ && boss_) {
        // 親の向きを取得
        Vector3 bossRot = boss_->GetTransform().rotate;
        
        bobbingTimer_ += 0.1f;
        // ふわふわ浮かせる
        offset_.x = baseOffset_.x;
        offset_.y = baseOffset_.y + std::sin(bobbingTimer_) * 0.5f;
        offset_.z = baseOffset_.z;

        // ボスの大きさと向きに合わせて付ける
        transform_.translate = boss_->ToPartWorldPosition(offset_);
        
        // 向きもボスに合わせる
        transform_.rotate = bossRot;
        

    }

    Enemy::Update();
}
