#include "EffectManager.h"
#include "Core/GameTime.h"
#include "Framework/ConfigValue.h"
#include "Framework/JsonFile.h"
#include "../../externals/nlohmann/json.hpp"
#include "Camera/ICamera.h"
#include "Camera/RailCamera.h"
#include "Render/Renderer/PostProcess.h"
#include "Scene/SceneManager.h"
#ifdef USE_IMGUI
#include <imgui.h>
#endif
#include <filesystem>
#include <fstream>
#include <iomanip>

namespace {
// 大物の死亡演出の層ごとの絵・数の上限・混ぜ方（BigEnemyDeath::Layer の順）
struct DeathGroupSpec {
  const char *texture;
  uint32_t maxParticles;
  Engine::IParticleEmitter::BlendMode blendMode;
  Engine::IParticleEmitter::FireMode fireMode; // 炎の描き方（Off でなければ板の中で回さない）
};
constexpr DeathGroupSpec kDeathGroupSpecs[BigEnemyDeath::kLayerCount] = {
    {"resources/death_glow.png", 2000, Engine::IParticleEmitter::BlendMode::Add, Engine::IParticleEmitter::FireMode::Off},              // 閃光
    {"resources/death_fire.png", 30000, Engine::IParticleEmitter::BlendMode::Premultiplied, Engine::IParticleEmitter::FireMode::Ball},  // 炎
    {"resources/death_glow.png", 60000, Engine::IParticleEmitter::BlendMode::Add, Engine::IParticleEmitter::FireMode::Off},             // 火花
    {"resources/death_puff.png", 30000, Engine::IParticleEmitter::BlendMode::Alpha, Engine::IParticleEmitter::FireMode::Off},           // 黒煙
    {"resources/death_fire.png", 30000, Engine::IParticleEmitter::BlendMode::Premultiplied, Engine::IParticleEmitter::FireMode::Flame}, // 燃え続ける炎
};
constexpr float kDeathFrameTime = Engine::kFixedDeltaTime; // 1 フレームの秒数
constexpr float kFallbackClipW = 0.0001f; // カメラの後ろのときに w の代わりに使う値
#ifdef USE_IMGUI
constexpr float kTestPlayDistance = 25.0f; // テスト再生でエフェクトを出す、カメラの前の距離
constexpr int kWideButtonHeight = 30;      // 横いっぱいのボタンの高さ（ピクセル）
constexpr int kDirtyButtonColorCount = 3;  // 未保存のときに積むボタンの色の数
const ImVec4 kDirtyButtonColor = ImVec4(0.8f, 0.6f, 0.0f, 1.0f);        // 未保存のときの保存ボタンの色
const ImVec4 kDirtyButtonHoveredColor = ImVec4(0.9f, 0.7f, 0.1f, 1.0f); // 未保存のときの保存ボタンにカーソルが乗った色
const ImVec4 kDirtyButtonActiveColor = ImVec4(1.0f, 0.8f, 0.2f, 1.0f);  // 未保存のときの保存ボタンを押している色
const ImVec4 kTestPlayButtonColor = ImVec4(0.2f, 0.6f, 0.2f, 1.0f);     // テスト再生ボタンの色
#endif

// エミッター 1 つぶんの初期値（大きさ・速さ・範囲は x・y・z に同じ値を入れる）
struct EmitterSpec {
  float halfSize;       // 発生範囲（AABB の半分）
  int count;            // 一度に出す数
  float baseVelocity;   // 初速
  float velocityRandom; // 初速のばらつき（±）
  float lifeMin;        // 最短寿命（秒）
  float lifeMax;        // 最長寿命（秒）
  float baseScale;      // 出たときの大きさ
  float scaleRandom;    // 大きさのばらつき
  float scaleVelocity;  // 1 秒あたりの大きさの変化
  Engine::Vector4 color;        // 色
  bool isConverge;      // 発生位置から中心へ向かって飛ぶか

  template <class Visitor> void Visit(Visitor &&visit) {
    visit("halfSize", halfSize);
    visit("count", count);
    visit("baseVelocity", baseVelocity);
    visit("velocityRandom", velocityRandom);
    visit("lifeMin", lifeMin);
    visit("lifeMax", lifeMax);
    visit("baseScale", baseScale);
    visit("scaleRandom", scaleRandom);
    visit("scaleVelocity", scaleVelocity);
    visit("color", color);
    visit("isConverge", isConverge);
  }
};

/// <summary>
/// 粒の出し方の調整値（resources/config/ParticleConfig.json）
/// </summary>
struct ParticleConfig {
  // ボス：通常弾の予兆。広い範囲から中心へ吸い込まれ、着く頃に縮んで消える赤・オレンジの光
  EmitterSpec bossTelegraph = {40.0f, 1, 0.0f, 0.0f, 0.5f, 0.5f, 3.0f, 2.0f, -3.0f, {5.0f, 1.0f, 0.2f, 1.0f}, true};
  // ボス：攻撃時。一瞬で膨らむ白・黄色のフラッシュ
  EmitterSpec bossBurst = {0.0f, 1, 0.0f, 0.0f, 0.3f, 0.3f, 10.0f, 0.0f, 400.0f, {4.0f, 3.0f, 1.0f, 0.8f}, false};
  // 雑魚敵：死亡時のコア（大きさ・寿命は着弾・撃破の演出の値で上書きする）
  EmitterSpec deathCore = {0.0f, 1, 0.0f, 0.0f, 0.5f, 0.5f, 20.0f, 0.0f, -20.0f, {1.0f, 0.8f, 0.8f, 1.0f}, false};
  // 雑魚敵：死亡時に散る火花（大きさ・数・寿命・速さは着弾・撃破の演出の値で上書きする）
  EmitterSpec deathFlare = {0.5f, 40, -30.0f, 30.0f, 0.4f, 0.6f, 0.8f, 0.0f, -1.0f, {2.0f, 0.6f, 0.1f, 1.0f}, false};
  // 雑魚敵：死亡時のリング衝撃波（大きさ・寿命は着弾・撃破の演出の値で上書きする）
  EmitterSpec deathRing = {0.0f, 1, 0.0f, 0.0f, 0.7f, 0.7f, 0.1f, 0.0f, 80.0f, {2.0f, 0.2f, 0.1f, 1.0f}, false};
  // ホーミング弾の着弾のグリント（大きさ・寿命は着弾・撃破の演出の値で上書きする）
  EmitterSpec hitGlint = {0.0f, 1, 0.0f, 0.0f, 0.2f, 0.2f, 32.0f, 0.0f, -10.0f, {1.0f, 1.0f, 1.0f, 1.0f}, false};

