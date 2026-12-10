#pragma once
#include "Math/Matrix4x4.h"
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include "Render/Sprite/Sprite.h"
#include <memory>
#include <vector>
#include <array>

#include "Framework/ActorRef.h"
#include "Framework/BaseActor.h"

namespace Engine { class SpriteRenderer; }

/// <summary>
/// ロックオンを管理する専用クラス
/// </summary>
class LockOn {
public:
  static const size_t kMaxLockOnPerVolley = 8; // 1回の一斉射撃でロックオンできる最大数

  /// <summary>
  /// ロックオンの調整値（resources/config/LockOnConfig.json）
  /// </summary>
  struct Config {
    int lockOnIntervalFrames = 6; // 次の敵をロックオンするまでの間隔（フレーム）
    // n体目のロックオン音の高さ（基準音からの半音数）。ドレミファソラシド
    std::array<int, kMaxLockOnPerVolley> scaleSemitones = {0, 2, 4, 5, 7, 9, 11, 12};
    float markerSize = 60.0f;                       // マーカーの基本の大きさ（px）
    float convergeSeconds = 0.4f;                   // マーカーが外から飛んできて収まるまでの秒
    float flyInRatio = 0.7f;                        // 収まるまでのうち、飛んできて潰れるまでの時間の割合
    float flyInStartScale = 15.0f;                  // 飛んでくる始まりの大きさ（基本の大きさに対する倍率）
    float squashScale = 0.5f;                       // 潰れたときの大きさ（同じ倍率）
    float flyInSpin = 3.0f;                         // 飛んでくる始まりの回転（ラジアン）
    Engine::Vector3 lockingColor = {0.3f, 1.3f, 2.0f};      // 撃つ前のマーカーの色
    float lockingSpinSpeed = 0.8f;                  // 撃つ前に収まったあと回る速さ（ラジアン/秒）
    float lockingPulseSpeed = 8.0f;                 // 撃つ前に収まったあと脈打つ速さ（ラジアン/秒）
    float lockingPulseAmount = 0.04f;               // 撃つ前に収まったあと脈打つ大きさの割合
    Engine::Vector4 trackingColor = {2.2f, 0.65f, 0.15f, 0.95f}; // 撃ったあと（弾が飛んでいる間）のマーカーの色
    float trackingScale = 0.95f;                    // 撃ったあとの大きさ（基本の大きさに対する倍率）
    float trackingAngle = 0.785398f;                // 撃ったあとの傾き（ラジアン、45 度で X の形）
    float trackingPulseSpeed = 10.0f;               // 撃ったあと脈打つ速さ（ラジアン/秒）
    float trackingPulseAmount = 0.03f;              // 撃ったあと脈打つ大きさの割合

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("lockOnIntervalFrames", lockOnIntervalFrames);
      visit("scaleSemitones", scaleSemitones);
      visit("markerSize", markerSize);
      visit("convergeSeconds", convergeSeconds);
      visit("flyInRatio", flyInRatio);
      visit("flyInStartScale", flyInStartScale);
      visit("squashScale", squashScale);
      visit("flyInSpin", flyInSpin);
      visit("lockingColor", lockingColor);
      visit("lockingSpinSpeed", lockingSpinSpeed);
      visit("lockingPulseSpeed", lockingPulseSpeed);
      visit("lockingPulseAmount", lockingPulseAmount);
      visit("trackingColor", trackingColor);
      visit("trackingScale", trackingScale);
      visit("trackingAngle", trackingAngle);
      visit("trackingPulseSpeed", trackingPulseSpeed);
      visit("trackingPulseAmount", trackingPulseAmount);
    }
  };

  /// <summary>
  /// 調整値の ImGui（保存・読み直しのボタンつき）
  /// </summary>
  void DrawConfigImGui();

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(Engine::SpriteRenderer *spriteRenderer);

  /// <summary>
  /// 毎フレームの更新
  /// </summary>
  /// <param name="enemies">ターゲット候補となる敵のリスト</param>
  /// <param name="viewProjectionMatrix">現在のカメラのViewProjection行列</param>
  /// <param name="reticlePos">プレイヤーのメイン照準の2D座標</param>
  /// <param name="isLockOnMode">プレイヤーがロックオンボタンを長押ししているか</param>
  /// <param name="eyePosition">カメラの位置（陰の判定で、ここから敵への線を引く）</param>
  void Update(const std::vector<Engine::BaseActor *> &targets,
              const Engine::Matrix4x4 &viewProjectionMatrix,
              Engine::Vector2 reticlePos,
              bool isLockOnMode, float lockOnRadius,
              const Engine::Vector3 &eyePosition);

  /// <summary>
  /// 敵を隠す箱を渡す。カメラから敵への線がどれかの箱を通る敵は、新しくロックしない（ロック済みは外さない）
  /// </summary>
  /// <param name="worldToBoxes">箱ごとの、ワールド座標を箱の中の座標（箱が -1〜1 になる）へ移す行列。nullptr なら陰を見ない</param>
  void SetOccluders(const std::vector<Engine::Matrix4x4> *worldToBoxes) {
    occluders_ = worldToBoxes;
  }

  /// <summary>
  /// 2Dカーソルの描画
  /// </summary>
  void Draw();

  /// <summary>
  /// ロックオン状態の種別
  /// </summary>
  enum class TargetState {
    Locking,  // ロックオン準備中（長押し中、発射前）
    Tracking  // ホーミング弾追尾中（発射後、着弾待ち）
  };

  /// <summary>
  /// ロックオン状態を解除（すべて解除）
  /// </summary>
  void Clear();

  /// <summary>
  /// 準備中（Locking）のターゲットのみ解除（キャンセル時）
  /// </summary>
  void ClearLocking();

  /// <summary>
  /// ホーミング弾発射時の通知（Locking 状態の敵を Tracking 状態へ移行）
  /// </summary>
  void OnHomingFired();

  /// <summary>
  /// ホーミング弾着弾時の通知（指定ターゲットの追尾マーカーを解除）
  /// </summary>
  void RemoveTrackingTarget(Engine::BaseActor* target);

  // 準備中（Locking）の敵のうち、まだ生きているもの
  std::vector<Engine::BaseActor*> GetTargets() const;

  /// <summary>
  /// from から to への線分が、どれかの箱を通るか
  /// </summary>
  bool IsHidden(const Engine::Vector3 &from, const Engine::Vector3 &to) const;

