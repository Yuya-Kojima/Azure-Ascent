#include "Actor/Boss.h"
#include "Core/WindowSystem.h"
#include "Audio/SoundManager.h"
#include "Actor/BossBit.h"
#include "Actor/BossConfig.h"
#include "Actor/BossCore.h"
#include "Actor/BossWeakPoint.h"
#include "Actor/EnemyBullet.h"
#include "Actor/IClearedByBoss.h"
#include "Actor/Player.h"
#include "Framework/ActorManager.h" 
#include "Camera/ICamera.h"
#include "Camera/RailCamera.h"
#include "Collision/CollisionConfig.h"
#include "Collision/CollisionManager.h"
#include "Collision/SphereCollider.h"
#include "Debug/Logger.h"
#include "Effect/EffectManager.h"
#include "Framework/ActorManager.h"
#include "Framework/GameManager.h"
#include "Framework/PrefabManager.h"
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include "Render/Texture/TextureManager.h"
#include "Math/Vector2.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <optional>
#include <cmath>
#include <numbers>
#include <string>

namespace {
// 攻撃の前に移る先の基準
enum class MoveBase {
  Camera, // カメラの位置
  Spawn,  // ボスが出てくる位置（カメラの位置から GetSpawnOffset だけずらした所）
};

// 攻撃 1 つぶんの、攻撃の前の動き
struct AttackMove {
  BossAttackPattern pattern; // 攻撃の種類
  MoveBase base;             // 移る先の基準
  Engine::Vector3 offset;            // 基準からのずれ（カメラの右・上・前の向きで）
  Engine::Vector2 jitter;            // 移る先をワールドの X・Y にばらつかせる幅
  float telegraphSeconds;    // 予兆の秒数（突進の予兆は UpdateDashTelegraph が決めるので使わない）
};

// 第 1 形態の攻撃の前の動き（突進は移らずに突進の予兆へ進む）
std::array<AttackMove, 2> Phase1Moves(const BossConfig &config) {
  return {{
      {BossAttackPattern::Barrage, MoveBase::Camera, config.phase1BarrageOffset, config.phase1BarrageJitter,
       config.phase1BarrageTelegraphSeconds}, // 通常弾：手前へ
      {BossAttackPattern::Missile, MoveBase::Camera, config.phase1MissileOffset, config.phase1MissileJitter,
       config.phase1MissileTelegraphSeconds}, // ミサイル：奥へ
  }};
}

// 第 2 形態の攻撃の前の動き
std::array<AttackMove, 2> Phase2Moves(const BossConfig &config) {
  return {{
      {BossAttackPattern::Missile, MoveBase::Camera, config.phase2MissileOffset, config.phase2MissileJitter,
       config.phase2MissileTelegraphSeconds},                                                       // ミサイル：奥へ
      {BossAttackPattern::Dash, MoveBase::Spawn, {0.0f, 0.0f, 0.0f}, config.phase2DashJitter, 0.0f}, // 突進：出てくる位置へ
  }};
}

// 各形態でいつも選ぶ攻撃（突進は待ちが明けたときだけ足す）
constexpr std::array<BossAttackPattern, 2> kPhase1Candidates = {BossAttackPattern::Barrage, BossAttackPattern::Missile};
constexpr std::array<BossAttackPattern, 1> kPhase2Candidates = {BossAttackPattern::Missile};

// コア・装甲・的の配置数（上下左右の 4 箇所）
constexpr int kPartSlotCount = 4;
// 照準レティクルの枠を構成する棒の本数（上下左右）
constexpr int kReticleBarCount = 4;
// 照準中央ドットのスプライト番号（外枠 4 本 + 内枠 4 本の次）
constexpr int kReticleCenterDotIndex = 8;

// 移るときの曲線の引っ張り点 2 つ（カメラの位置から、カメラの右・上・前の向きで）
struct FlightCurve {
  Engine::Vector3 startPull; // 動き出す側の引っ張り点
  Engine::Vector3 endPull;   // 着く側の引っ張り点
};

// 移るときの曲線の表（ここから 1 つをランダムに選ぶ）
std::array<FlightCurve, 3> FlightCurves(const BossConfig &config) {
  return {{
      {config.curveLeftStart, config.curveLeftEnd},   // 左から大きく回り込む
      {config.curveUpStart, config.curveUpEnd},       // 上空へ大きく膨らむ
      {config.curveRightStart, config.curveRightEnd}, // 右から大きく回り込む
  }};
}

// スプライトの UV を動かさないときの変形
const Engine::Transform kIdentityUv = {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};

// 表から攻撃の種類の行を探す（表にない種類を渡したら止める）
template <size_t N>
AttackMove GetAttackMove(const std::array<AttackMove, N> &moves, BossAttackPattern pattern) {
  auto it = std::find_if(moves.begin(), moves.end(),
                         [pattern](const AttackMove &move) { return move.pattern == pattern; });
  assert(it != moves.end());
  return *it;
}

// カメラの右・上・前の向きで書いたずれを、origin からのワールドの位置に直す
Engine::Vector3 ToCameraWorld(const RailCamera &camera, const Engine::Vector3 &origin, const Engine::Vector3 &local) {
  return origin + camera.GetRailRight() * local.x + camera.GetRailUp() * local.y +
         camera.GetRailForward() * local.z;
}

// カメラの右・上・前の向きで書いたずれを、カメラの位置からのワールドの位置に直す
Engine::Vector3 FromCameraRail(const RailCamera &camera, const Engine::Vector3 &local) {
  return ToCameraWorld(camera, camera.GetRailPosition(), local);
}

// x・y・z をそれぞれ -amplitude〜amplitude でばらつかせたずれ
Engine::Vector3 RandomJitter(float amplitude) {
  return {Engine::RandomFloat(-amplitude, amplitude), Engine::RandomFloat(-amplitude, amplitude),
          Engine::RandomFloat(-amplitude, amplitude)};
}

// 向き dir を水平にならした、右の向き（長さは dir の水平の長さのまま）
Engine::Vector3 HorizontalRight(const Engine::Vector3 &dir) { return {dir.z, 0.0f, -dir.x}; }

// 向き dir を水平にならした、後ろの向き（長さ 1）
Engine::Vector3 HorizontalBackward(const Engine::Vector3 &dir) { return Engine::Normalize({-dir.x, 0.0f, -dir.z}); }

// 部品の見た目を作る（モデル・大きさ・色）
std::unique_ptr<Engine::Object3d> CreatePartModel(const std::string &modelName, const Engine::Vector3 &scale,
                                          const Engine::Vector4 &color) {
  auto model = std::make_unique<Engine::Object3d>();
  model->Initialize(PrefabManager::GetInstance()->GetObject3dRenderer());
  model->SetModel(modelName);
  model->SetScale(scale);
  model->SetColor(color);
  return model;
}

// ボスの形態変化・撃破で消される物すべてに notify で知らせ、一覧から消す
void ClearActorsClearedByBoss(const std::function<void(IClearedByBoss &)> &notify) {
  Engine::ActorManager::GetInstance()->ClearActorsIf([&notify](Engine::BaseActor *actor) {
    auto *cleared = dynamic_cast<IClearedByBoss *>(actor);
    if (!cleared) {
      return false;
    }
    notify(*cleared);
    return true;
  });
}

// 攻撃の前に移る先を、表の行から決める
Engine::Vector3 CalcMoveTarget(const AttackMove &move, const RailCamera &camera, const Engine::Vector3 &spawnOffset) {
  Engine::Vector3 base = camera.GetRailPosition();
  if (move.base == MoveBase::Spawn) {
    base = ToCameraWorld(camera, base, spawnOffset);
  }
  Engine::Vector3 target = ToCameraWorld(camera, base, move.offset);
  target.x += Engine::RandomFloat(-0.5f, 0.5f) * move.jitter.x;
  target.y += Engine::RandomFloat(-0.5f, 0.5f) * move.jitter.y;
  return target;
}
} // namespace