  float telegraphEmitUntil = 0.6f; // 予兆の粒を出すのをやめる溜めの割合（そこから先は吸い込まれるだけ）
  int telegraphBaseCount = 3;      // 予兆の粒を 1 フレームに出す、溜め始めの数
  int telegraphAddCount = 15;      // 出すのをやめる直前までに、1 フレームに出す数へ足す数
  float flareBrightness = 1.5f;    // 火花の色に掛ける明るさの倍率
  float ringScaleStep = 0.15f;     // リングを重ねるとき、1 枚ごとに足す始まりの大きさ
  float ringSpeedStep = 2.0f;      // リングを重ねるとき、1 枚ごとに広がる速さから引く量
  float ringBrightness = 1.8f;     // リングの色に掛ける明るさの倍率

  template <class Visitor> void Visit(Visitor &&visit) {
    const auto visitSpec = [&visit](const std::string &prefix, EmitterSpec &spec) {
      spec.Visit([&visit, &prefix](const std::string &key, auto &value) { visit(prefix + key, value); });
    };
    visitSpec("bossTelegraph.", bossTelegraph);
    visitSpec("bossBurst.", bossBurst);
    visitSpec("deathCore.", deathCore);
    visitSpec("deathFlare.", deathFlare);
    visitSpec("deathRing.", deathRing);
    visitSpec("hitGlint.", hitGlint);
    visit("telegraphEmitUntil", telegraphEmitUntil);
    visit("telegraphBaseCount", telegraphBaseCount);
    visit("telegraphAddCount", telegraphAddCount);
    visit("flareBrightness", flareBrightness);
    visit("ringScaleStep", ringScaleStep);
    visit("ringSpeedStep", ringSpeedStep);
    visit("ringBrightness", ringBrightness);
  }
};

// 粒の出し方の調整値のファイル
const char *const kParticleConfigPath = "resources/config/ParticleConfig.json";
// 粒の出し方の調整値
ParticleConfig particleConfig;

/// <summary>
/// spec の初期値で、group へ粒を出すエミッターを作る（中心は原点、出すのは手動）
/// </summary>
std::unique_ptr<Engine::ParticleEmitter> CreateEmitter(Engine::IParticleEmitter *group, const EmitterSpec &spec) {
  const auto uniform = [](float v) { return Engine::Vector3{v, v, v}; };
  auto emitter = std::make_unique<Engine::ParticleEmitter>(
      group, Engine::Vector3{0.0f, 0.0f, 0.0f}, uniform(spec.halfSize), spec.count, 0.0f,
      uniform(spec.baseVelocity), uniform(spec.velocityRandom), spec.lifeMin, spec.lifeMax);
  emitter->SetBaseScale(uniform(spec.baseScale));
  emitter->SetScaleRandom(uniform(spec.scaleRandom));
  emitter->SetScaleVelocity(uniform(spec.scaleVelocity));
  emitter->SetColor(spec.color);
  emitter->SetIsConverge(spec.isConverge);
  return emitter;
}

// 着弾・撃破の演出 1 種類ぶんの名前とテスト再生の色
struct EffectTypeInfo {
  const char *key;   // EffectsConfig.json のキー
  const char *label; // ImGui の選択肢の名前
  Engine::Vector4 testColor; // ImGui のテスト再生で使う色
};
// 着弾・撃破の演出の名前の表。EffectType の並びと同じ
const std::array<EffectTypeInfo, static_cast<size_t>(EffectType::Count)> kEffectTypeInfos = {{
    {"HitSpark", "HitSpark (通常弾着弾)", {2.0f, 1.4f, 0.4f, 1.0f}},              // オレンジの火花
    {"HomingHit", "HomingHit (ホーミング着弾グリント)", {0.6f, 2.5f, 4.0f, 1.0f}}, // 明るいシアンブルー
    {"EnemyDeath", "EnemyDeath (大爆発)", {1.0f, 0.6f, 0.2f, 1.0f}},
    {"EnemyDeathSimple", "EnemyDeathSimple (中爆発)", {1.0f, 0.6f, 0.2f, 1.0f}},
    {"MuzzleRing", "MuzzleRing (急発進リング)", {1.0f, 1.0f, 1.0f, 1.0f}},
}};

// 着弾・撃破の演出の既定値。EffectType の並びと同じ（ファイルにある値で上書きする）
const std::array<EffectPresetConfig, static_cast<size_t>(EffectType::Count)> kDefaultEffectPresets = {{
    // HitSpark（通常弾の着弾）
    {{true, 12.0f, -20.0f, 0.25f}, {true, 16, 1.2f, -1.0f, 22.0f, 0.25f, 0.40f}, {true, 1, 0.2f, 50.0f, 0.20f}, false},
    // HomingHit（ホーミング弾の着弾）：0.2 秒残る十字のグリント・8 本の速い火花・0.16 秒で大きく広がるリング
    {{true, 32.0f, -10.0f, 0.20f}, {true, 8, 1.2f, -1.5f, 40.0f, 0.15f, 0.25f}, {true, 1, 0.50f, 90.0f, 0.16f}, false},
    // EnemyDeath（雑魚敵の撃破）
    {{true, 20.0f, -20.0f, 0.50f}, {true, 40, 0.8f, -1.0f, 30.0f, 0.40f, 0.60f}, {true, 1, 0.1f, 80.0f, 0.70f}, true},
    // EnemyDeathSimple（雑魚敵の撃破・中）
    {{true, 30.0f, -20.0f, 0.50f}, {true, 30, 2.5f, -1.0f, 20.0f, 0.40f, 0.60f}, {false, 0, 0.1f, 0.0f, 0.0f}, false},
    // MuzzleRing（急発進のリング 3 重）
    {{false, 0.0f, 0.0f, 0.0f}, {false, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}, {true, 3, 0.2f, 15.0f, 0.50f}, false},
}};
} // namespace

