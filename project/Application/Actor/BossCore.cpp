#include "Actor/BossCore.h"
#include "Actor/Boss.h"
#include "Actor/BossBit.h"

void BossCore::Initialize() {
  Enemy::Initialize();
  
  // コア自身は死なない（ボス本体が死ねば消滅する）
  SetHP(99999);
  
  // 初期状態では装甲に守られているためロックオン不可にする
  lockable_ = false;
}

void BossCore::Update() {
  if (boss_) {
    const auto& bossScale = boss_->GetTransform().scale;
    const auto& bossRot = boss_->GetTransform().rotate;

    // ボスの大きさと向きに合わせて付ける
    transform_.translate = boss_->ToPartWorldPosition(offset_);

    // 向きもボスに合わせる
    transform_.rotate = bossRot;
    
    // スケールはボスの0.3倍程度
    transform_.scale.x = bossScale.x * 0.3f;
    transform_.scale.y = bossScale.y * 0.3f;
    transform_.scale.z = bossScale.z * 0.3f;
    
    // 突進中、形態変化中、もしくはボスの死亡演出以降は強制的にロックオン不可＆暗くする
    if (boss_->IsDashing() || boss_->IsTransitioning() || boss_->IsDyingOrDefeated()) {
        lockable_ = false;
        if (boss_->IsDyingOrDefeated()) {
            SetBaseColor({0.1f, 0.1f, 0.1f, 1.0f}); // より暗くして完全な機能停止を表現
        } else {
            SetBaseColor({0.3f, 0.3f, 0.3f, 1.0f});
        }
    } else {
        // 全ての装甲が破壊されたら全コアを一斉にロックオン可能にする
        lockable_ = !boss_->HasActiveBits();
        SetBaseColor({1.0f, 1.0f, 1.0f, 1.0f});
    }
  }
  
  Enemy::Update();
}

void BossCore::TakeDamage(int damage, bool isSelfDestruct) {
  if (boss_ && boss_->IsDashing()) {
      return; // 突進中はダメージ無効
  }

  // 自分が受けたダメージを親（ボス）に全額転送する
  if (boss_) {
    boss_->TakeDamage(damage, isSelfDestruct);
  }
  
  // 攻撃が当たったフィードバックとして白く点滅させる（フレーム数で指定）
  StartHitFlash(10);
}
