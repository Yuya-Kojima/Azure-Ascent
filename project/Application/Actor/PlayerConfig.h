#pragma once
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <string>

/// <summary>
/// 通常弾の調整値
/// </summary>
struct NormalShotConfig {
  int damage = 1;                                // 敵に当たったときに与えるダメージ
  int enemyBulletDamage = 1;                     // 敵の弾に当たったときに与えるダメージ
  int lifeFrames = 180;                          // 撃ってから消えるまでのフレーム数
  Engine::Vector3 scale = {1.5f, 10.0f, 1.5f};           // 見た目の大きさ（Y が弾の長さ）
  Engine::Vector4 color = {3.0f, 1.5f, 0.2f, 1.0f};      // 見た目の色（1 を超えると光る）
  float colliderRadius = 2.0f;                   // 当たり判定の半径（m）
  Engine::Vector4 hitSparkColor = {2.0f, 1.4f, 0.4f, 1.0f}; // 当たったときの火花の色

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("damage", damage);
    visit("enemyBulletDamage", enemyBulletDamage);
    visit("lifeFrames", lifeFrames);
    visit("scale", scale);
    visit("color", color);
    visit("colliderRadius", colliderRadius);
    visit("hitSparkColor", hitSparkColor);
  }
};

/// <summary>
/// ロックオン弾の調整値
/// </summary>
struct HomingShotConfig {
  int damage = 5;                                 // 敵に当たったときに与えるダメージ
  int enemyBulletDamage = 1;                      // 狙いを失ったあとに敵の弾に当たったときに与えるダメージ
  Engine::Vector3 scale = {0.5f, 4.0f, 0.5f};             // 見た目の大きさ（Y が弾の長さ）
  Engine::Vector4 color = {0.3f, 3.5f, 5.0f, 1.0f};       // 見た目の色（1 を超えると光る）
  float colliderRadius = 1.0f;                    // 当たり判定の半径（m）
  Engine::Vector4 hitColor = {0.6f, 2.5f, 4.0f, 1.0f};    // 当たったときの光と火花の色
  float trailHeadWidth = 0.8f;                    // 軌跡の弾のすぐ後ろの太さ（m）
  float trailTailWidth = 0.05f;                   // 軌跡の末尾の太さ（m）
  Engine::Vector3 trailColor = {0.2f, 3.5f, 4.5f};        // 軌跡の色（末尾へ向かって透明にする）

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("damage", damage);
    visit("enemyBulletDamage", enemyBulletDamage);
    visit("scale", scale);
    visit("color", color);
    visit("colliderRadius", colliderRadius);
    visit("hitColor", hitColor);
    visit("trailHeadWidth", trailHeadWidth);
    visit("trailTailWidth", trailTailWidth);
    visit("trailColor", trailColor);
  }
};

/// <summary>
/// 自機の調整値（resources/config/PlayerConfig.json）
/// HP・被弾・撃ち方・狙い・見た目と、自分の弾 2 種類
/// </summary>
struct PlayerConfig {
  // HP と被弾
  int maxHp = 10;                                   // 最大 HP
  int contactDamage = 1;                            // 敵や敵の弾にぶつかったときに受けるダメージ
  int invincibleFrames = 60;                        // 被弾してから無敵でいるフレーム数
  int invincibleBlinkFrames = 4;                    // 無敵の間に点滅で消える・出るを切り替えるフレーム数
  Engine::Vector3 damageFlashColor = {1.0f, 0.0f, 0.0f};    // 被弾したときに画面を光らせる色
  float damageFlashIntensity = 0.6f;                // 被弾したときに画面を光らせる強さ
  float flashFadeRate = 0.9f;                       // 画面の光の強さに 1 フレームごとに掛ける割合