EffectManager *EffectManager::GetInstance() {
  static EffectManager instance;
  return &instance;
}

void EffectManager::Initialize() {
  LoadShockwaveConfig();
  LoadEffectsConfig();
  BigEnemyDeath::LoadConfig(deathConfig_);
  isDeathConfigDirty_ = false;

  activeShockwaves_.clear();
  submittedShockwaves_.clear();
  nextHitEffectIndex_ = 0;

  // 粒の入れ物（GPU バッファ）は最初の1回だけ作り、2回目以降は残っている粒を消す
  if (!hasCreatedParticleGroups_) {
    CreateParticleGroups();
    hasCreatedParticleGroups_ = true;
  } else {
    ClearParticleGroups();
  }

  LoadConfigFile(kParticleConfigPath, particleConfig);
  CreateEmitters();
}

void EffectManager::CreateEmitters() {
  // ボス：通常弾の予兆・攻撃時
  bossTelegraphNormalEmitter_ =
      CreateEmitter(bossTelegraphNormalParticleGroup_.get(), particleConfig.bossTelegraph);
  bossBurstEmitter_ = CreateEmitter(bossBurstParticleGroup_.get(), particleConfig.bossBurst);

  // 雑魚敵：着弾・死亡時（同時に出せる数だけ作る）
  for (int i = 0; i < kMaxHitEffects; ++i) {
    deathCoreEmitters_[i] = CreateEmitter(hitCoreParticleGroups_[i].get(), particleConfig.deathCore);
    deathFlareEmitters_[i] = CreateEmitter(hitFlareParticleGroups_[i].get(), particleConfig.deathFlare);
    deathRingEmitters_[i] = CreateEmitter(hitRingParticleGroups_[i].get(), particleConfig.deathRing);
    hitGlintEmitters_[i] = CreateEmitter(hitGlintParticleGroups_[i].get(), particleConfig.hitGlint);
  }
}

void EffectManager::CreateParticleGroups() {
  // ボス：通常弾の予兆・攻撃時
  bossTelegraphNormalParticleGroup_ =
      std::make_unique<Engine::BillboardParticleEmitter>();
  bossTelegraphNormalParticleGroup_->Initialize("resources/circle.png");
  bossTelegraphNormalParticleGroup_->SetIsRingMode(false);

  bossBurstParticleGroup_ = std::make_unique<Engine::BillboardParticleEmitter>();
  bossBurstParticleGroup_->Initialize("resources/circle.png");
  bossBurstParticleGroup_->SetIsRingMode(false);

  // 雑魚敵：撃破時のコア・フレア・リング、ホーミング命中時のグリント
  for (int i = 0; i < kMaxHitEffects; ++i) {
    hitCoreParticleGroups_[i] = std::make_unique<Engine::BillboardParticleEmitter>();
    hitCoreParticleGroups_[i]->Initialize("resources/circle.png");
    hitFlareParticleGroups_[i] = std::make_unique<Engine::BillboardParticleEmitter>();
    hitFlareParticleGroups_[i]->Initialize("resources/circle.png");
    hitRingParticleGroups_[i] = std::make_unique<Engine::BillboardParticleEmitter>();
    hitRingParticleGroups_[i]->Initialize("resources/circle.png");
    hitRingParticleGroups_[i]->SetIsRingMode(true);
    hitGlintParticleGroups_[i] = std::make_unique<Engine::BillboardParticleEmitter>();
    hitGlintParticleGroups_[i]->Initialize("resources/laser_hit_glint.png");
  }

  // 大物の死亡演出：層ごとに絵と混ぜ方を変える。炎の層は炎の描き方でまっすぐ立て、ほかは板の中で回す
  for (size_t i = 0; i < deathParticleGroups_.size(); ++i) {
    const DeathGroupSpec &spec = kDeathGroupSpecs[i];
    deathParticleGroups_[i] = std::make_unique<Engine::BillboardParticleEmitter>();
    deathParticleGroups_[i]->Initialize(spec.texture, spec.maxParticles);
    deathParticleGroups_[i]->SetBlendMode(spec.blendMode);
    deathParticleGroups_[i]->SetFireMode(spec.fireMode);
    deathParticleGroups_[i]->SetBillboardSpin(spec.fireMode == Engine::IParticleEmitter::FireMode::Off);
  }
}

