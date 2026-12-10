#include "Actor/BossCore.h"
#include "Actor/Boss.h"
#include "Actor/BossBit.h"
#include "Actor/BossConfig.h"

namespace {
constexpr int kCoreHp = 99999;          // コアの体力（実質的に死なない値）
constexpr int kCoreHitFlashFrames = 10; // 被弾時に白く点滅させる長さ（フレーム）
} // namespace

void BossCore::Initialize() {
  Enemy::Initialize();
  
  // コア自身は死なない（ボス本体が死ねば消滅する）
  SetHP(kCoreHp);
  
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
    
    // スケールはボスの大きさに決まった割合を掛ける
    const BossConfig &config = boss_->GetConfig();
    transform_.scale.x = bossScale.x * config.coreScaleRate;
    transform_.scale.y = bossScale.y * config.coreScaleRate;
    transform_.scale.z = bossScale.z * config.coreScaleRate;
    
    // 突進中、形態変化中、もしくはボスの死亡演出以降は強制的にロックオン不可＆暗くする
    if (boss_->IsDashing() || boss_->IsTransitioning() || boss_->IsDyingOrDefeated()) {
        lockable_ = false;
        if (boss_->IsDyingOrDefeated()) {
            SetBaseColor(config.coreDeadColor); // より暗くして完全な機能停止を表現
        } else {
            SetBaseColor(config.coreDisabledColor);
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
  StartHitFlash(kCoreHitFlashFrames);
}
