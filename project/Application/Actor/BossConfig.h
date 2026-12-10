#pragma once
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <array>

/// <summary>
/// ボスの調整値（resources/config/BossConfig.json）
/// HP・形態変化・体と部品・攻撃・突進・ひるみ・警告の表示
/// </summary>
class BossConfig {
public:
  /// <summary>
  /// ファイルから読む（ファイルにない値は今の値のまま）
  /// </summary>
  void Load();

  /// <summary>
  /// ファイルへ書き出す
  /// </summary>
  void Save();

  /// <summary>
  /// 調整値の ImGui（保存・読み直しのボタンつき）
  /// </summary>
  void DrawImGui();

  // HP・形態変化・突進のあとの隙
  int maxHp = 500; // ボスの最大 HP
  float phase2HpRatio = 0.7f; // HP がこの割合まで減ったら形態変化する（0〜1）
  float transitionSeconds = 3.5f; // 形態変化にかける秒数
  float dashCooldownSeconds = 1.5f; // 突進のあとに隙を晒す秒数
  int dashCooldownTurns = 3; // 突進のあと、突進を候補に戻すまでの攻撃の回数
  // 体と部品
  float colliderRadius = 0.4f; // 本体の当たり判定の半径（コアより小さくして、弾が本体に吸われないようにする）
  float partRingRadius = 0.6f; // コアと装甲を上下左右に並べる、中心からの距離（ボスの大きさに対する割合）
  float coreDepth = -0.6f; // コアを置く前後の位置（ボスの大きさに対する割合。負で手前）
  float bitDepth = -1.2f; // 装甲を置く前後の位置（同じ割合）
  Engine::Vector3 coreModelScale = {0.4f, 0.4f, 0.4f}; // コアのモデルの大きさ
  Engine::Vector4 coreColor = {1.0f, 0.1f, 0.2f, 1.0f}; // コアの色
  float coreScaleRate = 0.3f; // コアの大きさの、ボスの大きさに対する割合
  Engine::Vector4 coreDisabledColor = {0.3f, 0.3f, 0.3f, 1.0f}; // 突進・形態変化の間のコアの色
  Engine::Vector4 coreDeadColor = {0.1f, 0.1f, 0.1f, 1.0f}; // 倒されたあとのコアの色
  int bitHp = 30; // 装甲 1 枚の HP
  Engine::Vector3 bitModelScale = {0.8f, 1.2f, 0.15f}; // 装甲のモデルの大きさ
  Engine::Vector4 bitColor = {0.9f, 0.95f, 1.0f, 1.0f}; // 装甲の色
  float bitScaleRate = 0.6f; // 装甲の大きさの、ボスの大きさに対する割合
  float bitColliderRadius = 1.2f; // 装甲の当たり判定の半径（m）
  float bitFollowRate = 0.1f; // 装甲が元の位置へ 1 フレームで近づく割合
  Engine::Vector4 bitSpreadColor = {0.3f, 0.3f, 0.3f, 1.0f}; // 突進の予兆で装甲が退いている間の色
  Engine::Vector4 hitFlashColor = {1.0f, 0.0f, 0.0f, 1.0f}; // 被弾したときに点滅する色
  Engine::Vector4 telegraphColor = {1.0f, 0.5f, 0.0f, 1.0f}; // 予兆の体の色
  Engine::Vector4 dashTelegraphColor = {1.0f, 0.0f, 0.0f, 1.0f}; // 突進の予兆の体の色
  Engine::Vector4 coreBlastColor = {1.0f, 0.5f, 0.0f, 1.0f}; // 撃破のときにコアが爆発する色
  // 形態変化
  float transitionRetreatDepth = 200.0f; // 形態変化で下がる、カメラから前への距離（m）
  float transitionBurstSeconds = 0.5f; // 形態変化の終わりの、動かずに光る秒数
  float transitionShake = 1.0f; // 形態変化の終わりに震えるいちばん大きな幅（m）
  float transitionFlashSpeed = 10.0f; // 形態変化の始まりの点滅の速さ（rad/秒）
  float transitionFlashSpeedGain = 30.0f; // 形態変化の終わりまでに点滅の速さに足す量（rad/秒）
  float transitionFlashAmount = 0.8f; // 点滅で緑と青を抜く割合（赤く光る強さ）
  // 第 1 形態
  float phase1HoverSeconds = 2.5f; // 攻撃の前に移る秒数
  float phase1CooldownSeconds = 2.0f; // 攻撃のあと、次の攻撃へ移るまでの秒数
  float phase1TelegraphShake = 0.1f; // 予兆で震える幅（m）
  Engine::Vector3 phase1BarrageOffset = {0.0f, 5.0f, 110.0f}; // 通常弾の前に移る先（カメラの右・上・前の向きで m）
  Engine::Vector2 phase1BarrageJitter = {40.0f, 0.0f}; // 通常弾の前に移る先をワールドの X・Y にばらつかせる幅（m）
  float phase1BarrageTelegraphSeconds = 1.0f; // 通常弾の予兆の秒数
  Engine::Vector3 phase1MissileOffset = {0.0f, 15.0f, 250.0f}; // ミサイルの前に移る先（同じ向きで m）
  Engine::Vector2 phase1MissileJitter = {40.0f, 0.0f}; // ミサイルの前に移る先のばらつきの幅（m）
  float phase1MissileTelegraphSeconds = 2.0f; // ミサイルの予兆の秒数
  float telegraphChargeSeconds = 1.0f; // 予兆の粒とミサイルの照準が溜まりきるまでの秒数
  int barrageCount = 5; // 通常弾を扇に撃つ数
  float barrageSpeed = 0.5f; // 通常弾の速さ（m/フレーム）
  float barrageStartAngle = -20.0f; // 扇のいちばん左の弾の角度（度）
  float barrageStepAngle = 10.0f; // 扇の隣の弾との角度（度）
  std::array<float, 4> phase1MissileSpreads = {-1.0f, -0.4f, 0.4f, 1.0f}; // ミサイル 4 発の横への広がり（-1 で左いっぱい、1 で右いっぱい）
  float phase1MissileLaunchSpeed = 15.0f; // ミサイルを横へ広げる速さ（m/フレーム）
  float phase1MissileMaxRise = 0.5f; // ミサイルの上向きの速さのいちばん大きな値（m/フレーム、0 からばらつかせる）
  int phase1MissileFirstWait = 40; // 1 発目のミサイルが追い始めるまでのフレーム数
  int phase1MissileWaitStep = 50; // 次のミサイルが追い始めるまでに足すフレーム数
  // 移るときの曲線（カメラの位置から、カメラの右・上・前の向きで m）
  Engine::Vector3 curveLeftStart = {-600.0f, 50.0f, 0.0f}; // 左から回り込む曲線の、動き出す側の引っ張り点
  Engine::Vector3 curveLeftEnd = {600.0f, -50.0f, 0.0f}; // 左から回り込む曲線の、着く側の引っ張り点
  Engine::Vector3 curveUpStart = {0.0f, 600.0f, 100.0f}; // 上空へ膨らむ曲線の、動き出す側の引っ張り点
  Engine::Vector3 curveUpEnd = {0.0f, -600.0f, 100.0f}; // 上空へ膨らむ曲線の、着く側の引っ張り点
  Engine::Vector3 curveRightStart = {600.0f, 50.0f, 0.0f}; // 右から回り込む曲線の、動き出す側の引っ張り点
  Engine::Vector3 curveRightEnd = {-600.0f, -50.0f, 0.0f}; // 右から回り込む曲線の、着く側の引っ張り点
  // 第 2 形態
  float phase2HoverSeconds = 1.5f; // 攻撃の前に移る秒数
  float phase2CooldownSeconds = 1.0f; // 攻撃のあと、次の攻撃へ移るまでの秒数
  float phase2FirstCooldownSeconds = 2.0f; // 形態変化の直後、初めの攻撃へ移るまでの秒数
  float phase2TelegraphShake = 0.2f; // 予兆で震える幅（m）
  Engine::Vector3 phase2MissileOffset = {0.0f, 0.0f, 200.0f}; // ミサイルの前に移る先（カメラの右・上・前の向きで m）
  Engine::Vector2 phase2MissileJitter = {40.0f, 0.0f}; // ミサイルの前に移る先のばらつきの幅（m）
  float phase2MissileTelegraphSeconds = 1.0f; // ミサイルの予兆の秒数
  Engine::Vector2 phase2DashJitter = {24.0f, 12.0f}; // 突進の前に出てくる位置へ移るときのばらつきの幅（m）
  int phase2MissileCount = 6; // ミサイルを輪に広げる数
  float phase2MissileSpreadX = 7.5f; // ミサイルを横へ広げる速さ（m/フレーム）
  float phase2MissileSpreadY = 3.8f; // ミサイルを縦へ広げる速さ（m/フレーム）
  float phase2MissileBackSpeed = 6.0f; // ミサイルをボスの後ろへ広げる速さ（m/フレーム）
  int phase2MissileFirstWait = 80; // 1 発目のミサイルが追い始めるまでのフレーム数
  int phase2MissileWaitStep = 20; // 次のミサイルが追い始めるまでに足すフレーム数
  // 突進
  float dashTelegraphShake = 0.3f; // 突進の予兆で震える幅（m）
  float dashTelegraphSeconds = 8.0f; // 突進の予兆の秒数
  float dashRetreatDepth = 200.0f; // 突進の予兆で下がる、カメラから前への距離（m）
  float dashRetreatSeconds = 0.5f; // 突進の予兆で下がりきるまでの秒数
  float dashPassBehind = 50.0f; // 突進で通り抜ける、自機から後ろへの距離（m）
  float dashSeconds = 0.8f; // 突進で通り抜けるまでの秒数
  float weakPointDistance = 1.8f; // 的を上下左右に並べる、中心からの距離（ボスの大きさに対する割合）
  float weakPointDepth = -1.0f; // 的を置く前後の位置（同じ割合。負で手前）
  float weakPointScale = 3.0f; // 的の大きさ
  Engine::Vector4 weakPointColor = {1.0f, 0.2f, 0.2f, 1.0f}; // 的の色
  float weakPointColliderRadius = 1.5f; // 的の当たり判定の半径（m）
  float weakPointBobSpeed = 0.1f; // 的が上下に浮く速さ（rad/フレーム）
  float weakPointBobAmount = 0.5f; // 的が上下に浮く幅（ボスの大きさに対する割合）
  int weakPointBonusDamage = 15; // 的を壊したときに、同じ番号の装甲へ与えるダメージ
  // 突進を止められたときのひるみ
  float staggerKnockback = 100.0f; // 奥へ吹き飛ぶ距離（m）
  float staggerDrop = 25.0f; // 吹き飛ぶ間に下へ落ちる距離（m）
  float staggerHoldSeconds = 0.3f; // 止まって震える秒数
  float staggerKnockSeconds = 1.0f; // 吹き飛ぶ秒数
  float staggerReturnSeconds = 0.7f; // 元の位置へ戻る秒数
  float staggerShake = 0.1f; // 止まっている間に震える角度（rad）
  float staggerPitch = 1.2f; // 仰け反るいちばん大きな角度（rad）
  float staggerRoll = 0.8f; // 横に傾くいちばん大きな角度（rad）
  // 突進の警告とミサイルの照準（画面は 1280x720）
  Engine::Vector2 dangerBarSize = {600.0f, 100.0f}; // 突進の警告の帯の大きさ（px）
  Engine::Vector3 dangerBarColor = {1.0f, 0.0f, 0.0f}; // 突進の警告の帯の色
  float dangerBlinkSpeed = 20.0f; // 突進の警告が点滅する速さ（rad/秒）
  float dangerMaxAlpha = 0.8f; // 突進の警告のいちばん濃い不透明度
  Engine::Vector3 reticleColor = {1.0f, 0.0f, 0.0f}; // ミサイルの照準の色
  float reticleOuterOffset = 160.0f; // 照準の外枠の、自機からの距離（px）
  Engine::Vector2 reticleOuterSize = {100.0f, 6.0f}; // 照準の外枠の棒の大きさ（px）
  float reticleOuterAlpha = 0.6f; // 溜まりきる前の外枠の不透明度
  float reticleInnerStartOffset = 200.0f; // 照準の内枠の、溜め始めの自機からの距離（px）
  float reticleInnerShrink = 150.0f; // 溜まりきるまでに内枠が近づく距離（px）
  Engine::Vector2 reticleInnerSize = {10.0f, 50.0f}; // 照準の内枠の棒の大きさ（px）
  float reticleBlinkStart = 0.7f; // 内枠が点滅し始める、溜めの割合
  float reticleBlinkSpeed = 15.0f; // 内枠が点滅する速さ（1 秒あたりの回数）
  float reticleBlinkAlpha = 0.2f; // 点滅で消えている間の内枠の不透明度
  Engine::Vector2 reticleDotSize = {14.0f, 14.0f}; // 溜まりきったときの真ん中の点の大きさ（px）

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("maxHp", maxHp);
    visit("phase2HpRatio", phase2HpRatio);
    visit("transitionSeconds", transitionSeconds);
    visit("dashCooldownSeconds", dashCooldownSeconds);
    visit("dashCooldownTurns", dashCooldownTurns);
    visit("colliderRadius", colliderRadius);
    visit("partRingRadius", partRingRadius);
    visit("coreDepth", coreDepth);
    visit("bitDepth", bitDepth);
    visit("coreModelScale", coreModelScale);
    visit("coreColor", coreColor);
    visit("coreScaleRate", coreScaleRate);
    visit("coreDisabledColor", coreDisabledColor);
    visit("coreDeadColor", coreDeadColor);
    visit("bitHp", bitHp);
    visit("bitModelScale", bitModelScale);
    visit("bitColor", bitColor);
    visit("bitScaleRate", bitScaleRate);
    visit("bitColliderRadius", bitColliderRadius);
    visit("bitFollowRate", bitFollowRate);
    visit("bitSpreadColor", bitSpreadColor);
    visit("hitFlashColor", hitFlashColor);
    visit("telegraphColor", telegraphColor);
    visit("dashTelegraphColor", dashTelegraphColor);
    visit("coreBlastColor", coreBlastColor);
    visit("transitionRetreatDepth", transitionRetreatDepth);
    visit("transitionBurstSeconds", transitionBurstSeconds);
    visit("transitionShake", transitionShake);
    visit("transitionFlashSpeed", transitionFlashSpeed);
    visit("transitionFlashSpeedGain", transitionFlashSpeedGain);
    visit("transitionFlashAmount", transitionFlashAmount);
    visit("phase1HoverSeconds", phase1HoverSeconds);
    visit("phase1CooldownSeconds", phase1CooldownSeconds);
    visit("phase1TelegraphShake", phase1TelegraphShake);
    visit("phase1BarrageOffset", phase1BarrageOffset);
    visit("phase1BarrageJitter", phase1BarrageJitter);
    visit("phase1BarrageTelegraphSeconds", phase1BarrageTelegraphSeconds);
    visit("phase1MissileOffset", phase1MissileOffset);
    visit("phase1MissileJitter", phase1MissileJitter);
    visit("phase1MissileTelegraphSeconds", phase1MissileTelegraphSeconds);
    visit("telegraphChargeSeconds", telegraphChargeSeconds);
    visit("barrageCount", barrageCount);
    visit("barrageSpeed", barrageSpeed);
    visit("barrageStartAngle", barrageStartAngle);
    visit("barrageStepAngle", barrageStepAngle);
    visit("phase1MissileSpreads", phase1MissileSpreads);
    visit("phase1MissileLaunchSpeed", phase1MissileLaunchSpeed);
    visit("phase1MissileMaxRise", phase1MissileMaxRise);
    visit("phase1MissileFirstWait", phase1MissileFirstWait);
    visit("phase1MissileWaitStep", phase1MissileWaitStep);
    visit("curveLeftStart", curveLeftStart);
    visit("curveLeftEnd", curveLeftEnd);
    visit("curveUpStart", curveUpStart);
    visit("curveUpEnd", curveUpEnd);
    visit("curveRightStart", curveRightStart);
    visit("curveRightEnd", curveRightEnd);
    visit("phase2HoverSeconds", phase2HoverSeconds);
    visit("phase2CooldownSeconds", phase2CooldownSeconds);
    visit("phase2FirstCooldownSeconds", phase2FirstCooldownSeconds);
    visit("phase2TelegraphShake", phase2TelegraphShake);
    visit("phase2MissileOffset", phase2MissileOffset);
    visit("phase2MissileJitter", phase2MissileJitter);
    visit("phase2MissileTelegraphSeconds", phase2MissileTelegraphSeconds);
    visit("phase2DashJitter", phase2DashJitter);
    visit("phase2MissileCount", phase2MissileCount);
    visit("phase2MissileSpreadX", phase2MissileSpreadX);
    visit("phase2MissileSpreadY", phase2MissileSpreadY);
    visit("phase2MissileBackSpeed", phase2MissileBackSpeed);
    visit("phase2MissileFirstWait", phase2MissileFirstWait);
    visit("phase2MissileWaitStep", phase2MissileWaitStep);
    visit("dashTelegraphShake", dashTelegraphShake);
    visit("dashTelegraphSeconds", dashTelegraphSeconds);
    visit("dashRetreatDepth", dashRetreatDepth);
    visit("dashRetreatSeconds", dashRetreatSeconds);
    visit("dashPassBehind", dashPassBehind);
    visit("dashSeconds", dashSeconds);
    visit("weakPointDistance", weakPointDistance);
    visit("weakPointDepth", weakPointDepth);
    visit("weakPointScale", weakPointScale);
    visit("weakPointColor", weakPointColor);
    visit("weakPointColliderRadius", weakPointColliderRadius);
    visit("weakPointBobSpeed", weakPointBobSpeed);
    visit("weakPointBobAmount", weakPointBobAmount);
    visit("weakPointBonusDamage", weakPointBonusDamage);
    visit("staggerKnockback", staggerKnockback);
    visit("staggerDrop", staggerDrop);
    visit("staggerHoldSeconds", staggerHoldSeconds);
    visit("staggerKnockSeconds", staggerKnockSeconds);
    visit("staggerReturnSeconds", staggerReturnSeconds);
    visit("staggerShake", staggerShake);
    visit("staggerPitch", staggerPitch);
    visit("staggerRoll", staggerRoll);
    visit("dangerBarSize", dangerBarSize);
    visit("dangerBarColor", dangerBarColor);
    visit("dangerBlinkSpeed", dangerBlinkSpeed);
    visit("dangerMaxAlpha", dangerMaxAlpha);
    visit("reticleColor", reticleColor);
    visit("reticleOuterOffset", reticleOuterOffset);
    visit("reticleOuterSize", reticleOuterSize);
    visit("reticleOuterAlpha", reticleOuterAlpha);
    visit("reticleInnerStartOffset", reticleInnerStartOffset);
    visit("reticleInnerShrink", reticleInnerShrink);
    visit("reticleInnerSize", reticleInnerSize);
    visit("reticleBlinkStart", reticleBlinkStart);
    visit("reticleBlinkSpeed", reticleBlinkSpeed);
    visit("reticleBlinkAlpha", reticleBlinkAlpha);
    visit("reticleDotSize", reticleDotSize);
  }
};
