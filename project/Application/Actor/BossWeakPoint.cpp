#include "Actor/BossWeakPoint.h"
#include "Actor/Boss.h"
#include "Actor/BossConfig.h"
#include "Collision/SphereCollider.h"
#include <cmath>

BossWeakPoint::BossWeakPoint() {}
BossWeakPoint::~BossWeakPoint() {}

void BossWeakPoint::Initialize() {
    Enemy::Initialize();
    
    SetHP(1); // 1発で壊れるように
    if (boss_) {
        const BossConfig &config = boss_->GetConfig();
        SetBaseColor(config.weakPointColor);
        transform_.scale = {config.weakPointScale, config.weakPointScale, config.weakPointScale};
        SetColliderRadius(config.weakPointColliderRadius);
    }
}

void BossWeakPoint::SetOffset(const Engine::Vector3& offset) {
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
        Engine::Vector3 bossRot = boss_->GetTransform().rotate;
        
        const BossConfig &config = boss_->GetConfig();
        bobbingTimer_ += config.weakPointBobSpeed;
        // ふわふわ浮かせる
        offset_.x = baseOffset_.x;
        offset_.y = baseOffset_.y + std::sin(bobbingTimer_) * config.weakPointBobAmount;
        offset_.z = baseOffset_.z;

        // ボスの大きさと向きに合わせて付ける
        transform_.translate = boss_->ToPartWorldPosition(offset_);
        
        // 向きもボスに合わせる
        transform_.rotate = bossRot;
        

    }

    Enemy::Update();
}
