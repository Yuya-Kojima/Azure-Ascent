#pragma once
#include "Math/Matrix4x4.h"
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include <vector>
#include <memory>
#include <array>
#include "Render/Particle/ParticleEmitter.h"
#include "Render/Particle/BillboardParticleEmitter.h"
#include "Effect/BigEnemyDeath.h"
#include "Actor/BossAttackPattern.h"

class RailCamera;
namespace Engine { class ICamera; }

enum class EffectType {
  HitSpark,          // 着弾ヒットスパーク（通常弾・実弾用）
  HomingHit,         // ホーミング専用着弾（太く鋭い十字グリント＋高速プラズマリング）
  EnemyDeath,        // 敵撃破（大爆発＋ショックウェーブ＋火花散乱）
  EnemyDeathSimple,  // 敵撃破・中（コア＋火花）
  MuzzleRing,        // 急発進・マズルリング（3重リング）
  Count
};

struct EffectCoreConfig {
  bool enable = true;
  float scale = 3.5f;
  float scaleVelocity = -30.0f;
  float life = 0.10f;
};

struct EffectFlareConfig {
  bool enable = true;
  int count = 16;
  float scale = 0.35f;
  float scaleVelocity = -0.8f;
  float speed = 18.0f;
  float lifeMin = 0.12f;
  float lifeMax = 0.22f;
};

struct EffectRingConfig {
  bool enable = true;
  int count = 1;
  float startScale = 0.1f;
  float expandSpeed = 45.0f;
  float life = 0.10f;
};

struct EffectPresetConfig {
  EffectCoreConfig core;
  EffectFlareConfig flare;
  EffectRingConfig ring;
  bool enableShockwave = false;
};

class EffectManager {
public:
  static EffectManager *GetInstance();

  /// <summary>
  /// 初期化（設定を読み、残っているエフェクトを消す。粒の入れ物は最初の1回だけ作る）
  /// </summary>
  void Initialize();

  /// <summary>
  /// 終了（粒の入れ物を解放する。デバイスを消す前に呼ぶ）
  /// </summary>
  void Finalize();

  void Update(const Engine::ICamera* camera);
  void Draw();

  /// <summary>
  /// エディタ上のUI描画（テスト再生用カメラ情報を受け取る）
  /// </summary>
  void DrawEditorUI(RailCamera *railCamera);

  /// <summary>
  /// 汎用エフェクト再生インターフェース
  /// </summary>
  void PlayEffect(EffectType type, const Engine::Vector3 &worldPos,
                  const Engine::Vector4 &color = {1.0f, 1.0f, 1.0f, 1.0f},
                  float scaleMultiplier = 1.0f);

  /// <summary>
  /// ショックウェーブ（波紋）を発生させる
  /// </summary>
  void PlayShockwave(const Engine::Vector3 &worldPos);

  /// <summary>
  /// このフレームだけの衝撃波の輪を渡す（毎フレーム渡し直す。Update で自分の輪と合わせて PostProcess に渡す）
  /// </summary>
  /// <param name="worldPos">輪の中心のワールド座標</param>
  /// <param name="radius">半径（画面の高さを 1 とした長さ）</param>
  /// <param name="thickness">太さの半分（画面の高さを 1 とした長さ）</param>
  /// <param name="distortion">押し曲げる量の最大（画面の高さを 1 とした長さ）</param>
  /// <param name="weight">強さ（0〜1）</param>
  /// <param name="aberration">色ずれ（押し曲げる量に対する赤・青のずらし量の差の割合）</param>
  void SubmitShockwave(const Engine::Vector3 &worldPos, float radius, float thickness,
                       float distortion, float weight, float aberration);

  /// <summary>
  /// ワールド座標を画面の位置（UV、左上 0・右下 1）に変える
  /// </summary>
  static Engine::Vector2 WorldToScreenUV(const Engine::Vector3 &worldPos,
                                 const Engine::Matrix4x4 &viewProj);
  static Engine::Vector2 WorldToScreenUV(const Engine::Vector3 &worldPos, const Engine::ICamera *camera);

  /// <summary>
  /// 汎用的な敵の撃破エフェクト（後方互換ラッパー）
  /// </summary>
  void PlayEnemyDeathEffect(const Engine::Vector3 &worldPos, const Engine::Vector4 &baseColor = {1.0f, 1.0f, 1.0f, 1.0f}) {
    PlayEffect(EffectType::EnemyDeath, worldPos, baseColor);
  }

  /// <summary>
  /// ボスの予兆エフェクト（収束するエネルギー）を発生させる
  /// </summary>
  void PlayBossTelegraphEffect(const Engine::Vector3& center, const Engine::Vector3& targetPos, float chargeRatio, BossAttackPattern attackPattern);

  /// <summary>
  /// ボスの発射時エフェクト（発散するエネルギーと衝撃波）を発生させる
  /// </summary>
  void PlayBossBurstEffect(const Engine::Vector3& center);

  /// <summary>
  /// ミサイル急発進時の白いリングエフェクト（後方互換ラッパー）
  /// </summary>
  void PlayFunnelMuzzleRing(const Engine::Vector3 &worldPos, const Engine::Vector4 &color = {1.0f, 1.0f, 1.0f, 1.0f}) {
    PlayEffect(EffectType::MuzzleRing, worldPos, color);
  }