//=======================
// 動き
//=======================

/// <summary>
/// 動きの基底クラス。毎フレームの動きと次の動きを決め、ボスの今の様子に答える
/// </summary>
class Boss::ActionState {
public:
  explicit ActionState(Boss &boss) : boss_(boss) {}
  virtual ~ActionState() = default;

  /// <summary>
  /// この動きに入ったときの準備
  /// </summary>
  virtual void Enter() {}

  /// <summary>
  /// 毎フレームの更新。次の動きへ移るなら、その動きを返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<ActionState> Update() { return nullptr; }

  /// <summary>
  /// 突進の的を全部壊された。次の動きへ移るなら、その動きを返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<ActionState> OnAllWeakPointsDestroyed() { return nullptr; }

  /// <summary>
  /// 形態の動きより先に進めるか（突進の一連は、形態に関わらず最後まで進める）
  /// </summary>
  virtual bool OverridesPhase() const { return false; }

  /// <summary>
  /// 突進中（予兆を含む）か
  /// </summary>
  virtual bool IsDashing() const { return false; }

  /// <summary>
  /// 予兆の体の色（予兆でなければなし）
  /// </summary>
  virtual std::optional<Engine::Vector4> GetWarningColor() const { return std::nullopt; }

  /// <summary>
  /// 突進の警告の帯を出すか
  /// </summary>
  virtual bool ShowsDangerWarning() const { return false; }

  /// <summary>
  /// ミサイルの照準を自機に出すか
  /// </summary>
  virtual bool ShowsMissileReticle() const { return false; }

protected:
  Boss &GetBoss() const { return boss_; }

private:
  Boss &boss_;
};

/// <summary>
/// 何もしない（形態変化・撃破の間など、形態が動きを決めている間）
/// </summary>
class Boss::IdleAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
};

/// <summary>
/// 第 1 形態の登場。カメラの前の基準の位置に置いたら滞空へ
/// </summary>
class Boss::Phase1EnterAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 第 1 形態の滞空。曲線に沿って移り終えたら予兆へ
/// </summary>
class Boss::Phase1HoverAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 第 1 形態の予兆。震えて溜め終えたら攻撃へ
/// </summary>
class Boss::Phase1TelegraphAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
  std::optional<Engine::Vector4> GetWarningColor() const override { return GetBoss().GetConfig().telegraphColor; }
  bool ShowsMissileReticle() const override;
};

/// <summary>
/// 第 1 形態の攻撃。扇状の弾かミサイルを撃ったらクールダウンへ
/// </summary>
class Boss::Phase1AttackAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 第 1 形態のクールダウン。次の攻撃を選び、突進なら突進の予兆へ、ほかは滞空へ
/// </summary>
class Boss::Phase1CooldownAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 第 2 形態の滞空。高速に移り終えたら、選んだ攻撃の予兆へ
/// </summary>
class Boss::Phase2HoverAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 第 2 形態の予兆（いつもミサイル）。激しく震えて溜め終えたら攻撃へ
/// </summary>
class Boss::Phase2TelegraphAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
  std::optional<Engine::Vector4> GetWarningColor() const override { return GetBoss().GetConfig().telegraphColor; }
  bool ShowsMissileReticle() const override { return true; }
};

/// <summary>
/// 第 2 形態の攻撃。ミサイルを円形に出したらクールダウンへ
/// </summary>
class Boss::Phase2AttackAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 第 2 形態のクールダウン。次の攻撃を選んで、その攻撃の位置へ滞空する
/// </summary>
class Boss::Phase2CooldownAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
};

/// <summary>
/// 突進の予兆。装甲を広げて的を出し、奥へ下がって震え、溜め終えたら突進へ。的を全部壊されたらダウンへ
/// </summary>
class Boss::DashTelegraphAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
  std::unique_ptr<ActionState> OnAllWeakPointsDestroyed() override;
  bool OverridesPhase() const override { return true; }
  bool IsDashing() const override { return true; }
  std::optional<Engine::Vector4> GetWarningColor() const override { return GetBoss().GetConfig().dashTelegraphColor; }
  bool ShowsDangerWarning() const override { return true; }
};

/// <summary>
/// 突進。画面を通り抜けたら突進のあとへ。的を全部壊されたらダウンへ
/// </summary>
class Boss::DashAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
  std::unique_ptr<ActionState> OnAllWeakPointsDestroyed() override;
  bool OverridesPhase() const override { return true; }
  bool IsDashing() const override { return true; }
};

/// <summary>
/// ダウン（カウンター成功）。弾き飛ばされて戻ったら、今の形態のクールダウンへ
/// </summary>
class Boss::StaggerAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  void Enter() override { GetBoss().BeginStagger(); }
  std::unique_ptr<ActionState> Update() override;
  bool OverridesPhase() const override { return true; }
};

/// <summary>
/// 突進のあと。隙を晒し終えたら、今の形態のクールダウンへ
/// </summary>
class Boss::DashCooldownAction : public Boss::ActionState {
public:
  using ActionState::ActionState;
  std::unique_ptr<ActionState> Update() override;
  bool OverridesPhase() const override { return true; }
};

//=======================
// 形態
//=======================

/// <summary>
/// 形態の基底クラス。突進以外の毎フレームの動きと次の形態を決め、ボスの今の様子に答える
/// </summary>
class Boss::PhaseState {
public:
  explicit PhaseState(Boss &boss) : boss_(boss) {}
  virtual ~PhaseState() = default;

  /// <summary>
  /// この形態に入ったときの準備
  /// </summary>
  virtual void Enter() {}

  /// <summary>
  /// 突進以外の毎フレームの動き。次の形態へ移るなら、その形態を返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<PhaseState> Update() { return nullptr; }

  /// <summary>
  /// ダメージを受けた。次の形態へ移るなら、その形態を返す（このままなら nullptr）。HP がなくなったら撃破の間へ
  /// </summary>
  virtual std::unique_ptr<PhaseState> OnDamaged();

  /// <summary>
  /// 撃破の見た目を外から進め終えた。次の形態へ移るなら、その形態を返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<PhaseState> OnDyingFinished() { return nullptr; }

  /// <summary>
  /// ダメージを受け付けるか
  /// </summary>
  virtual bool AcceptsDamage() const { return false; }

  /// <summary>
  /// 突進が終わったあとに入る、この形態のクールダウンの動き
  /// </summary>
  virtual std::unique_ptr<ActionState> CreateCooldown() {
    return std::make_unique<IdleAction>(GetBoss());
  }

  /// <summary>
  /// 体の色を、撃破の間の色にするか
  /// </summary>
  virtual bool UsesDyingColor() const { return false; }

  /// <summary>
  /// 形態変化中か
  /// </summary>
  virtual bool IsTransitioning() const { return false; }

  /// <summary>
  /// 撃破の間か、撃破済みか
  /// </summary>
  virtual bool IsDyingOrDefeated() const { return false; }

protected:
  Boss &GetBoss() const { return boss_; }

private:
  Boss &boss_;
};

/// <summary>
/// 撃破済み。入ったときに倒されたことを知らせて消える
/// </summary>
class Boss::DefeatedState : public Boss::PhaseState {
public:
  using PhaseState::PhaseState;
  void Enter() override { GetBoss().EnterDefeated(); }
  bool IsDyingOrDefeated() const override { return true; }
};

/// <summary>
/// 撃破の間。撃破の見た目を外から進め終えたら（クリア演出の外で倒れたときはすぐに）撃破済みへ
/// </summary>
class Boss::DyingState : public Boss::PhaseState {
public:
  using PhaseState::PhaseState;