void EffectManager::ClearParticleGroups() {
  bossTelegraphNormalParticleGroup_->ClearParticles();
  bossBurstParticleGroup_->ClearParticles();
  for (int i = 0; i < kMaxHitEffects; ++i) {
    hitCoreParticleGroups_[i]->ClearParticles();
    hitFlareParticleGroups_[i]->ClearParticles();
    hitRingParticleGroups_[i]->ClearParticles();
    hitGlintParticleGroups_[i]->ClearParticles();
  }
  for (auto &group : deathParticleGroups_) {
    group->ClearParticles();
  }
}

void EffectManager::Finalize() {
  bossTelegraphNormalEmitter_.reset();
  bossBurstEmitter_.reset();
  bossTelegraphNormalParticleGroup_.reset();
  bossBurstParticleGroup_.reset();
  for (int i = 0; i < kMaxHitEffects; ++i) {
    deathCoreEmitters_[i].reset();
    deathFlareEmitters_[i].reset();
    deathRingEmitters_[i].reset();
    hitGlintEmitters_[i].reset();
    hitCoreParticleGroups_[i].reset();
    hitFlareParticleGroups_[i].reset();
    hitRingParticleGroups_[i].reset();
    hitGlintParticleGroups_[i].reset();
  }
  for (auto &group : deathParticleGroups_) {
    group.reset();
  }
  hasCreatedParticleGroups_ = false;
}

void EffectManager::Update(const Engine::ICamera *camera) {
  if (!camera) {
    submittedShockwaves_.clear();
    return;
  }
  Engine::Matrix4x4 viewProj =
      Multiply(camera->GetViewMatrix(), camera->GetProjectionMatrix());

  auto postProcess = Engine::SceneManager::GetInstance()->GetCurrentScenePostProcess();
  if (!postProcess) {
    submittedShockwaves_.clear();
    return;
  }

  if (!activeShockwaves_.empty()) {
    // タイマー更新
    for (auto it = activeShockwaves_.begin(); it != activeShockwaves_.end();) {
      it->timer -= Engine::kFixedDeltaTime;
      if (it->timer <= 0.0f) {
        it = activeShockwaves_.erase(it);
      } else {
        ++it;
      }
    }
  }

  // 自分の輪（敵の撃破など）とこのフレームに渡された輪を合わせ、上限まで PostProcess に渡す
  std::vector<Engine::PostProcess::ShockwaveParams> shockwaveParams;
  for (const auto &sw : activeShockwaves_) {
    if (shockwaveParams.size() >= kMaxShockwaves_) {
      break;
    }
    const Engine::Vector2 center = WorldToScreenUV(sw.worldPos, viewProj);
    float t = sw.timer / shockwaveConfig_.duration;

    Engine::PostProcess::ShockwaveParams param;
    param.center[0] = center.x;
    param.center[1] = center.y;
    param.radius = (1.0f - t) * shockwaveConfig_.maxRadius;
    param.thickness = shockwaveConfig_.thickness;
    param.weight = t;
    param.distortion = shockwaveConfig_.distortion;

    shockwaveParams.push_back(param);
  }
  for (const auto &sw : submittedShockwaves_) {
    if (shockwaveParams.size() >= kMaxShockwaves_) {
      break;
    }
    const Engine::Vector2 center = WorldToScreenUV(sw.worldPos, viewProj);

    Engine::PostProcess::ShockwaveParams param;
    param.center[0] = center.x;
    param.center[1] = center.y;
    param.radius = sw.radius;
    param.thickness = sw.thickness;
    param.weight = sw.weight;
    param.distortion = sw.distortion;
    param.aberration = sw.aberration;

    shockwaveParams.push_back(param);
  }
  submittedShockwaves_.clear();
  postProcess->SetShockwaves(shockwaveParams);

  // パーティクルの更新
  for (int i = 0; i < kMaxHitEffects; ++i) {
    deathCoreEmitters_[i]->Update();
    deathFlareEmitters_[i]->Update();
    deathRingEmitters_[i]->Update();
    hitCoreParticleGroups_[i]->Update(camera->GetViewMatrix(),
                                      camera->GetProjectionMatrix());
    hitFlareParticleGroups_[i]->Update(camera->GetViewMatrix(),
                                       camera->GetProjectionMatrix());
    hitRingParticleGroups_[i]->Update(camera->GetViewMatrix(),
                                      camera->GetProjectionMatrix());
    hitGlintParticleGroups_[i]->Update(camera->GetViewMatrix(),
                                       camera->GetProjectionMatrix());
  }

  if (bossTelegraphNormalEmitter_) {
    bossTelegraphNormalEmitter_->Update();
    bossTelegraphNormalParticleGroup_->Update(camera->GetViewMatrix(),
                                              camera->GetProjectionMatrix());
  }

  if (bossBurstEmitter_) {
    bossBurstEmitter_->Update();
    bossBurstParticleGroup_->Update(camera->GetViewMatrix(),
                                    camera->GetProjectionMatrix());
  }

  // 層の力は、調整値をそのまま毎フレーム渡す。炎の層には模様の原点と流す時間、火花の層には線の長さと太さも渡す
  deathFireTime_ += kDeathFrameTime;
  if (auto &sparks = deathParticleGroups_[static_cast<size_t>(BigEnemyDeath::Layer::Spark)]) {
    sparks->SetVelocityStreak(deathConfig_.sparkStreakSeconds, deathConfig_.sparkStreakWidthRate);
  }
  for (size_t i = 0; i < deathParticleGroups_.size(); ++i) {
    const BigEnemyDeath::LayerConfig &layer = deathConfig_.layers[i];
    if (kDeathGroupSpecs[i].fireMode != Engine::IParticleEmitter::FireMode::Off) {
      deathParticleGroups_[i]->SetFireNoise(deathFireOrigin_, deathFireTime_);
    }
    deathParticleGroups_[i]->SetGravity(layer.gravity);
    deathParticleGroups_[i]->SetWind(layer.wind);
    deathParticleGroups_[i]->SetDrag(layer.drag);
    deathParticleGroups_[i]->Update(camera->GetViewMatrix(), camera->GetProjectionMatrix());
  }
}