  /// <summary>
  /// ザコ敵用のシンプルな撃破エフェクト（後方互換ラッパー）
  /// </summary>
  void PlayEnemyDeathSimpleEffect(const Engine::Vector3 &worldPos, const Engine::Vector4 &baseColor = {1.0f, 1.0f, 1.0f, 1.0f}) {
    PlayEffect(EffectType::EnemyDeathSimple, worldPos, baseColor);
  }

  /// <summary>
  /// 大物の死亡演出の、層ごとの入れ物
  /// </summary>
  Engine::IParticleEmitter *GetDeathEmitter(BigEnemyDeath::Layer layer) const {
    return deathParticleGroups_[static_cast<size_t>(layer)].get();
  }

  /// <summary>
  /// 大物の死亡演出の調整値
  /// </summary>
  const BigEnemyDeath::Config &GetDeathConfig() const { return deathConfig_; }

  /// <summary>
  /// 大物の死亡演出の炎の模様を置く原点（燃えている物の位置。毎フレーム渡す）
  /// </summary>
  void SetDeathFireOrigin(const Engine::Vector3 &origin) { deathFireOrigin_ = origin; }

private:
  EffectManager() = default;
  ~EffectManager() = default;
  EffectManager(const EffectManager &) = delete;
  EffectManager &operator=(const EffectManager &) = delete;

  std::unique_ptr<Engine::BillboardParticleEmitter> bossTelegraphNormalParticleGroup_;
  std::unique_ptr<Engine::ParticleEmitter> bossTelegraphNormalEmitter_;


  std::unique_ptr<Engine::BillboardParticleEmitter> bossBurstParticleGroup_;
  std::unique_ptr<Engine::ParticleEmitter> bossBurstEmitter_;

  struct ShockwaveConfig {
    float duration = 0.5f;    // 再生時間
    float maxRadius = 0.8f;   // 最大半径
    float distortion = 0.05f; // 歪みの強さ
    float thickness = 0.1f;   // 波の太さ
  };
  ShockwaveConfig shockwaveConfig_;
  bool isShockwaveConfigDirty_ = false;

  struct ActiveShockwave {
    float timer;
    Engine::Vector3 worldPos;
  };
  std::vector<ActiveShockwave> activeShockwaves_;

  // このフレームだけの輪（SubmitShockwave で受け取り、Update で使って消す）
  struct SubmittedShockwave {
    Engine::Vector3 worldPos;
    float radius;
    float thickness;
    float distortion;
    float weight;
    float aberration;
  };
  std::vector<SubmittedShockwave> submittedShockwaves_;

  // PostProcess に渡せる輪の上限（シェーダーの shockwaves の数）
  static constexpr size_t kMaxShockwaves_ = 5;


  void SaveShockwaveConfig();
  void LoadShockwaveConfig();

  void SaveEffectsConfig();
  void LoadEffectsConfig();

  std::array<EffectPresetConfig, static_cast<size_t>(EffectType::Count)> effectConfigs_;
  bool isEffectsConfigDirty_ = false;
  int selectedEffectIndex_ = 0;

  static const int kMaxHitEffects = 32;
  std::array<std::unique_ptr<Engine::BillboardParticleEmitter>, kMaxHitEffects> hitCoreParticleGroups_;
  std::array<std::unique_ptr<Engine::BillboardParticleEmitter>, kMaxHitEffects> hitFlareParticleGroups_;
  std::array<std::unique_ptr<Engine::BillboardParticleEmitter>, kMaxHitEffects> hitRingParticleGroups_;
  std::array<std::unique_ptr<Engine::BillboardParticleEmitter>, kMaxHitEffects> hitGlintParticleGroups_;

  std::array<std::unique_ptr<Engine::ParticleEmitter>, kMaxHitEffects> deathCoreEmitters_;
  std::array<std::unique_ptr<Engine::ParticleEmitter>, kMaxHitEffects> deathFlareEmitters_;
  std::array<std::unique_ptr<Engine::ParticleEmitter>, kMaxHitEffects> deathRingEmitters_;
  std::array<std::unique_ptr<Engine::ParticleEmitter>, kMaxHitEffects> hitGlintEmitters_;
  int nextHitEffectIndex_ = 0;

  // 大物の死亡演出の、層ごとの入れ物（BigEnemyDeath::Layer の順）と調整値
  std::array<std::unique_ptr<Engine::BillboardParticleEmitter>, BigEnemyDeath::kLayerCount>
      deathParticleGroups_;
  BigEnemyDeath::Config deathConfig_;
  bool isDeathConfigDirty_ = false;
  Engine::Vector3 deathFireOrigin_ = {0.0f, 0.0f, 0.0f}; // 炎の模様を置く原点（ワールド座標）
  float deathFireTime_ = 0.0f;                     // 炎の模様を流す時間（秒）

  // 粒の入れ物（BillboardParticleEmitter）を作ったか
  bool hasCreatedParticleGroups_ = false;

  /// <summary>
  /// 粒の入れ物（GPU バッファ）を作る
  /// </summary>
  void CreateParticleGroups();

  /// <summary>
  /// 粒の出し方の調整値から、エミッターを作る（作り直すと今の値が入る）
  /// </summary>
  void CreateEmitters();

  /// <summary>
  /// すべての粒の入れ物に残っている粒を消す
  /// </summary>
  void ClearParticleGroups();
};