  void Enter() override { GetBoss().EnterDying(); }

  std::unique_ptr<PhaseState> Update() override {
    if (GetBoss().UpdateDying()) {
      return std::make_unique<DefeatedState>(GetBoss());
    }
    return nullptr;
  }

  std::unique_ptr<PhaseState> OnDyingFinished() override {
    return std::make_unique<DefeatedState>(GetBoss());
  }

  bool UsesDyingColor() const override { return true; }
  bool IsDyingOrDefeated() const override { return true; }
};

std::unique_ptr<Boss::PhaseState> Boss::PhaseState::OnDamaged() {
  if (GetBoss().GetHP() <= 0) {
    return std::make_unique<DyingState>(GetBoss());
  }
  return nullptr;
}

/// <summary>
/// 第 2 形態。高速・広範囲に動き、攻撃の予兆はいつもミサイル
/// </summary>
class Boss::Phase2State : public Boss::PhaseState {
public:
  using PhaseState::PhaseState;

  void Enter() override { GetBoss().EnterPhase2(); }

  std::unique_ptr<PhaseState> Update() override {
    GetBoss().UpdateAction();
    return nullptr;
  }

  std::unique_ptr<ActionState> CreateCooldown() override {
    return std::make_unique<Phase2CooldownAction>(GetBoss());
  }

  bool AcceptsDamage() const override { return true; }
};

/// <summary>
/// 形態変化。画面奥へ退いて揺れ・点滅し、終わったら第 2 形態へ。ダメージは受け付けない
/// </summary>
class Boss::TransitionState : public Boss::PhaseState {
public:
  using PhaseState::PhaseState;

  void Enter() override { GetBoss().EnterTransition(); }

  std::unique_ptr<PhaseState> Update() override {
    if (GetBoss().UpdatePhaseTransition()) {
      return std::make_unique<Phase2State>(GetBoss());
    }
    return nullptr;
  }

  bool IsTransitioning() const override { return true; }
};

/// <summary>
/// 第 1 形態。HP が決まった割合まで減ったら形態変化へ
/// </summary>
class Boss::Phase1State : public Boss::PhaseState {
public:
  using PhaseState::PhaseState;

  std::unique_ptr<PhaseState> Update() override {
    GetBoss().UpdateAction();
    return nullptr;
  }

  std::unique_ptr<ActionState> CreateCooldown() override {
    return std::make_unique<Phase1CooldownAction>(GetBoss());
  }

  std::unique_ptr<PhaseState> OnDamaged() override {
    if (std::unique_ptr<PhaseState> next = PhaseState::OnDamaged()) {
      return next;
    }
    const Boss &boss = GetBoss();
    if (boss.GetHP() <= boss.maxHp_ * boss.GetConfig().phase2HpRatio) {
      return std::make_unique<TransitionState>(GetBoss());
    }
    return nullptr;
  }

  bool AcceptsDamage() const override { return true; }
};

Boss::Boss()
    : phase_(std::make_unique<Phase1State>(*this)),
      action_(std::make_unique<Phase1EnterAction>(*this)) {}

//=======================
// 動きの移り変わり
//=======================

std::unique_ptr<Boss::ActionState> Boss::Phase1EnterAction::Update() {
  GetBoss().PlaceAtSpawn();
  return std::make_unique<Phase1HoverAction>(GetBoss());
}

std::unique_ptr<Boss::ActionState> Boss::Phase1HoverAction::Update() {
  if (GetBoss().UpdatePhase1Hover()) {
    return std::make_unique<Phase1TelegraphAction>(GetBoss());
  }
  return nullptr;
}

std::unique_ptr<Boss::ActionState> Boss::Phase1TelegraphAction::Update() {
  Boss &boss = GetBoss();
  const BossConfig &config = boss.GetConfig();
  const float seconds = GetAttackMove(Phase1Moves(config), boss.attackPattern_).telegraphSeconds;
  if (boss.UpdateAttackTelegraph(config.phase1TelegraphShake, seconds)) {
    return std::make_unique<Phase1AttackAction>(GetBoss());
  }
  return nullptr;
}

bool Boss::Phase1TelegraphAction::ShowsMissileReticle() const {
  return GetBoss().attackPattern_ == BossAttackPattern::Missile;
}

std::unique_ptr<Boss::ActionState> Boss::Phase1AttackAction::Update() {
  GetBoss().FirePhase1Barrage();
  return std::make_unique<Phase1CooldownAction>(GetBoss());
}

std::unique_ptr<Boss::ActionState> Boss::Phase1CooldownAction::Update() {
  Boss &boss = GetBoss();
  if (!boss.UpdatePhase1Cooldown()) {
    return nullptr;
  }
  if (boss.attackPattern_ == BossAttackPattern::Dash) {
    return std::make_unique<DashTelegraphAction>(boss);
  }
  return std::make_unique<Phase1HoverAction>(boss);
}

std::unique_ptr<Boss::ActionState> Boss::Phase2HoverAction::Update() {
  Boss &boss = GetBoss();
  if (!boss.UpdatePhase2Hover()) {
    return nullptr;
  }
  if (boss.attackPattern_ == BossAttackPattern::Missile) {
    return std::make_unique<Phase2TelegraphAction>(boss);
  }
  if (boss.attackPattern_ == BossAttackPattern::Dash) {
    return std::make_unique<DashTelegraphAction>(boss);
  }
  return std::make_unique<Phase2HoverAction>(boss);
}

std::unique_ptr<Boss::ActionState> Boss::Phase2TelegraphAction::Update() {
  Boss &boss = GetBoss();
  const BossConfig &config = boss.GetConfig();
  const float seconds = GetAttackMove(Phase2Moves(config), boss.attackPattern_).telegraphSeconds;
  if (boss.UpdateAttackTelegraph(config.phase2TelegraphShake, seconds)) {
    return std::make_unique<Phase2AttackAction>(GetBoss());
  }
  return nullptr;
}

std::unique_ptr<Boss::ActionState> Boss::Phase2AttackAction::Update() {
  GetBoss().FirePhase2Missiles();
  return std::make_unique<Phase2CooldownAction>(GetBoss());
}

std::unique_ptr<Boss::ActionState> Boss::Phase2CooldownAction::Update() {
  if (GetBoss().UpdatePhase2Cooldown()) {
    return std::make_unique<Phase2HoverAction>(GetBoss());
  }
  return nullptr;
}

std::unique_ptr<Boss::ActionState> Boss::DashTelegraphAction::Update() {
  if (GetBoss().UpdateDashTelegraph()) {
    return std::make_unique<DashAction>(GetBoss());
  }
  return nullptr;
}

std::unique_ptr<Boss::ActionState> Boss::DashTelegraphAction::OnAllWeakPointsDestroyed() {
  return std::make_unique<StaggerAction>(GetBoss());
}

std::unique_ptr<Boss::ActionState> Boss::DashAction::Update() {
  if (GetBoss().UpdateDash()) {
    return std::make_unique<DashCooldownAction>(GetBoss());
  }
  return nullptr;
}

std::unique_ptr<Boss::ActionState> Boss::DashAction::OnAllWeakPointsDestroyed() {
  return std::make_unique<StaggerAction>(GetBoss());
}

std::unique_ptr<Boss::ActionState> Boss::StaggerAction::Update() {
  if (GetBoss().UpdateStagger()) {
    return GetBoss().phase_->CreateCooldown();
  }
  return nullptr;
}

std::unique_ptr<Boss::ActionState> Boss::DashCooldownAction::Update() {
  // 突進後、決まった秒数だけ隙を晒す
  if (GetBoss().stateTimer_ >= GetBoss().GetConfig().dashCooldownSeconds) {
    return GetBoss().phase_->CreateCooldown();
  }
  return nullptr;
}