  // 撃ち方
  float lockOnHoldSeconds = 0.15f;                  // ボタンをこの秒より長く押すとロックオンに切り替える
  int homingFireIntervalFrames = 3;                 // ロックオン弾を 1 発ずつ出す間隔（フレーム）
  float homingMuzzleForward = 2.0f;                 // ロックオン弾を出す所の、自機からカメラの前の向きへの距離（m）
  float homingFanAngle = 1.05f;                     // ロックオン弾を扇に広げる角度の片側（ラジアン）
  float homingFanRadiusScale = 2.2f;                // 扇の左右の広がりの、homingSpreadX に掛ける倍率
  float homingRiseEven = 0.4f;                      // 3 発以上のとき、偶数番目の弾の上向きの速さに足す量
  float homingRiseOdd = -0.2f;                      // 3 発以上のとき、奇数番目の弾の上向きの速さに足す量
  float homingStartPush = 8.0f;                     // ロックオン弾の始まりを、出す所から初速の向きへ押し出す距離（m）

  // 狙いと位置
  float aimAssistScreenRadius = 40.0f;              // 通常弾で、照準に重なっているとみなす画面の上の半径（px、1280x720 基準）
  float aimConvergenceDistance = 150.0f;            // 敵がいないとき、通常弾が照準と重なるカメラからの距離（m）
  float framingDistance = 10.0f;                    // 構図の中で自機を置く、カメラからの距離（m）
  float downMoveRatio = 0.5f;                       // 下へ動ける範囲の、playerMaxMoveY に対する割合
  float flightTurnRate = 0.12f;                     // 見た目の向きが目標の向きへ 1 フレームで近づく割合

  // 体と見た目
  float bodyScale = 5.0f;                           // 自機の大きさの倍率
  float colliderRadius = 0.4f;                      // 当たり判定の半径（m）
  Engine::Vector4 threatBodyColor = {2.0f, 0.35f, 0.3f, 1.0f}; // 狙われている光がいちばん強いときの体の色
  Engine::Vector3 threatRimColor = {1.0f, 0.1f, 0.05f};     // 狙われている間の体のふちの光の色
  float threatBodyMix = 0.7f;                       // 体の色を threatBodyColor へ寄せる最大の割合
  float threatRimIntensity = 2.0f;                  // 体のふちの光のいちばん強い明るさ
  float threatRimPower = 2.5f;                      // 体のふちの光の広がり（大きいほど細い）

  NormalShotConfig normalShot; // 通常弾
  HomingShotConfig homingShot; // ロックオン弾

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("maxHp", maxHp);
    visit("contactDamage", contactDamage);
    visit("invincibleFrames", invincibleFrames);
    visit("invincibleBlinkFrames", invincibleBlinkFrames);
    visit("damageFlashColor", damageFlashColor);
    visit("damageFlashIntensity", damageFlashIntensity);
    visit("flashFadeRate", flashFadeRate);
    visit("lockOnHoldSeconds", lockOnHoldSeconds);
    visit("homingFireIntervalFrames", homingFireIntervalFrames);
    visit("homingMuzzleForward", homingMuzzleForward);
    visit("homingFanAngle", homingFanAngle);
    visit("homingFanRadiusScale", homingFanRadiusScale);
    visit("homingRiseEven", homingRiseEven);
    visit("homingRiseOdd", homingRiseOdd);
    visit("homingStartPush", homingStartPush);
    visit("aimAssistScreenRadius", aimAssistScreenRadius);
    visit("aimConvergenceDistance", aimConvergenceDistance);
    visit("framingDistance", framingDistance);
    visit("downMoveRatio", downMoveRatio);
    visit("flightTurnRate", flightTurnRate);
    visit("bodyScale", bodyScale);
    visit("colliderRadius", colliderRadius);
    visit("threatBodyColor", threatBodyColor);
    visit("threatRimColor", threatRimColor);
    visit("threatBodyMix", threatBodyMix);
    visit("threatRimIntensity", threatRimIntensity);
    visit("threatRimPower", threatRimPower);
    normalShot.Visit([&visit](const std::string &key, auto &value) { visit("normalShot." + key, value); });
    homingShot.Visit([&visit](const std::string &key, auto &value) { visit("homingShot." + key, value); });
  }
};