void EffectManager::Draw() {
  for (int i = 0; i < kMaxHitEffects; ++i) {
    hitCoreParticleGroups_[i]->Draw();
    hitFlareParticleGroups_[i]->Draw();
    hitRingParticleGroups_[i]->Draw();
    hitGlintParticleGroups_[i]->Draw();
  }

  if (bossTelegraphNormalParticleGroup_) {
    bossTelegraphNormalParticleGroup_->Draw();
  }

  if (bossBurstParticleGroup_) {
    bossBurstParticleGroup_->Draw();
  }

  // 死亡演出の粒は、半透明の層（黒煙）を先に、足し算の層（燃え続ける炎 → 炎 → 火花 → 閃光）をあとに描く
  for (BigEnemyDeath::Layer layer :
       {BigEnemyDeath::Layer::Smoke, BigEnemyDeath::Layer::Flame,
        BigEnemyDeath::Layer::Fire, BigEnemyDeath::Layer::Spark, BigEnemyDeath::Layer::Flash}) {
    if (auto &group = deathParticleGroups_[static_cast<size_t>(layer)]) {
      group->Draw();
    }
  }
}

void EffectManager::PlayBossTelegraphEffect(const Engine::Vector3 &center,
                                            const Engine::Vector3 &targetPos,
                                            float chargeRatio,
                                            BossAttackPattern attackPattern) {
  auto postProcess = Engine::SceneManager::GetInstance()->GetCurrentScenePostProcess();

  if (attackPattern == BossAttackPattern::Barrage) {
    // 通常弾予兆
    if (bossTelegraphNormalEmitter_) {
      bossTelegraphNormalEmitter_->SetCenter(center);

      // 発射直前に発生を止め、粒子がすべて中心に吸い込まれるタメを作る
      const float emitUntil = particleConfig.telegraphEmitUntil;
      if (chargeRatio <= emitUntil) {
        // チャージ進行度に応じて1フレームあたりの発生数を増やす
        int emitCount = particleConfig.telegraphBaseCount +
                        (int)(particleConfig.telegraphAddCount * (chargeRatio / emitUntil));
        bossTelegraphNormalEmitter_->SetCount(emitCount);
        bossTelegraphNormalEmitter_->Emit();
      }
    }
  }
}

void EffectManager::PlayBossBurstEffect(const Engine::Vector3 &center) {
  if (bossBurstEmitter_) {
    bossBurstEmitter_->SetCenter(center);
    bossBurstEmitter_->Emit();
  }
  // 画面の歪み（ショックウェーブ）も同時に発生させて衝撃を表現
  PlayShockwave(center);
}