Boss::~Boss() {}

void Boss::Initialize() {
  Enemy::Initialize();
  const BossConfig &config = GetConfig();
  SetColliderRadius(config.colliderRadius);
  maxHp_ = config.maxHp;
  SetHP(maxHp_);
  phase_ = std::make_unique<Phase1State>(*this);
  isDead_ = false;

  action_ = std::make_unique<Phase1EnterAction>(*this);
  stateTimer_ = 0.0f;
  startPos_ = {0.0f, 0.0f, 0.0f};
  targetPos_ = {0.0f, 0.0f, 0.0f};

  ResetAliveTime();
  isDyingControlled_ = false;
  dyingFlashAmount_ = 0.0f;

  // --- コアと装甲の生成 ---
  const float ringRadius = config.partRingRadius;

  // Z軸を手前にずらす。コアは奥、装甲は手前。
  Engine::Vector3 coreOffsets[kPartSlotCount] = {
      {0.0f, ringRadius, config.coreDepth},  // 上
      {0.0f, -ringRadius, config.coreDepth}, // 下
      {-ringRadius, 0.0f, config.coreDepth}, // 左
      {ringRadius, 0.0f, config.coreDepth}   // 右
  };

  Engine::Vector3 bitOffsets[kPartSlotCount] = {
      {0.0f, ringRadius, config.bitDepth},  // 上
      {0.0f, -ringRadius, config.bitDepth}, // 下
      {-ringRadius, 0.0f, config.bitDepth}, // 左
      {ringRadius, 0.0f, config.bitDepth}   // 右
  };

  for (int i = 0; i < kPartSlotCount; ++i) {
    // 1. コアの生成（奥側）
    auto core = std::make_unique<BossCore>();
    core->SetModel(CreatePartModel("__builtin_sphere", config.coreModelScale, config.coreColor));

    core->SetBoss(this);
    core->SetOffset(coreOffsets[i]);

    BossCore *corePtr = core.get();
    cores_.push_back(Engine::ActorRef<BossCore>(corePtr));
    Engine::ActorManager::GetInstance()->AddActor(std::move(core));

    // 2. 装甲の生成（手前側）
    auto bit = std::make_unique<BossBit>();
    bit->SetModel(CreatePartModel("__builtin_box", config.bitModelScale, config.bitColor));

    bit->SetBoss(this);
    bit->SetOffset(bitOffsets[i]);
    bit->SetId(i);

    BossBit *bitPtr = bit.get();
    bit->SetOnDestroyedCallback(
        [this, bitPtr](bool) { this->OnBitDestroyed(bitPtr); });

    // コアに装甲をセットする
    corePtr->SetShield(bitPtr);

    activeBits_.push_back(bitPtr);
    Engine::ActorManager::GetInstance()->AddActor(std::move(bit));
    bitPtr->SetHP(GetConfig().bitHp);
  }
}

void Boss::ApplyConfig(const BossConfig &config) {
  config_ = &config;
  maxHp_ = config.maxHp;
  SetHP(maxHp_);
  for (BossBit *bit : activeBits_) {
    bit->SetHP(config.bitHp);
  }
}

const BossConfig &Boss::GetConfig() const {
  // 受け取っていないときに使う初期値
  static const BossConfig kDefaultConfig;
  return config_ ? *config_ : kDefaultConfig;
}

Engine::Vector3 Boss::ToPartWorldPosition(const Engine::Vector3 &offset) const {
  const float cosY = std::cos(transform_.rotate.y);
  const float sinY = std::sin(transform_.rotate.y);
  const Engine::Vector3 scaled = {offset.x * transform_.scale.x, offset.y * transform_.scale.y,
                          offset.z * transform_.scale.z};
  const Engine::Vector3 rotated = {scaled.x * cosY + scaled.z * sinY, scaled.y,
                           -scaled.x * sinY + scaled.z * cosY};
  return transform_.translate + rotated;
}

void Boss::OnBitDestroyed(BossBit *bit) {
  auto it = std::find(activeBits_.begin(), activeBits_.end(), bit);
  if (it != activeBits_.end()) {
    activeBits_.erase(it);
  }
}

void Boss::OnWeakPointDestroyed(BossWeakPoint *wp) {
  // 的が破壊されたら、同じIDを持つ装甲（BossBit）にボーナスダメージを与える
  int targetId = wp->GetId();
  for (auto* bit : activeBits_) {
      if (bit->GetId() == targetId) {
          bit->TakeDamage(GetConfig().weakPointBonusDamage);
          break; 
      }
  }

  auto it = std::find(activeWeakPoints_.begin(), activeWeakPoints_.end(), wp);
  if (it != activeWeakPoints_.end()) {
    activeWeakPoints_.erase(it);
  }

  // 全て破壊されたら今の動きに知らせ、次の動きが返ってきたら入れ替える（突進中・予兆中ならカウンター成功）
  if (activeWeakPoints_.empty()) {
    if (std::unique_ptr<ActionState> next = action_->OnAllWeakPointsDestroyed()) {
      ChangeAction(std::move(next));
    }
  }
}

void Boss::BeginStagger() {
  Engine::SoundManager::GetInstance()->PlaySE("boss_counter");
  ResetBitPositions();

  cameraEvents_.push_back(CameraEvent::CounterSucceeded);
  EffectManager::GetInstance()->PlayBossBurstEffect(transform_.translate);
}

void Boss::InitializeUI(Engine::SpriteRenderer *spriteRenderer) {
  if (!spriteRenderer)
    return;

  dangerUI_ = std::make_unique<Engine::Sprite>();
  dangerUI_->Initialize(spriteRenderer, "resources/white1x1.png"); 
  dangerUI_->SetAnchorPoint({0.5f, 0.5f});
  dangerUI_->SetPosition({Engine::WindowSystem::kClientCenterX, Engine::WindowSystem::kClientCenterY});
  dangerUI_->SetSize(GetConfig().dangerBarSize);

  for (size_t i = 0; i < reticleSprites_.size(); ++i) {
    reticleSprites_[i] = std::make_unique<Engine::Sprite>();
    reticleSprites_[i]->Initialize(spriteRenderer, "resources/white1x1.png"); // 全て四角ベースにする
    reticleSprites_[i]->SetAnchorPoint({0.5f, 0.5f});
  }

  isUIInitialized_ = true;
}

void Boss::Update() {
  if (isDead_) {
    return;
  }

  // 被弾時のフラッシュ処理
  if (TickHitFlash()) {
    if (GetModel()) {
      GetModel()->SetColor(GetConfig().hitFlashColor); // 被弾の色に点滅
    }
  } else {
    // 状態に応じたカラーの適用
    if (GetModel()) {
      if (std::optional<Engine::Vector4> warningColor = action_->GetWarningColor()) {
        GetModel()->SetColor(*warningColor); // 予兆の色
      } else if (phase_->UsesDyingColor()) {
        GetModel()->SetColor(GetDyingColor());
      } else {
        GetModel()->SetColor(GetBaseColor());
      }
    }
  }

  AdvanceAliveTime();

  // 突進の一連は形態に関わらず進め、それ以外は今の形態が進める（次の形態が返ってきたら入れ替える）
  if (action_->OverridesPhase()) {
    UpdateAction();
  } else if (std::unique_ptr<PhaseState> next = phase_->Update()) {
    ChangePhase(std::move(next));
  }

  // 最後にトランスフォーム（モデル・コライダー位置）を更新する
  UpdateTransform();
}