private:
  // 準備中（Locking）の枠の数
  size_t GetLockingCount() const;

  struct TargetInfo {
    Engine::ActorRef<Engine::BaseActor> actor;
    float lockTime = 0.0f; // 経過時間（秒）
    TargetState state = TargetState::Locking;
  };

  static const size_t kMaxDisplayReticles = 16; // 画面上に表示できるマーカー最大数
  static constexpr float kParallelEpsilon = 1e-6f; // 陰の判定で、線分がその軸に平行とみなす長さ（箱の中の座標）
  static constexpr float kSemitonesPerOctave = 12.0f; // 1オクターブ（周波数2倍）の半音数
  Config config_;                              // 調整値
  std::vector<TargetInfo> targetInfos_;         // ロックオン・追尾演出用の詳細情報リスト
  int lockOnDelayTimer_ = 0;                    // ロックオン間隔を管理するタイマー
  const std::vector<Engine::Matrix4x4> *occluders_ = nullptr; // 敵を隠す箱（ワールド → 箱の中の座標）
  
  // 照準（マーカー）用スプライト
  std::array<std::unique_ptr<Engine::Sprite>, kMaxDisplayReticles> reticles_;
  
  Engine::Matrix4x4 viewProjectionMatrix_;  // 描画用のカメラ行列キャッシュ
};