void EffectManager::PlayEffect(EffectType type, const Engine::Vector3 &worldPos,
                                const Engine::Vector4 &color, float scaleMultiplier) {
  size_t typeIndex = static_cast<size_t>(type);
  if (typeIndex >= static_cast<size_t>(EffectType::Count)) {
    return;
  }

  const auto &preset = effectConfigs_[typeIndex];

  // 画面の空間歪みショックウェーブ
  if (preset.enableShockwave) {
    PlayShockwave(worldPos);
  }

  // 1. コア閃光（HomingHitの場合は鋭い十字グリント、その他は円形コア）
  if (preset.core.enable) {
    int i = nextHitEffectIndex_;
    float finalScale = preset.core.scale * scaleMultiplier;
    Engine::ParticleEmitter *emitter = (type == EffectType::HomingHit)
                                   ? hitGlintEmitters_[i].get()
                                   : deathCoreEmitters_[i].get();
    emitter->SetBaseScale({finalScale, finalScale, finalScale});
    emitter->SetScaleVelocity({preset.core.scaleVelocity * scaleMultiplier,
                               preset.core.scaleVelocity * scaleMultiplier,
                               preset.core.scaleVelocity * scaleMultiplier});
    emitter->SetLifeRange(preset.core.life, preset.core.life);
    emitter->SetCenter(worldPos);
    emitter->Emit(color);

    nextHitEffectIndex_ = (nextHitEffectIndex_ + 1) % kMaxHitEffects;
  }

  // 2. 散乱火花パーティクル
  if (preset.flare.enable && preset.flare.count > 0) {
    int i = nextHitEffectIndex_;
    float flareScale = preset.flare.scale * scaleMultiplier;
    deathFlareEmitters_[i]->SetBaseScale({flareScale, flareScale, flareScale});
    deathFlareEmitters_[i]->SetScaleVelocity({preset.flare.scaleVelocity,
                                              preset.flare.scaleVelocity,
                                              preset.flare.scaleVelocity});
    deathFlareEmitters_[i]->SetCount(preset.flare.count);
    deathFlareEmitters_[i]->SetLifeRange(preset.flare.lifeMin, preset.flare.lifeMax);
    deathFlareEmitters_[i]->SetBaseVelocity({0.0f, 0.0f, 0.0f});
    deathFlareEmitters_[i]->SetVelocityRandom({preset.flare.speed,
                                               preset.flare.speed,
                                               preset.flare.speed});
    deathFlareEmitters_[i]->SetCenter(worldPos);

    // 火花は少し高輝度に発光
    const float flareBrightness = particleConfig.flareBrightness;
    Engine::Vector4 flareColor = {color.x * flareBrightness, color.y * flareBrightness, color.z * flareBrightness, color.w};
    deathFlareEmitters_[i]->Emit(flareColor);

    nextHitEffectIndex_ = (nextHitEffectIndex_ + 1) % kMaxHitEffects;
  }

  // 3. 衝撃波リング
  if (preset.ring.enable && preset.ring.count > 0) {
    for (int j = 0; j < preset.ring.count; ++j) {
      int i = nextHitEffectIndex_;
      float startScale = (preset.ring.startScale + j * particleConfig.ringScaleStep) * scaleMultiplier;
      float expandSpeed = (preset.ring.expandSpeed - j * particleConfig.ringSpeedStep) * scaleMultiplier;

      deathRingEmitters_[i]->SetBaseScale({startScale, startScale, startScale});
      deathRingEmitters_[i]->SetScaleVelocity({expandSpeed, expandSpeed, expandSpeed});
      deathRingEmitters_[i]->SetLifeRange(preset.ring.life, preset.ring.life);
      deathRingEmitters_[i]->SetCenter(worldPos);

      const float ringBrightness = particleConfig.ringBrightness;
      Engine::Vector4 ringColor = {color.x * ringBrightness, color.y * ringBrightness, color.z * ringBrightness, color.w};
      deathRingEmitters_[i]->Emit(ringColor);

      nextHitEffectIndex_ = (nextHitEffectIndex_ + 1) % kMaxHitEffects;
    }
  }
}

void EffectManager::PlayShockwave(const Engine::Vector3 &worldPos) {
  if (activeShockwaves_.size() < kMaxShockwaves_) {
    activeShockwaves_.push_back({shockwaveConfig_.duration, worldPos});
  }
}

void EffectManager::SubmitShockwave(const Engine::Vector3 &worldPos, float radius,
                                    float thickness, float distortion,
                                    float weight, float aberration) {
  submittedShockwaves_.push_back(
      {worldPos, radius, thickness, distortion, weight, aberration});
}

Engine::Vector2 EffectManager::WorldToScreenUV(const Engine::Vector3 &worldPos,
                                       const Engine::Matrix4x4 &viewProj) {
  float w = worldPos.x * viewProj.m[0][3] + worldPos.y * viewProj.m[1][3] +
            worldPos.z * viewProj.m[2][3] + viewProj.m[3][3];
  // カメラの後ろ（w が 0 以下）のときは 0 除算を避ける
  if (w <= 0.0f)
    w = kFallbackClipW;

  const float ndcX = (worldPos.x * viewProj.m[0][0] +
                      worldPos.y * viewProj.m[1][0] +
                      worldPos.z * viewProj.m[2][0] + viewProj.m[3][0]) /
                     w;
  const float ndcY = (worldPos.x * viewProj.m[0][1] +
                      worldPos.y * viewProj.m[1][1] +
                      worldPos.z * viewProj.m[2][1] + viewProj.m[3][1]) /
                     w;

  // NDC（-1〜1、上が +）を UV（0〜1、下が +）へ
  return {(ndcX + 1.0f) * 0.5f, (1.0f - ndcY) * 0.5f};
}

Engine::Vector2 EffectManager::WorldToScreenUV(const Engine::Vector3 &worldPos,
                                       const Engine::ICamera *camera) {
  return WorldToScreenUV(
      worldPos,
      Multiply(camera->GetViewMatrix(), camera->GetProjectionMatrix()));
}