bool Boss::UpdatePhaseTransition() {
  stateTimer_ += Engine::kFixedDeltaTime;
  const BossConfig &config = GetConfig();
  const float duration = config.transitionSeconds;

  // 1. ボスの退避移動（最後の transitionBurstSeconds は動かずに光る）
  float moveDuration = duration - config.transitionBurstSeconds;
  transform_.translate = Engine::Lerp(startPos_, targetPos_, Engine::EaseSmoothStep(stateTimer_ / moveDuration));

  // 2. ボスのシェイクとカラー点滅
  float shakePower = config.transitionShake * (stateTimer_ / duration);
  transform_.translate += RandomJitter(shakePower);

  float flashSpeed = config.transitionFlashSpeed + config.transitionFlashSpeedGain * (stateTimer_ / duration);
  float flashIntensity = (std::sin(stateTimer_ * flashSpeed) + 1.0f) * 0.5f;
  if (GetModel()) {
      const float fade = flashIntensity * config.transitionFlashAmount;
      Engine::Vector4 flashColor = {1.0f, 1.0f - fade, 1.0f - fade, 1.0f};
      GetModel()->SetColor(flashColor);
  }

  // 3. 移行完了でPhase2へ
  if (stateTimer_ >= duration) {
      if (GetModel()) {
          GetModel()->SetColor(GetBaseColor());
      }
      cameraEvents_.push_back(CameraEvent::TransitionEnded);
      EffectManager::GetInstance()->PlayBossBurstEffect(transform_.translate);
      return true;
  }
  return false;
}

bool Boss::UpdateDying() {
  // 撃破の見た目を外から進めていなければ（クリア演出の外で倒れたとき）、その場で爆発して消える
  if (!isDyingControlled_) {
    EffectManager::GetInstance()->PlayEnemyDeathEffect(transform_.translate);
    return true;
  }
  return false;
}

Engine::Vector4 Boss::GetDyingColor() const {
  const float t = std::clamp(dyingFlashAmount_, 0.0f, 1.0f);
  // 透明度は元の色のまま
  Engine::Vector4 color = Engine::Lerp(GetBaseColor(), dyingFlashColor_, t);
  color.w = GetBaseColor().w;
  return color;
}

void Boss::SetDyingOrientation(const Engine::Quaternion &orientation) {
  // 世界が止まっていて Update が呼ばれない間も、見た目へすぐ渡す
  if (GetModel()) {
    GetModel()->SetRotationQuaternion(orientation);
    GetModel()->Update();
  }
}

void Boss::SetDyingFlash(const Engine::Vector4 &color, float amount) {
  dyingFlashColor_ = color;
  dyingFlashAmount_ = amount;
  if (GetModel() && !IsHitFlashing()) {
    GetModel()->SetColor(GetDyingColor());
  }
}

const std::vector<Engine::Vector3> &Boss::GetBlastPoints() {
  // クリスタル（半径 0.5 の六角の胴、前後の尖端が z = ±1）の面の上の点。前後・上下・左右へ交互に散らす
  static const std::vector<Engine::Vector3> kPoints = {
      {0.000f, 0.281f, 0.350f},   {-0.035f, -0.303f, -0.300f},
      {0.180f, -0.078f, 0.550f},  {-0.181f, 0.119f, -0.500f},
      {0.290f, 0.191f, -0.200f},  {-0.281f, -0.162f, 0.250f},
      {-0.030f, -0.173f, 0.600f}, {-0.027f, 0.238f, -0.450f},
  };
  return kPoints;
}

void Boss::FinishDying() {
  if (std::unique_ptr<PhaseState> next = phase_->OnDyingFinished()) {
    ChangePhase(std::move(next));
  }
}

void Boss::ForceDefeat() {
  if (isDead_ || IsDyingOrDefeated()) {
    return;
  }
  SetHP(0);
  ChangePhase(std::make_unique<DyingState>(*this));
}

void Boss::DestroyParts() {
  for (BossBit *bit : activeBits_) {
    bit->SetOnDestroyedCallback(nullptr);
    bit->Destroy();
  }
  activeBits_.clear();
  DestroyWeakPoints();
}

void Boss::DestroyWeakPoints() {
  for (BossWeakPoint *wp : activeWeakPoints_) {
    wp->SetOnDestroyedCallback(nullptr);
    wp->Destroy();
  }
  activeWeakPoints_.clear();
}

void Boss::ResetBitPositions() {
  for (BossBit *bit : activeBits_) {
    bit->ResetPosition();
  }
}

void Boss::Draw3D() {
  if (GetModel()) {
    GetModel()->Draw();
  }
}

void Boss::Draw2D() {
  if (!isUIInitialized_ || isDead_)
    return;

  // 突進予兆時の警告UI描画
  if (action_->ShowsDangerWarning()) {
      // 点滅させる
      const BossConfig &config = GetConfig();
      float alpha = (std::sin(stateTimer_ * config.dangerBlinkSpeed) + 1.0f) * 0.5f * config.dangerMaxAlpha;
      const Engine::Vector3 &barColor = config.dangerBarColor;
      dangerUI_->SetColor({barColor.x, barColor.y, barColor.z, alpha});
      dangerUI_->Update(kIdentityUv);
      dangerUI_->Draw();
  }

  // ミサイル予兆中のレティクル描画 (Phase2の場合は常にミサイル)
  if (action_->ShowsMissileReticle() && GetPlayer() && GetCamera()) {
    Engine::Vector3 playerPos = GetPlayer()->GetTransform().translate;
    Engine::Vector2 screenPos = Engine::WorldToScreen(playerPos, GetCamera()->GetViewProjectionMatrix(), Engine::WindowSystem::kClientWidthF, Engine::WindowSystem::kClientHeightF);

    // 画面外を描画から除外
    constexpr float kReticleMargin = 100.0f;
    if (screenPos.x > -kReticleMargin &&
        screenPos.x < Engine::WindowSystem::kClientWidthF + kReticleMargin &&
        screenPos.y > -kReticleMargin &&
        screenPos.y < Engine::WindowSystem::kClientHeightF + kReticleMargin) {
      
      // チャージ比率 (0.0~1.0)
      const BossConfig &config = GetConfig();
      const float chargeSeconds = config.telegraphChargeSeconds;
      float chargeRatio = std::min(stateTimer_ / chargeSeconds, 1.0f);
      bool isLocked = stateTimer_ >= chargeSeconds; // 溜まりきったらロック完了状態
      const Engine::Vector3 &reticleColor = config.reticleColor;

      // index 番の棒を、画面の自機の位置から angle の向きに offset 離して、angle だけ回して描く
      auto drawBar = [&](int index, float angle, float offset, Engine::Vector2 size, float alpha) {
        Engine::Sprite &bar = *reticleSprites_[index];
        bar.SetPosition({screenPos.x + std::sin(angle) * offset, screenPos.y - std::cos(angle) * offset});
        bar.SetSize(size);
        bar.SetRotation(angle);
        bar.SetColor({reticleColor.x, reticleColor.y, reticleColor.z, alpha});
        bar.Update(kIdentityUv);
        bar.Draw();
      };

      //  外枠
      // 外枠は縮小せず、画面中央を中心に公転・自転する。ターゲットを囲む四角い枠（□）にする
      const float outerOffset = config.reticleOuterOffset;
      // 溜まりきるまでにピッタリ90度回転し、四角い枠のままカチッと止まる
      float outerRot = (stateTimer_ / chargeSeconds) * Engine::kHalfPi;
      float finalOuterRot = isLocked ? Engine::kHalfPi : outerRot;

      constexpr float baseAngles[kReticleBarCount] = {
          0.0f,     // 上
          Engine::kPi,      // 下
          -Engine::kHalfPi, // 左
          Engine::kHalfPi   // 右
      };

      for (int i = 0; i < kReticleBarCount; ++i) {
         // 外枠は「横線（-）」をベースにして回転させることで四角い枠（□）を形成する
         drawBar(i, baseAngles[i] + finalOuterRot, outerOffset, config.reticleOuterSize,
                 isLocked ? 1.0f : config.reticleOuterAlpha);
      }

      //内枠
      // チャージが進むにつれて枠が激しく縮小する。内枠はターゲットを狙う十字（＋）にする
      float innerOffset = config.reticleInnerStartOffset - (config.reticleInnerShrink * chargeRatio);
      // 溜まりきるまでにピッタリ180度回転する
      float innerRot = -(stateTimer_ / chargeSeconds) * Engine::kPi;
      float finalInnerRot = isLocked ? -Engine::kPi : innerRot;

      float innerAlpha = 1.0f;
      if (!isLocked && chargeRatio > config.reticleBlinkStart) {
         innerAlpha = fmodf(stateTimer_ * config.reticleBlinkSpeed, 1.0f) > 0.5f ? 1.0f : config.reticleBlinkAlpha;
      }
      
      for (int i = kReticleBarCount; i < kReticleBarCount * 2; ++i) {
         // 内枠は「縦線（|）」をベースにして回転させることで十字（＋）を形成する
         drawBar(i, baseAngles[i - kReticleBarCount] + finalInnerRot, innerOffset, config.reticleInnerSize, innerAlpha);
      }

      // センタードット
      if (isLocked) {
         reticleSprites_[kReticleCenterDotIndex]->SetScale({1.0f, 1.0f});
         drawBar(kReticleCenterDotIndex, 0.0f, 0.0f, config.reticleDotSize, 1.0f);
      }
    }
  }
}

