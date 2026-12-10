#pragma once
#include "Actor/Behavior/BehaviorFighter.h"
#include "Actor/Behavior/BehaviorMeteor.h"
#include "Actor/Behavior/BehaviorSineWave.h"
#include "Actor/Behavior/BehaviorSpline.h"
#include "Actor/Behavior/BehaviorStrafe.h"
#include "Actor/Behavior/BehaviorStraight.h"
#include "Actor/Behavior/BehaviorTurret.h"
#include <string>

/// <summary>
/// 雑魚の動きの調整値（resources/config/ZakoBehaviorConfig.json）
/// 動きの種類ごとの値をまとめ、キーの頭に種類の名前を付けて 1 つのファイルに入れる
/// </summary>
struct ZakoBehaviorConfig {
  BehaviorStraight::Config straight; // 直進
  BehaviorSineWave::Config sineWave; // 波打ち
  BehaviorFighter::Config fighter;   // 戦闘機
  BehaviorMeteor::Config meteor;     // 突撃
  BehaviorStrafe::Config strafe;     // 横切りながら撃つ
  BehaviorTurret::Config turret;     // 砲台
  BehaviorSpline::Config spline;     // 道筋に沿う

  template <class Visitor> void Visit(Visitor &&visit) {
    VisitWithPrefix(visit, "straight.", straight);
    VisitWithPrefix(visit, "sineWave.", sineWave);
    VisitWithPrefix(visit, "fighter.", fighter);
    VisitWithPrefix(visit, "meteor.", meteor);
    VisitWithPrefix(visit, "strafe.", strafe);
    VisitWithPrefix(visit, "turret.", turret);
    VisitWithPrefix(visit, "spline.", spline);
  }

private:
  // config の値を、キーの頭に prefix を付けて visit に渡す
  template <class Visitor, class Config>
  static void VisitWithPrefix(const Visitor &visit, const std::string &prefix, Config &config) {
    config.Visit([&visit, &prefix](const std::string &key, auto &value) { visit(prefix + key, value); });
  }
};