void EffectManager::DrawEditorUI(RailCamera *railCamera) {
#ifdef USE_IMGUI
  ImGui::Text("Effect Master Settings");
  ImGui::Separator();

  // Shockwave 設定保存
  if (isShockwaveConfigDirty_ || isEffectsConfigDirty_ || isDeathConfigDirty_) {
    ImGui::PushStyleColor(ImGuiCol_Button, kDirtyButtonColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kDirtyButtonHoveredColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kDirtyButtonActiveColor);
  }

  std::string saveButtonText = (isShockwaveConfigDirty_ || isEffectsConfigDirty_ || isDeathConfigDirty_)
                                   ? (const char *)u8"[* 未保存] Save All Configs"
                                   : (const char *)u8"Save All Configs";
  if (ImGui::Button(saveButtonText.c_str(),
                    ImVec2(ImGui::GetContentRegionAvail().x, kWideButtonHeight))) {
    if (isShockwaveConfigDirty_) {
      SaveShockwaveConfig();
    }
    if (isEffectsConfigDirty_) {
      SaveEffectsConfig();
    }
    if (isDeathConfigDirty_) {
      BigEnemyDeath::SaveConfig(deathConfig_);
      isDeathConfigDirty_ = false;
    }
  }

  if (isShockwaveConfigDirty_ || isEffectsConfigDirty_ || isDeathConfigDirty_) {
    ImGui::PopStyleColor(kDirtyButtonColorCount);
  }

  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_Button, kTestPlayButtonColor);
  if (ImGui::Button((const char *)u8"▶ Test Play Selected Effect",
                    ImVec2(ImGui::GetContentRegionAvail().x, kWideButtonHeight))) {
    if (railCamera) {
      const Engine::ICamera::WorldAxes cameraAxes = railCamera->GetWorldAxes();
      Engine::Vector3 testPos = cameraAxes.position + cameraAxes.forward * kTestPlayDistance;

      PlayEffect(static_cast<EffectType>(selectedEffectIndex_), testPos,
                 kEffectTypeInfos[selectedEffectIndex_].testColor);
    }
  }
  ImGui::PopStyleColor();

  ImGui::Spacing();

  // エフェクト選択
  std::array<const char *, static_cast<size_t>(EffectType::Count)> effectNames{};
  for (size_t i = 0; i < kEffectTypeInfos.size(); ++i) {
    effectNames[i] = kEffectTypeInfos[i].label;
  }
  ImGui::Combo((const char *)u8"対象エフェクト", &selectedEffectIndex_, effectNames.data(),
               static_cast<int>(effectNames.size()));

  if (selectedEffectIndex_ >= 0 && selectedEffectIndex_ < static_cast<int>(EffectType::Count)) {
    auto &preset = effectConfigs_[selectedEffectIndex_];

    bool changed = false;
    changed |= ImGui::Checkbox((const char *)u8"空間歪みショックウェーブ発生", &preset.enableShockwave);

    if (ImGui::TreeNode((const char *)u8"コア閃光 (Core Flash)")) {
      changed |= ImGui::Checkbox((const char *)u8"有効 (Core Enable)", &preset.core.enable);
      changed |= ImGui::DragFloat((const char *)u8"初期スケール (Scale)", &preset.core.scale, 0.1f, 0.1f, 50.0f);
      changed |= ImGui::DragFloat((const char *)u8"スケール変化速度 (Scale Vel)", &preset.core.scaleVelocity, 0.5f, -100.0f, 100.0f);
      changed |= ImGui::DragFloat((const char *)u8"寿命 (Life)", &preset.core.life, 0.01f, 0.02f, 2.0f);
      ImGui::TreePop();
    }

    if (ImGui::TreeNode((const char *)u8"散乱火花 (Flare Sparks)")) {
      changed |= ImGui::Checkbox((const char *)u8"有効 (Flare Enable)", &preset.flare.enable);
      changed |= ImGui::SliderInt((const char *)u8"発生粒数 (Count)", &preset.flare.count, 0, 80);
      changed |= ImGui::DragFloat((const char *)u8"粒サイズ (Scale)", &preset.flare.scale, 0.02f, 0.05f, 10.0f);
      changed |= ImGui::DragFloat((const char *)u8"飛散初速 (Speed)", &preset.flare.speed, 0.5f, 1.0f, 100.0f);
      changed |= ImGui::DragFloat((const char *)u8"最小寿命 (LifeMin)", &preset.flare.lifeMin, 0.01f, 0.02f, 2.0f);
      changed |= ImGui::DragFloat((const char *)u8"最大寿命 (LifeMax)", &preset.flare.lifeMax, 0.01f, 0.02f, 2.0f);
      ImGui::TreePop();
    }

    if (ImGui::TreeNode((const char *)u8"衝撃波リング (Shock Ring)")) {
      changed |= ImGui::Checkbox((const char *)u8"有効 (Ring Enable)", &preset.ring.enable);
      changed |= ImGui::SliderInt((const char *)u8"重なり枚数 (Count)", &preset.ring.count, 0, 5);
      changed |= ImGui::DragFloat((const char *)u8"初期半径 (Start Scale)", &preset.ring.startScale, 0.02f, 0.05f, 5.0f);
      changed |= ImGui::DragFloat((const char *)u8"拡散速度 (Expand Speed)", &preset.ring.expandSpeed, 0.5f, 1.0f, 200.0f);
      changed |= ImGui::DragFloat((const char *)u8"寿命 (Life)", &preset.ring.life, 0.01f, 0.02f, 2.0f);
      ImGui::TreePop();
    }

    if (changed) {
      isEffectsConfigDirty_ = true;
    }
  }

  ImGui::Separator();
  if (ImGui::TreeNode((const char *)u8"ショックウェーブ全体設定 (Shockwave Master)")) {
    bool changed = false;
    changed |= ImGui::DragFloat((const char *)u8"再生時間 (Duration)",
                                &shockwaveConfig_.duration, 0.01f, 0.1f, 5.0f);
    changed |= ImGui::DragFloat((const char *)u8"最大半径 (Max Radius)",
                                &shockwaveConfig_.maxRadius, 0.01f, 0.1f, 5.0f);
    changed |= ImGui::DragFloat((const char *)u8"歪みの強さ (Distortion)",
                                &shockwaveConfig_.distortion, 0.001f, 0.0f, 0.5f);
    changed |= ImGui::DragFloat((const char *)u8"波の太さ (Thickness)",
                                &shockwaveConfig_.thickness, 0.001f, 0.0f, 1.0f);

    if (changed) {
      isShockwaveConfigDirty_ = true;
    }
    ImGui::TreePop();
  }

  ImGui::Separator();
  if (ImGui::TreeNode((const char *)u8"粒の出し方 (Particle Config)")) {
    DrawConfigImGui(kParticleConfigPath, particleConfig);
    // 値はエミッターを作るときに入るので、作り直して今の値を当てる
    if (ImGui::Button((const char *)u8"今の値でエミッターを作り直す")) {
      CreateEmitters();
    }
    ImGui::TreePop();
  }

  ImGui::Separator();
  if (ImGui::TreeNode((const char *)u8"大物の死亡演出 (Big Enemy Death)")) {
    if (BigEnemyDeath::DrawConfigUI(deathConfig_)) {
      isDeathConfigDirty_ = true;
    }
    ImGui::TreePop();
  }