void Boss::TakeDamage(int damage, bool isSelfDestruct) {
  // 形態変化中、死亡演出中、または死亡済みの場合はダメージを受け付けない（演出リセット防止）
  if (isDead_ || !phase_->AcceptsDamage())
    return;

  // 装甲が1つでも残っている間はボス本体へのダメージを完全に無効化する
  if (!activeBits_.empty())
    return;

  ApplyDamage(damage);

  // 次の形態へ移るかは今の形態が決める（HP がなくなったら、即消滅ではなく撃破の間へ）
  if (GetHP() <= 0) {
    SetHP(0);
  }
  if (std::unique_ptr<PhaseState> next = phase_->OnDamaged()) {
    ChangePhase(std::move(next));
  }
}

bool Boss::IsDyingOrDefeated() const { return phase_->IsDyingOrDefeated(); }

bool Boss::IsTransitioning() const { return phase_->IsTransitioning(); }

float Boss::GetTransitionProgress() const {
  if (!phase_->IsTransitioning()) {
    return 0.0f;
  }
  return (std::min)(stateTimer_ / GetConfig().transitionSeconds, 1.0f);
}

void Boss::ChangePhase(std::unique_ptr<PhaseState> next) {
  phase_ = std::move(next);
  phase_->Enter();
}

void Boss::UpdateAction() {
  stateTimer_ += kFrameSeconds_;
  if (std::unique_ptr<ActionState> next = action_->Update()) {
    ChangeAction(std::move(next));
  }
}

void Boss::ChangeAction(std::unique_ptr<ActionState> next) {
  action_ = std::move(next);
  stateTimer_ = 0.0f;
  action_->Enter();
}

bool Boss::IsDashing() const { return action_->IsDashing(); }

void Boss::EnterTransition() {
  Engine::Logger::Log("Boss entering Phase Transition!\n");
  
  // 形態変化に入った瞬間に、画面上のすべての敵弾を消去する
  ClearActorsClearedByBoss([](IClearedByBoss &cleared) { cleared.OnBossTransition(); });

  stateTimer_ = 0.0f;
  cameraEvents_.push_back(CameraEvent::TransitionStarted);
  startPos_ = transform_.translate;
  if (GetCamera()) {
    // 画面奥深くへ退避
    targetPos_ = FromCameraRail(*GetCamera(), {0.0f, 0.0f, GetConfig().transitionRetreatDepth});
  } else {
    targetPos_ = startPos_;
  }
}

void Boss::EnterPhase2() {
  Engine::Logger::Log("Boss entering Phase 2!\n");
  // パターン変化の初期化など
  ChangeAction(std::make_unique<Phase2CooldownAction>(*this)); // 形態変化直後はスキを作る（カメラ引き戻し用）
  attackStep_ = kAttackStepBeforeFirst_;
  startPos_ = transform_.translate;
  targetPos_ = transform_.translate;
}

void Boss::EnterDying() {
  Engine::Logger::Log("Boss entering Dying phase!\n");
  
  // ボス撃破と同時に画面上のすべての敵弾（ミサイル含む）を誘爆させる
  ClearActorsClearedByBoss([](IClearedByBoss &cleared) { cleared.OnBossDefeated(); });

  // 残っているコアも爆発させて消す
  for (const Engine::ActorRef<BossCore>& coreRef : cores_) {
      if (BossCore* core = coreRef.Get()) {
          EffectManager::GetInstance()->PlayEnemyDeathSimpleEffect(core->GetTransform().translate, GetConfig().coreBlastColor);
          core->Destroy();
      }
  }
  cores_.clear();

  // 残った装甲と突進の的を消す（ボスより長く残って、消えたボスを指さないようにする）
  DestroyParts();

  // コライダーを無効化（メモリは破棄しない）
  SetColliderEnabled(false);
  dyingFlashAmount_ = 0.0f;
  // 突進の途中でも、突進の処理をやめて撃破の処理へ移す
  ChangeAction(std::make_unique<IdleAction>(*this));
  // HPバーを非表示にする
  isUIInitialized_ = false;
  if (onDyingStartedCallback_) {
    onDyingStartedCallback_(transform_.translate);
  }
}

void Boss::EnterDefeated() {
  Engine::Logger::Log("Boss Defeated!\n");

  NotifyDestroyed(false);
  Destroy();
}

void Boss::PlaceAtSpawn() {
  // カメラの前方（基準位置）に配置
  if (GetCamera()) {
    const Engine::Vector3 center = FromCameraRail(*GetCamera(), GetSpawnOffset());
    transform_.translate = center;
    startPos_ = center;
    targetPos_ = center;
    hoverWaypoints_ = {center, center, center,
                       center}; // 初回は同じ位置に留まる
  }
}

bool Boss::UpdatePhase1Hover() {
  const float duration = GetConfig().phase1HoverSeconds; // 飛行にかける時間
  // SmoothStepによる緩急
  float easeT = Engine::EaseSmoothStep(stateTimer_ / duration);

  // スプライン曲線による移動
  transform_.translate =
      Engine::CatmullRom(hoverWaypoints_[0], hoverWaypoints_[1], hoverWaypoints_[2],
                 hoverWaypoints_[3], easeT);

  // 常にプレイヤーの方向を向く
  FacePlayer();

  // 移動完了で予兆ステートへ
  if (stateTimer_ >= duration) {
    return true;
  }
  return false;
}

bool Boss::UpdateAttackTelegraph(float shakeAmplitude, float telegraphSeconds) {
  // 予兆：移った先で小刻みに震える
  transform_.translate = targetPos_ + RandomJitter(shakeAmplitude);

  // 予兆パーティクルエフェクトの発生（チャージの進行度 0.0 ~ 1.0 を渡す）
  float chargeRatio = std::min(stateTimer_ / GetConfig().telegraphChargeSeconds, 1.0f);
  Engine::Vector3 effectPos = transform_.translate;
  if (GetPlayer()) {
      effectPos = GetPlayer()->GetTransform().translate;
  }
  EffectManager::GetInstance()->PlayBossTelegraphEffect(transform_.translate, effectPos, chargeRatio, attackPattern_);

  // 決まった秒数だけ予兆を続けてから発射する
  if (stateTimer_ >= telegraphSeconds) {
    // 震えを元に戻す
    transform_.translate = targetPos_;
    return true;
  }
  return false;
}