#endif
}

void EffectManager::SaveShockwaveConfig() {
  nlohmann::json root;
  root["duration"] = shockwaveConfig_.duration;
  root["maxRadius"] = shockwaveConfig_.maxRadius;
  root["distortion"] = shockwaveConfig_.distortion;
  root["thickness"] = shockwaveConfig_.thickness;

  if (SaveJsonFile("resources/config/ShockwaveConfig.json", root)) {
    isShockwaveConfigDirty_ = false;
  }
}

void EffectManager::LoadShockwaveConfig() {
  std::ifstream file("resources/config/ShockwaveConfig.json");
  if (file.is_open()) {
    nlohmann::json root;
    try {
      file >> root;
      if (root.contains("duration"))
        shockwaveConfig_.duration = root["duration"];
      if (root.contains("maxRadius"))
        shockwaveConfig_.maxRadius = root["maxRadius"];
      if (root.contains("distortion"))
        shockwaveConfig_.distortion = root["distortion"];
      if (root.contains("thickness"))
        shockwaveConfig_.thickness = root["thickness"];
    } catch (...) {
      // Parse error, keep defaults
    }
  }
  isShockwaveConfigDirty_ = false;
}

void EffectManager::SaveEffectsConfig() {
  nlohmann::json root;

  for (size_t i = 0; i < static_cast<size_t>(EffectType::Count); ++i) {
    const auto &preset = effectConfigs_[i];
    nlohmann::json item;

    item["enableShockwave"] = preset.enableShockwave;

    item["core"]["enable"] = preset.core.enable;
    item["core"]["scale"] = preset.core.scale;
    item["core"]["scaleVelocity"] = preset.core.scaleVelocity;
    item["core"]["life"] = preset.core.life;

    item["flare"]["enable"] = preset.flare.enable;
    item["flare"]["count"] = preset.flare.count;
    item["flare"]["scale"] = preset.flare.scale;
    item["flare"]["scaleVelocity"] = preset.flare.scaleVelocity;
    item["flare"]["speed"] = preset.flare.speed;
    item["flare"]["lifeMin"] = preset.flare.lifeMin;
    item["flare"]["lifeMax"] = preset.flare.lifeMax;

    item["ring"]["enable"] = preset.ring.enable;
    item["ring"]["count"] = preset.ring.count;
    item["ring"]["startScale"] = preset.ring.startScale;
    item["ring"]["expandSpeed"] = preset.ring.expandSpeed;
    item["ring"]["life"] = preset.ring.life;

    root[kEffectTypeInfos[i].key] = item;
  }

  if (SaveJsonFile("resources/config/EffectsConfig.json", root)) {
    isEffectsConfigDirty_ = false;
  }
}

void EffectManager::LoadEffectsConfig() {
  // 既定値を入れてから、ファイルにある値で上書きする
  effectConfigs_ = kDefaultEffectPresets;

  // ファイルから上書きロード
  std::ifstream file("resources/config/EffectsConfig.json");
  if (file.is_open()) {
    nlohmann::json root;
    try {
      file >> root;

      for (size_t i = 0; i < static_cast<size_t>(EffectType::Count); ++i) {
        const char *key = kEffectTypeInfos[i].key;
        if (root.contains(key)) {
          auto &preset = effectConfigs_[i];
          const auto &item = root[key];

          if (item.contains("enableShockwave"))
            preset.enableShockwave = item["enableShockwave"];

          if (item.contains("core")) {
            const auto &c = item["core"];
            if (c.contains("enable")) preset.core.enable = c["enable"];
            if (c.contains("scale")) preset.core.scale = c["scale"];
            if (c.contains("scaleVelocity")) preset.core.scaleVelocity = c["scaleVelocity"];
            if (c.contains("life")) preset.core.life = c["life"];
          }

          if (item.contains("flare")) {
            const auto &f = item["flare"];
            if (f.contains("enable")) preset.flare.enable = f["enable"];
            if (f.contains("count")) preset.flare.count = f["count"];
            if (f.contains("scale")) preset.flare.scale = f["scale"];
            if (f.contains("scaleVelocity")) preset.flare.scaleVelocity = f["scaleVelocity"];
            if (f.contains("speed")) preset.flare.speed = f["speed"];
            if (f.contains("lifeMin")) preset.flare.lifeMin = f["lifeMin"];
            if (f.contains("lifeMax")) preset.flare.lifeMax = f["lifeMax"];
          }

          if (item.contains("ring")) {
            const auto &r = item["ring"];
            if (r.contains("enable")) preset.ring.enable = r["enable"];
            if (r.contains("count")) preset.ring.count = r["count"];
            if (r.contains("startScale")) preset.ring.startScale = r["startScale"];
            if (r.contains("expandSpeed")) preset.ring.expandSpeed = r["expandSpeed"];
            if (r.contains("life")) preset.ring.life = r["life"];
          }
        }
      }
    } catch (...) {
      // JSONパースエラー時はデフォルト設定を維持
    }
  }
  isEffectsConfigDirty_ = false;
}