void Boss::FacePlayer() {
  if (GetPlayer()) {
    const Engine::Vector3 dir = GetPlayer()->GetTransform().translate - transform_.translate;
    transform_.rotate.y = std::atan2(dir.x, dir.z) + Engine::kPi;
  }
}

bool Boss::TryGetDirectionToPlayer(Engine::Vector3 &outDir) const {
  if (!GetPlayer()) {
    return false;
  }
  const Engine::Vector3 toPlayer = GetPlayer()->GetTransform().translate - transform_.translate;
  constexpr float kMinDirectionLength = 0.001f;
  if (Engine::Length(toPlayer) <= kMinDirectionLength) {
    return false;
  }
  outDir = Engine::Normalize(toPlayer);
  return true;
}

void Boss::ChooseNextAttack(const std::span<const BossAttackPattern> &candidates) {
  std::vector<BossAttackPattern> availablePatterns(candidates.begin(), candidates.end());
  if (dashCooldown_ > 0) {
    dashCooldown_--;
  } else {
    availablePatterns.push_back(BossAttackPattern::Dash);
  }
  attackPattern_ = availablePatterns[Engine::RandomInt(0, static_cast<int>(availablePatterns.size()) - 1)];

  if (attackPattern_ == BossAttackPattern::Dash) {
    dashCooldown_ = GetConfig().dashCooldownTurns;
  }
}

void Boss::FirePhase1Barrage() {
  EffectManager::GetInstance()->PlayBossBurstEffect(transform_.translate);

  Engine::Vector3 dir;
  if (!TryGetDirectionToPlayer(dir)) {
    return;
  }
  const Engine::Vector3 myPos = transform_.translate;

  auto spawnBullet = [&](const Engine::Vector3 &vel, EnemyBulletType type,
                         int waitFrames = 0) {
    EnemyBullet::Spawn(myPos, vel, GetPlayer(), type, waitFrames);
  };

  if (attackPattern_ == BossAttackPattern::Missile) {
    // ミサイル
    const Engine::Vector3 rightDir = HorizontalRight(dir);
    const Engine::Vector3 backwardDir = HorizontalBackward(dir);
    const BossConfig &config = GetConfig();
    const auto &spreads = config.phase1MissileSpreads;
    for (int i = 0; i < static_cast<int>(spreads.size()); ++i) {
      float spread = spreads[i];
      float upwardForce = Engine::RandomFloat(0.0f, config.phase1MissileMaxRise);
      float launchSpeed = config.phase1MissileLaunchSpeed;
      // 後ろには飛ばさず、ボスの真横に展開する
      int waitFrames = config.phase1MissileFirstWait + (i * config.phase1MissileWaitStep);
      Engine::Vector3 vel = {rightDir.x * spread * launchSpeed, upwardForce, rightDir.z * spread * launchSpeed};
      spawnBullet(vel, EnemyBulletType::LockOnDestructible, waitFrames);
    }
  } else {
    // 通常弾（扇状）
    const BossConfig &config = GetConfig();
    const float normalSpeed = config.barrageSpeed;
    for (int i = 0; i < config.barrageCount; ++i) {
      float angle = Engine::DegToRad(config.barrageStartAngle + i * config.barrageStepAngle);
      Engine::Vector3 vel = {
          (dir.x * std::cos(angle) + dir.z * std::sin(angle)) *
              normalSpeed,
          dir.y * normalSpeed,
          (-dir.x * std::sin(angle) + dir.z * std::cos(angle)) *
              normalSpeed};
      spawnBullet(vel, EnemyBulletType::NormalDestructible);
    }
  }

  cameraEvents_.push_back(CameraEvent::BarrageFired);
}

bool Boss::UpdatePhase1Cooldown() {
  // 決まった秒数が過ぎたら再びHoverに戻ってループ
  if (stateTimer_ >= GetConfig().phase1CooldownSeconds) {
    startPos_ = transform_.translate;

    ChooseNextAttack(kPhase1Candidates);
    if (attackPattern_ == BossAttackPattern::Dash) {
      return true; // Hoverへは行かずに突進予兆へ遷移
    }

    if (GetCamera()) {
      const RailCamera &camera = *GetCamera();

      // 1. 攻撃の種類の行から、移る先を決める
      targetPos_ = CalcMoveTarget(GetAttackMove(Phase1Moves(GetConfig()), attackPattern_), camera, GetSpawnOffset());

      // 2. スプライン曲線の制御点を生成（行き方はランダム）
      hoverWaypoints_[1] = startPos_;
      hoverWaypoints_[2] = targetPos_;

      // 引っ張り点（P0, P3）を曲線の表からランダムに選ぶ
      const std::array<FlightCurve, 3> curves = FlightCurves(GetConfig());
      const FlightCurve &curve = curves[Engine::RandomInt(0, static_cast<int>(curves.size()) - 1)];
      hoverWaypoints_[0] = FromCameraRail(camera, curve.startPull);
      hoverWaypoints_[3] = FromCameraRail(camera, curve.endPull);
    } else {
      targetPos_ = startPos_;
      hoverWaypoints_ = {startPos_, startPos_, startPos_, startPos_};
    }

    return true;
  }
  return false;
}

bool Boss::UpdatePhase2Hover() {
  // 高速・広範囲なイージング移動
  const float hoverSeconds = GetConfig().phase2HoverSeconds;
  transform_.translate = Engine::Lerp(startPos_, targetPos_, Engine::EaseOutCubic(std::min(stateTimer_ / hoverSeconds, 1.0f)));
  FacePlayer();

  return stateTimer_ >= hoverSeconds;
}

void Boss::FirePhase2Missiles() {
  // 発射の瞬間に発散エフェクト（大爆発＋ショックウェーブ）を発生
  EffectManager::GetInstance()->PlayBossBurstEffect(transform_.translate);

  Engine::Vector3 dir;
  if (!TryGetDirectionToPlayer(dir)) {
    return;
  }
  const Engine::Vector3 myPos = transform_.translate;
  auto spawnBullet = [&](const Engine::Vector3 &vel, EnemyBulletType type,
                         int waitFrames) {
    EnemyBullet::Spawn(myPos, vel, GetPlayer(), type, waitFrames); // ランダムではなく指定された待機時間をセット
  };

  // スウォーム弾幕をボスの周囲に円形展開（12時方向から時計回りに順次発射）
  const BossConfig &config = GetConfig();
  const int missileCount = (std::max)(config.phase2MissileCount, 1);
  const float deploySpeedX = config.phase2MissileSpreadX;
  const float deploySpeedY = config.phase2MissileSpreadY;
  const Engine::Vector3 rightDir = HorizontalRight(dir);
  Engine::Vector3 upDir = {0.0f, 1.0f, 0.0f};
  if (GetCamera()) {
    upDir = GetCamera()->GetUp();
  }
  const Engine::Vector3 backwardDir = HorizontalBackward(dir);

  const float backwardSpeed = config.phase2MissileBackSpeed; // 奥方向（ボスの背後）への展開速度

  for (int i = 0; i < missileCount; ++i) {
    // 12時方向（真上）を基準に、時計回りに等しい角度ずつ配置
    float angle = static_cast<float>(i) * (Engine::kTwoPi / static_cast<float>(missileCount));
    float sinAngle = std::sin(angle);
    float cosAngle = std::cos(angle);

    // 12時から時計回りに順番に発射
    int waitFrames = config.phase2MissileFirstWait + (i * config.phase2MissileWaitStep);

    Engine::Vector3 vel = rightDir * (sinAngle * deploySpeedX) + upDir * (cosAngle * deploySpeedY) +
                  backwardDir * backwardSpeed;

    spawnBullet(vel, EnemyBulletType::LockOnDestructible, waitFrames);
  }

  cameraEvents_.push_back(CameraEvent::MissilesDeployed);
}

bool Boss::UpdatePhase2Cooldown() {
  // 形態変化直後は長めに待つ
  const float waitTime = (attackStep_ == kAttackStepBeforeFirst_) ? GetConfig().phase2FirstCooldownSeconds : GetConfig().phase2CooldownSeconds;
  if (stateTimer_ >= waitTime) {
    attackStep_++;
    
    ChooseNextAttack(kPhase2Candidates);

    startPos_ = targetPos_;
    if (GetCamera()) {
      // 攻撃の種類の行から、移る先を決める
      targetPos_ = CalcMoveTarget(GetAttackMove(Phase2Moves(GetConfig()), attackPattern_), *GetCamera(), GetSpawnOffset());
    }
    return true;
  }
  return false;
}

bool Boss::UpdateDashTelegraph() {
  // 初回のみ：装甲退避と的のスポーン
  constexpr float kFirstFrameThreshold = 0.02f;
  if (stateTimer_ <= kFirstFrameThreshold) {
      Engine::SoundManager::GetInstance()->PlaySE("boss_charge");
      for (auto* bit : activeBits_) {
          bit->SpreadOut();
      }
      const BossConfig &config = GetConfig();
      const float wpDistance = config.weakPointDistance;
      Engine::Vector3 wpOffsets[kPartSlotCount] = {
          { 0.0f,  wpDistance, config.weakPointDepth},
          { 0.0f, -wpDistance, config.weakPointDepth},
          {-wpDistance,  0.0f, config.weakPointDepth},
          { wpDistance,  0.0f, config.weakPointDepth}
      };
      for (int i = 0; i < kPartSlotCount; ++i) {
          auto wp = std::make_unique<BossWeakPoint>();
          wp->SetModel(CreatePartModel("__builtin_crystal", {1.0f, 1.0f, 1.0f}, config.weakPointColor));
          wp->SetBoss(this);
          wp->SetOffset(wpOffsets[i]);
          wp->SetId(i);
          wp->GetTransform().scale = {config.weakPointScale, config.weakPointScale, config.weakPointScale};
          
          BossWeakPoint* wpPtr = wp.get();
          wp->SetOnDestroyedCallback([this, wpPtr](bool) { this->OnWeakPointDestroyed(wpPtr); });
          
          activeWeakPoints_.push_back(wpPtr);
          Engine::ActorManager::GetInstance()->AddActor(std::move(wp));
      }
      
      // Z奥へ下がるための目標位置を設定
      startPos_ = transform_.translate;
      if (GetCamera()) {
          targetPos_ = FromCameraRail(*GetCamera(), {0.0f, 0.0f, config.dashRetreatDepth}); // かなり奥へ
      }
  }

  // 最初の dashRetreatSeconds で奥へ下がる
  const BossConfig &config = GetConfig();
  float moveT = std::min(stateTimer_ / config.dashRetreatSeconds, 1.0f);
  transform_.translate = Engine::Lerp(startPos_, targetPos_, Engine::EaseOutCubic(moveT));

  // 奥に到達してから大きく震える
  if (moveT >= 1.0f) {
      transform_.translate = targetPos_ + RandomJitter(config.dashTelegraphShake);
  }

  // 突進予兆パーティクルエフェクトの発生
  const float totalTelegraphTime = config.dashTelegraphSeconds;

  if (stateTimer_ >= totalTelegraphTime) {
    transform_.translate = targetPos_;
    startPos_ = targetPos_;
    
    // 突進の目標座標を「プレイヤーの現在の位置のさらに後方」へ設定
    if (GetPlayer() && GetCamera()) {
        Engine::Vector3 pPos = GetPlayer()->GetTransform().translate;
        Engine::Vector3 cForward = GetCamera()->GetRailForward();
        targetPos_ = pPos - cForward * config.dashPassBehind; // 自機の背面へ通り抜ける
    } else if (GetCamera()) {
        targetPos_ = FromCameraRail(*GetCamera(), {0.0f, 0.0f, -config.dashPassBehind}); // カメラの背面へ通り抜ける
    } else {
        targetPos_.z -= config.dashRetreatDepth;
    }

    cameraEvents_.push_back(CameraEvent::DashStarted);

    return true;
  }
  return false;
}

bool Boss::UpdateDash() {
  // dashSeconds で画面を通り抜ける超高速移動
  const float dashSeconds = GetConfig().dashSeconds;
  transform_.translate = Engine::Lerp(startPos_, targetPos_, Engine::EaseInQuad(std::min(stateTimer_ / dashSeconds, 1.0f)));

  // 途中でプレイヤーとの衝突判定は OnCollision で行われる。
  // (Player側で被弾処理が行われる)

  if (stateTimer_ >= dashSeconds) {
    // 突進終了（カウンター失敗で通り抜けた後）
    // 残った的を消し、装甲を元に戻す
    DestroyWeakPoints();
    ResetBitPositions();

    // カメラ後方から再配置し、Cooldownへ
    return true;
  }
  return false;
}

bool Boss::UpdateStagger() {
    // カウンター成功時、大きく後方へ弾き飛ばされる
    const BossConfig &config = GetConfig();
    const float holdEnd = config.staggerHoldSeconds;
    const float knockEnd = holdEnd + config.staggerKnockSeconds;
    const float returnEnd = knockEnd + config.staggerReturnSeconds;
    constexpr float kFirstFrameThreshold = 0.02f;
    if (stateTimer_ <= kFirstFrameThreshold) {
        startPos_ = transform_.translate;
        if (GetCamera()) {
            Engine::Vector3 cForward = GetCamera()->GetRailForward();
            // 奥へ吹っ飛ぶ目標 + 少し下に落ちる
            targetPos_ = startPos_ + cForward * config.staggerKnockback;
            targetPos_.y -= config.staggerDrop;
        }
    }

    // ヒットストップのため最初の staggerHoldSeconds は止まる
    if (stateTimer_ < holdEnd) {
        // ボス自身も激しく振動させる（ブレ）
        const float shake = config.staggerShake;
        transform_.rotate.z += Engine::RandomFloat(-shake, shake);
        transform_.rotate.x += Engine::RandomFloat(-shake, shake);
    } else if (stateTimer_ < knockEnd) {
        // 奥・下へノックバック
        transform_.translate = Engine::Lerp(startPos_, targetPos_, Engine::EaseOutCubic((stateTimer_ - holdEnd) / config.staggerKnockSeconds));
    } else {
        // 元の位置(startPos_)へ復帰
        transform_.translate = Engine::Lerp(targetPos_, startPos_, Engine::EaseOutCubic((stateTimer_ - knockEnd) / config.staggerReturnSeconds));
    }

    // 姿勢を崩す（仰け反り＋横に傾く）
    // ノックバックの間に最大まで傾き、復帰の間に元に戻る
    float tiltT = 0.0f;
    if (stateTimer_ < knockEnd) {
        tiltT = (stateTimer_ - holdEnd) / config.staggerKnockSeconds;
        if (tiltT < 0.0f) tiltT = 0.0f;
        tiltT = std::sin(tiltT * Engine::kHalfPi); // EaseOut
    } else {
        // 姿勢もEaseOutで戻るように移動と同じ計算を使用する
        tiltT = 1.0f - Engine::EaseOutCubic((stateTimer_ - knockEnd) / config.staggerReturnSeconds);
        if (tiltT < 0.0f) tiltT = 0.0f;
    }
        
    // 後ろへ仰け反り（X回転）と、力なく横に倒れる（Z回転）
    transform_.rotate.x = tiltT * -config.staggerPitch; // 上を向くように仰け反る
    transform_.rotate.z = tiltT * config.staggerRoll;   // 横に傾く

    if (stateTimer_ >= returnEnd) {
        return true;
    }
  return false;
}
