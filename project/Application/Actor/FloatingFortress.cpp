#include "Actor/FloatingFortress.h"
#include "Audio/SoundManager.h"
#include "Camera/RailCamera.h"
#include "Effect/EffectManager.h"
#include "Effect/FractureCache.h"
#include "Effect/FractureDebris.h"
#include "Framework/ActorManager.h"
#include "Framework/ConfigValue.h"
#include "Framework/PrefabManager.h"
#include "Math/Matrix4x4.h"
#include <limits>
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
const std::string kBoxModelPath = "__builtin_box"; // エンジン組み込みの一辺 1 の箱
// 浮かぶ砦の調整値のファイル
const char *const kFortressConfigPath = "resources/config/FortressConfig.json";
constexpr float kMinPathSpanT = 1e-3f;      // 道筋を走り切るまでのレールの t の最小値
constexpr float kHeadingEpsilon = 1e-6f;    // 進む向きを決めるのに必要な水平の差の最小値（m）
constexpr float kMinCrackSeconds = 1e-3f;   // 割れ目が走る秒数として割り算に使う最小値（秒）
constexpr float kShakeRateY = 1.3f;         // 震えの上下の周期の倍率
constexpr float kShakePhaseY = 1.0f;        // 震えの上下の始まりのずらし（ラジアン）
constexpr float kShakeRateZ = 0.8f;         // 震えの前後の周期の倍率
constexpr float kShakePhaseZ = 2.0f;        // 震えの前後の始まりのずらし（ラジアン）
constexpr float kShakeRollRate = 1.1f;      // 震えの左右の傾きの周期の倍率
constexpr float kShakeRollPhase = 0.5f;     // 震えの左右の傾きの始まりのずらし（ラジアン）
constexpr float kShakePitchRate = 0.9f;     // 震えの前後の傾きの周期の倍率
constexpr float kShakePitchPhase = 1.5f;    // 震えの前後の傾きの始まりのずらし（ラジアン）
constexpr int kBoxCornerCount = 8;          // 箱の角の数
} // namespace

FloatingFortress::Config FloatingFortress::config_;

void FloatingFortress::LoadConfig() { LoadConfigFile(kFortressConfigPath, config_); }

void FloatingFortress::DrawConfigImGui() { ::DrawConfigImGui(kFortressConfigPath, config_); }

//=======================
// 状態
//=======================

/// <summary>
/// 状態の基底クラス。毎フレームの動きと次の状態を決め、砦の今の様子に答える
/// </summary>
class FloatingFortress::State {
public:
  explicit State(FloatingFortress &fortress) : fortress_(fortress) {}
  virtual ~State() = default;

  /// <summary>
  /// この状態に入ったときの準備
  /// </summary>
  virtual void Enter() {}

  /// <summary>
  /// 毎フレームの更新。次の状態へ移るなら、その状態を返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<State> Update() { return nullptr; }

  /// <summary>
  /// 部品を全部壊された。次の状態へ移るなら、その状態を返す（このままなら nullptr）
  /// </summary>
  /// <param name="lastPartPosition">最後に壊れた部品の位置（砦の中の座標）</param>
  virtual std::unique_ptr<State> OnAllPartsDestroyed(const Engine::Vector3 &lastPartPosition) {
    (void)lastPartPosition;
    return nullptr;
  }

  /// <summary>
  /// 部品が撃ってよいか
  /// </summary>
  virtual bool CanPartsFire() const { return false; }

  /// <summary>
  /// 割れ始めて、推力を失って落ちているか
  /// </summary>
  virtual bool IsFalling() const { return false; }

  /// <summary>
  /// 落ち切った・去り終わったか
  /// </summary>
  virtual bool IsFinished() const { return false; }

protected:
  FloatingFortress &GetFortress() const { return fortress_; }

private:
  FloatingFortress &fortress_;
};

/// <summary>
/// 終わり。何もしない
/// </summary>
class FloatingFortress::FinishedState : public FloatingFortress::State {
public:
  using State::State;
  bool IsFinished() const override { return true; }
};

/// <summary>
/// 割れ目が走ってから死亡演出が終わるまで（道筋は進み続ける）。演出が終わったら終わりへ
/// </summary>
class FloatingFortress::DyingState : public FloatingFortress::State {
public:
  using State::State;

  void Enter() override {
    FloatingFortress &fortress = GetFortress();
    fortress.StartDeath(fortress.lastPartPosition_);
  }

  std::unique_ptr<State> Update() override {
    if (GetFortress().UpdateDying()) {
      return std::make_unique<FinishedState>(GetFortress());
    }
    return nullptr;
  }

  bool IsFalling() const override { return true; }
};

/// <summary>
/// 部品を全部壊されて、小さな爆発を起こしながら道筋を進み、見える位置まで耐える。割れ始めるときが来たら死亡へ
/// </summary>
class FloatingFortress::EnduringState : public FloatingFortress::State {
public:
  EnduringState(FloatingFortress &fortress, const Engine::Vector3 &lastPartPosition)
      : State(fortress), lastPartPosition_(lastPartPosition) {}

  void Enter() override { GetFortress().BeginEnduring(lastPartPosition_); }

  std::unique_ptr<State> Update() override {
    if (GetFortress().UpdateEnduring()) {
      return std::make_unique<DyingState>(GetFortress());
    }
    return nullptr;
  }

private:
  Engine::Vector3 lastPartPosition_; // 最後に壊れた部品の位置（砦の中の座標）
};

/// <summary>
/// 道筋をなぞる。部品を全部壊されたら耐える状態へ、道筋の終わりを過ぎて消えたら終わりへ
/// </summary>
class FloatingFortress::FlyState : public FloatingFortress::State {
public:
  using State::State;

  std::unique_ptr<State> Update() override {
    if (GetFortress().UpdateFly()) {
      return std::make_unique<FinishedState>(GetFortress());
    }
    return nullptr;
  }

  std::unique_ptr<State> OnAllPartsDestroyed(const Engine::Vector3 &lastPartPosition) override {
    return std::make_unique<EnduringState>(GetFortress(), lastPartPosition);
  }

  // 頭上を過ぎたら、砲座が撃ってよくなる
  bool CanPartsFire() const override { return GetFortress().hasPassedOver_; }
};

FloatingFortress::FloatingFortress() : state_(std::make_unique<FlyState>(*this)) {}
FloatingFortress::~FloatingFortress() = default;

std::array<FloatingFortress::PartSpec, FloatingFortress::kPartCount> FloatingFortress::GetPartSpecs() {
  // 上の 4 個は気嚢、下の真ん中の前後 2 個は砲座、後ろの左右 2 個は推進器
  static constexpr std::array<EnemyPart::Role, kPartCount> kRoles = {
      EnemyPart::Role::Balloon, EnemyPart::Role::Balloon, EnemyPart::Role::Balloon, EnemyPart::Role::Balloon,
      EnemyPart::Role::Turret,  EnemyPart::Role::Turret,  EnemyPart::Role::Thruster, EnemyPart::Role::Thruster,
  };
  // 位置と大きさは調整値から取る
  std::array<PartSpec, kPartCount> specs;
  for (int i = 0; i < kPartCount; ++i) {
    specs[i] = {kRoles[i], config_.partPositions[i], config_.partHalfSizes[i]};
  }
  return specs;
}

void FloatingFortress::Initialize(Engine::Object3dRenderer *renderer,
                                  const RailCamera *railCamera,
                                  const std::vector<Engine::Vector3> &path,
                                  float spawnT, float pathSeconds,
                                  std::optional<float> heading) {
  path_ = path;
  railCamera_ = railCamera;
  spawnT_ = spawnT;
  pathSpanT_ = (std::max)(pathSeconds * kPathTPerSecond_, kMinPathSpanT);
  heading_ = heading;
  state_ = std::make_unique<FlyState>(*this);
  parts_.fill(nullptr);
  aliveParts_ = 0;

  root_ = std::make_unique<Engine::Object3d>();
  root_->Initialize(renderer);
  tilt_ = std::make_unique<Engine::Object3d>();
  tilt_->Initialize(renderer);
  tilt_->SetParent(root_.get());

  bodyBoxes_ = {{config_.bodyCenter, config_.bodyHalf},
                {config_.deckCenter, config_.deckHalf},
                {config_.turretMountCenter, config_.turretMountHalf}};
  boxes_.clear();
  for (const BodyBox &b : bodyBoxes_) {
    auto obj = std::make_unique<Engine::Object3d>();
    obj->Initialize(renderer);
    obj->SetModel(kBoxModelPath);
    obj->SetTranslation(b.center);
    obj->SetScale(b.halfSize * 2.0f);
    obj->SetColor(config_.bodyColor);
    obj->SetSpecularScale(0.0f);
    obj->SetParent(tilt_.get());
    boxes_.push_back(std::move(obj));
  }

  heldChunks_.clear();

  // 本体の箱ごとの割る数を決める。体積が一番大きい箱だけ、大きい箱用の数にする
  const BigEnemyDeath::Config &deathConfig = EffectManager::GetInstance()->GetDeathConfig();
  size_t largestIndex = 0;
  for (size_t i = 1; i < bodyBoxes_.size(); ++i) {
    const Engine::Vector3 &h = bodyBoxes_[i].halfSize;
    const Engine::Vector3 &largest = bodyBoxes_[largestIndex].halfSize;
    if (h.x * h.y * h.z > largest.x * largest.y * largest.z) {
      largestIndex = i;
    }
  }
  chunkSeedCounts_.assign(bodyBoxes_.size(), deathConfig.chunkSeedCount);
  chunkSeedCounts_[largestIndex] = deathConfig.chunkLargeSeedCount;

  // 大爆発で本体の箱を割る形を作っておく（同じ箱のモデル・同じ数なら作成済みなので何もしない）
  for (size_t i = 0; i < boxes_.size(); ++i) {
    FractureCache::GetInstance()->Prebuild(boxes_[i]->GetModel(), chunkSeedCounts_[i]);
  }

  if (!path_.empty()) {
    position_ = path_.front();
  }
  UpdateFly();
}

EnemyPart::Spec FloatingFortress::GetPartSpec(int index) const {
  const PartSpec spec = GetPartSpecs()[index];
  return {spec.role, spec.localPosition, spec.halfSize, config_.partColor};
}

void FloatingFortress::SetPart(int index, EnemyPart *part) {
  if (index < 0 || index >= kPartCount) {
    return;
  }
  if (!parts_[index] && part) {
    aliveParts_++;
  }
  parts_[index] = part;
}

Engine::Vector3 FloatingFortress::PathPoint(float u) const {
  const int n = static_cast<int>(path_.size()) - 1;
  if (n <= 0) {
    return path_.empty() ? Engine::Vector3{0.0f, 0.0f, 0.0f} : path_.front();
  }
  // 最後の点を過ぎたら、最後の 2 点を結ぶ向きにまっすぐ延ばす
  if (u > static_cast<float>(n)) {
    return path_[n] + (path_[n] - path_[n - 1]) * (u - static_cast<float>(n));
  }
  u = (std::max)(u, 0.0f);
  const int i = (std::min)(static_cast<int>(u), n - 1);
  const float t = u - static_cast<float>(i);
  // 両端の外側の点は、端の 2 点を結ぶ向きにまっすぐ延ばして作る
  const Engine::Vector3 p0 = i > 0 ? path_[i - 1] : path_[0] * 2.0f - path_[1];
  const Engine::Vector3 &p1 = path_[i];
  const Engine::Vector3 &p2 = path_[i + 1];
  const Engine::Vector3 p3 = i + 2 <= n ? path_[i + 2] : path_[n] * 2.0f - path_[n - 1];
  const float t2 = t * t;
  const float t3 = t2 * t;
  return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
          (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) *
         0.5f;
}

void FloatingFortress::Update() {
  if (std::unique_ptr<State> next = state_->Update()) {
    ChangeState(std::move(next));
  }
}

void FloatingFortress::ChangeState(std::unique_ptr<State> next) {
  state_ = std::move(next);
  state_->Enter();
}

bool FloatingFortress::IsFinished() const { return state_->IsFinished(); }

bool FloatingFortress::UpdateFly() {
  if (!railCamera_ || path_.empty()) {
    return false;
  }
  const float n = static_cast<float>(path_.size() - 1);
  const float u = (railCamera_->GetT() - spawnT_) / pathSpanT_ * n;

  // 道筋の終わりを過ぎたら、最後の向きにまっすぐ飛び続け、画面から外れたところで、残った部品と一緒に静かに消える
  // 画面に映ったままでも、終わりから config_.maxOverrunT 進んだら消す
  const float overrunT = railCamera_->GetT() - spawnT_ - pathSpanT_;
  if (u >= n && (!IsOnScreen() || overrunT >= config_.maxOverrunT)) {
    for (EnemyPart *&part : parts_) {
      if (part) {
        part->Vanish();
        part = nullptr;
      }
    }
    aliveParts_ = 0;
    return true;
  }

  const Engine::Vector3 next = PathPoint(u);
  if (hasPosition_) {
    velocity_ = (next - position_) * (1.0f / kFrameTime_);
  }
  position_ = next;
  hasPosition_ = true;

  if (heading_) {
    yaw_ = *heading_;
  } else {
    const Engine::Vector3 d = PathPoint(u + kHeadingStep_) - PathPoint(u - kHeadingStep_);
    if (std::abs(d.x) + std::abs(d.z) > kHeadingEpsilon) {
      yaw_ = std::atan2(d.x, d.z);
    }
  }

  // 頭上を過ぎたら、砲座が撃ってよくなる
  CheckPassOver();

  UpdateTilt();
  EmitThrusterFlames();
  BuildFrame();
  return false;
}

void FloatingFortress::FollowPathAfterDeath() {
  deadTime_ += kFrameTime_;
  const bool isFalling = state_->IsFalling();
  if (isFalling) {
    fallTime_ += kFrameTime_;
    deadTiltRate_ = (std::min)(deadTiltRate_ + kFrameTime_ / config_.deadTiltSeconds, 1.0f);
  }

  // カメラの t ではなく自分の時計で道筋を進む。割れ始めてからは推力を失い、進む速さが減っていく
  const float thrust = isFalling ? std::exp(-config_.deadThrustLossRate * fallTime_) : 1.0f;
  AdvanceDeadPath(deadPathU_, deadPathHeight_, thrust, kFrameTime_);

  // 横の位置は道筋の上に置き、高さは道筋の上の高さから、割れ始めてから重力で落ちた分だけ下げる
  const float fallDepth = isFalling ? 0.5f * config_.deadGravity * fallTime_ * fallTime_ : 0.0f;
  const Engine::Vector3 onPath = PathPoint(deadPathU_);
  const Engine::Vector3 next = {onPath.x, deadPathHeight_ - fallDepth, onPath.z};
  velocity_ = (next - position_) * (1.0f / kFrameTime_);
  position_ = next;

  // 向きを、横に動く向きへだんだん回す
  const float horizontalSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
  if (horizontalSpeed > config_.deadTurnMinSpeed) {
    yaw_ = Engine::LerpAngle(yaw_, std::atan2(velocity_.x, velocity_.z), config_.deadTurnFollow);
  }

  // 傾きの目標を、倒されたときの傾きから落ちる向きの傾きへ傾いた割合だけ寄せ、左右と前後のふらつきを足す
  targetRoll_ = deadRollStart_ + (deadRollBase_ - deadRollStart_) * deadTiltRate_ +
                config_.deadWobbleRoll * std::sin(Engine::kTwoPi * config_.deadWobbleRollHz * deadTime_);
  targetPitch_ = deadPitchStart_ + (config_.fallPitch - deadPitchStart_) * deadTiltRate_ +
                 config_.deadWobblePitch * std::sin(Engine::kTwoPi * config_.deadWobblePitchHz * deadTime_);

  // 割れ目が走る間は、走った割合に合わせて大きくなる震えを、見た目の位置と傾きにだけ足す
  const float crackSeconds = EffectManager::GetInstance()->GetDeathConfig().crackSeconds;
  if (isFalling && fallTime_ < crackSeconds) {
    const float amount = fallTime_ / (std::max)(crackSeconds, kMinCrackSeconds);
    const float phase = Engine::kTwoPi * config_.crackShakeHz * fallTime_;
    // 3 つの向きと 2 つの傾きで、周期と始まりをずらす
    shakeOffset_ = Engine::Vector3{std::sin(phase), std::sin(phase * kShakeRateY + kShakePhaseY),
                           std::sin(phase * kShakeRateZ + kShakePhaseZ)} *
                   (config_.crackShakeDistance * amount);
    shakeRoll_ = config_.crackShakeAngle * amount * std::sin(phase * kShakeRollRate + kShakeRollPhase);
    shakePitch_ = config_.crackShakeAngle * amount * std::sin(phase * kShakePitchRate + kShakePitchPhase);
  } else {
    shakeOffset_ = {0.0f, 0.0f, 0.0f};
    shakeRoll_ = 0.0f;
    shakePitch_ = 0.0f;
  }
  UpdateTilt();
  BuildFrame();
  BuildDeathBoxes();
}

void FloatingFortress::AdvanceDeadPath(float &u, float &height, float thrust, float dt) const {
  const float n = static_cast<float>(path_.size() - 1);
  const float uPerSecond = kPathTPerSecond_ / pathSpanT_ * n; // 生きている間に 1 秒に進む道筋の点の番号

  // 今いる所での、道筋自身の水平の速さ（m/秒）
  const Engine::Vector3 d = PathPoint(u + kHeadingStep_) - PathPoint(u - kHeadingStep_);
  const float pathSpeed = std::sqrt(d.x * d.x + d.z * d.z) / (2.0f * kHeadingStep_) * uPerSecond;

  // 上限を決めたあと、道筋自身が上限より速い所では、上限の速さになるよう進む番号を減らす
  const float rate =
      hasDeadSpeedLimit_ && pathSpeed > deadSpeedLimit_ ? deadSpeedLimit_ / pathSpeed : 1.0f;
  u += uPerSecond * rate * thrust * dt;

  // 道筋が今より下る所だけ下げる
  // 頭上を過ぎる前は道筋の高さに乗り、過ぎてからは道筋が下る所だけ下げる
  height = hasPassedOver_ ? (std::min)(height, PathPoint(u).y) : PathPoint(u).y;
}

void FloatingFortress::BuildDeathBoxes() {
  // 箱のモデルの拡大は除き、回転と位置だけにする
  deathBoxes_.clear();
  for (size_t i = 0; i < bodyBoxes_.size(); ++i) {
    FractureDebris *chunks = i < heldChunks_.size() ? heldChunks_[i].get() : nullptr;
    deathBoxes_.push_back({Engine::Multiply(Engine::MakeTranslateMatrix(bodyBoxes_[i].center), frame_),
                           bodyBoxes_[i].halfSize, chunks});
  }
}

void FloatingFortress::CheckPassOver() {
  const Engine::Vector3 toFortress = position_ - railCamera_->GetRailPosition();
  if (Engine::Dot(toFortress, railCamera_->GetRailForward()) < config_.passOverDistance) {
    hasPassedOver_ = true;
  }
}

bool FloatingFortress::UpdateEnduring() {
  FollowPathAfterDeath();
  death_.UpdateDamage(deathBoxes_, velocity_);

  // 頭上を過ぎる前に倒されたら、道筋のまま頭上を抜ける。耐えた時間は頭上を過ぎてから数える
  if (railCamera_) {
    CheckPassOver();
  }
  if (!hasPassedOver_) {
    return false;
  }
  enduringTimer_ += kFrameTime_;

  // 頭上を過ぎて初めて見える位置に入ったら、そのときの水平の速さを、これから先に進む速さの上限にする
  if (!hasDeadSpeedLimit_ && IsInDeathView()) {
    const float speed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
    deadSpeedLimit_ = (std::max)(speed, config_.deadSpeedMin);
    hasDeadSpeedLimit_ = true;
  }

  // 頭上を過ぎてから下限の時間を耐えたあと、見える位置に来て大爆発まで本体がカメラに近づきすぎないか、道筋の終わりを過ぎたら割れ始める
  // そうならなくても、頭上を過ぎてから耐える時間の上限を過ぎたら割れ始める
  const float n = static_cast<float>(path_.size() - 1);
  const bool hasEnduredEnough = enduringTimer_ >= config_.minEnduringSeconds;
  return (hasEnduredEnough && ((IsInDeathView() && KeepsClearOfCamera()) || deadPathU_ >= n)) ||
         enduringTimer_ >= config_.maxEnduringSeconds;
}

bool FloatingFortress::UpdateDying() {
  FollowPathAfterDeath();
  const Engine::Vector3 cameraPosition = railCamera_ ? railCamera_->GetTranslate() : position_;
  death_.Update(frame_, deathBoxes_, velocity_, cameraPosition);

  // 大爆発を、砦の出来事としてシーンへ伝える（ヒットストップは倒された瞬間に伝えてある）
  for (BigEnemyDeath::Event event : death_.TakeEvents()) {
    if (event == BigEnemyDeath::Event::Blast) {
      Engine::SoundManager::GetInstance()->PlaySE("boss_explosion");
      ReleaseChunks();
      events_.push_back(Event::Exploded);
    }
  }
  return death_.IsFinished();
}

bool FloatingFortress::KeepsClearOfCamera() const {
  if (!railCamera_) {
    return true;
  }
  const BigEnemyDeath::Config &config = EffectManager::GetInstance()->GetDeathConfig();
  const float cameraTPerSecond = railCamera_->GetCurrentSpeed();
  const int releaseFrame = static_cast<int>(std::round(config.crackSeconds / kFrameTime_));

  // 割れ始めてから大爆発までの本体の位置を、毎フレームの動きと同じ計算で求め、その時のカメラとの距離を確かめる
  float u = deadPathU_;
  float height = deadPathHeight_;
  for (int f = 0; f <= releaseFrame; ++f) {
    const float s = static_cast<float>(f) * kFrameTime_;
    if (f > 0) {
      AdvanceDeadPath(u, height, std::exp(-config_.deadThrustLossRate * s), kFrameTime_);
    }
    const Engine::Vector3 onPath = PathPoint(u);
    const Engine::Vector3 body = {onPath.x, height - 0.5f * config_.deadGravity * s * s, onPath.z};
    Engine::Vector3 camera = railCamera_->CalcPosition(railCamera_->GetT() + cameraTPerSecond * s);
    camera.y += RailCamera::kRailHeight_;
    if (Engine::Length(body - camera) < config_.deathMinClearance) {
      return false;
    }
  }
  return true;
}

bool FloatingFortress::IsInDeathView() const {
  if (!railCamera_) {
    return true;
  }
  // カメラから見た奥行きが足りなければ、まだ近すぎる
  const Engine::Vector3 inView = Engine::TransformPoint(position_, railCamera_->GetViewMatrix());
  if (inView.z < config_.deathViewDistance) {
    return false;
  }
  // 中心が画面のふちから config_.deathViewMarginUV より内側にあるか
  const Engine::Vector2 uv = EffectManager::WorldToScreenUV(position_, railCamera_);
  return uv.x >= config_.deathViewMarginUV && uv.x <= 1.0f - config_.deathViewMarginUV &&
         uv.y >= config_.deathViewMarginUV && uv.y <= 1.0f - config_.deathViewMarginUV;
}

bool FloatingFortress::IsOnScreen() const {
  if (!railCamera_) {
    return true;
  }
  const Engine::Matrix4x4 &viewProjection = railCamera_->GetViewProjectionMatrix();
  // 点を画面の座標（w で割る前）に直し、w が正で x と y が -w から w の間なら画面の中
  const auto isInside = [&](const Engine::Vector3 &p) {
    const auto &m = viewProjection.m;
    const float x = p.x * m[0][0] + p.y * m[1][0] + p.z * m[2][0] + m[3][0];
    const float y = p.x * m[0][1] + p.y * m[1][1] + p.z * m[2][1] + m[3][1];
    const float w = p.x * m[0][3] + p.y * m[1][3] + p.z * m[2][3] + m[3][3];
    return w > 0.0f && std::abs(x) <= w && std::abs(y) <= w;
  };
  if (isInside(position_)) {
    return true;
  }
  // 中心から config_.screenExitHalf の箱の 8 つの角
  for (int i = 0; i < kBoxCornerCount; ++i) {
    const Engine::Vector3 corner = {(i & 1) ? config_.screenExitHalf : -config_.screenExitHalf,
                            (i & 2) ? config_.screenExitHalf : -config_.screenExitHalf,
                            (i & 4) ? config_.screenExitHalf : -config_.screenExitHalf};
    if (isInside(position_ + corner)) {
      return true;
    }
  }
  return false;
}

void FloatingFortress::UpdateTilt() {
  roll_ += (targetRoll_ - roll_) * config_.tiltFollow;
  pitch_ += (targetPitch_ - pitch_) * config_.tiltFollow;
}

void FloatingFortress::BuildFrame() {
  // 震えは見た目の位置と傾きにだけ足し、動きの計算（位置と速さ）には入れない
  const Engine::Vector3 shownPosition = position_ + shakeOffset_;
  const float shownPitch = pitch_ + shakePitch_;
  const float shownRoll = roll_ + shakeRoll_;
  root_->SetTranslation(shownPosition);
  root_->SetRotation({0.0f, yaw_, 0.0f});
  tilt_->SetRotation({shownPitch, 0.0f, shownRoll});
  frame_ = Engine::Multiply(Engine::MakeAffineMatrix(Engine::Vector3{1.0f, 1.0f, 1.0f}, Engine::Vector3{shownPitch, 0.0f, shownRoll},
                                     Engine::Vector3{0.0f, 0.0f, 0.0f}),
                    Engine::MakeAffineMatrix(Engine::Vector3{1.0f, 1.0f, 1.0f}, Engine::Vector3{0.0f, yaw_, 0.0f},
                                     shownPosition));
  UpdateTransform();
}

void FloatingFortress::UpdateTransform() {
  if (!root_) {
    return;
  }
  root_->Update();
  tilt_->Update();
  for (auto &box : boxes_) {
    box->Update();
  }
}

void FloatingFortress::Draw() {
  if (state_->IsFinished() || !death_.IsBodyVisible()) {
    return;
  }
  // 死亡演出が始まったら、本体の箱の代わりにつかんでいる塊を描く
  if (death_.IsStarted()) {
    for (auto &chunks : heldChunks_) {
      if (chunks) {
        chunks->Draw3D();
      }
    }
    return;
  }
  for (auto &box : boxes_) {
    box->Draw();
  }
}

void FloatingFortress::AppendOccluders(std::vector<Engine::Matrix4x4> &worldToBoxes) const {
  if (state_->IsFinished() || !death_.IsBodyVisible()) {
    return;
  }
  // 箱のモデルは -0.5〜0.5 の立方体なので、箱のワールド行列の逆のあとに 2 倍して -1〜1 にそろえる
  const Engine::Matrix4x4 toUnitCube = Engine::MakeScaleMatrix({2.0f, 2.0f, 2.0f});
  for (const BodyBox &b : bodyBoxes_) {
    const Engine::Matrix4x4 boxWorld = Engine::Multiply(
        Engine::MakeAffineMatrix(b.halfSize * 2.0f, Engine::Vector3{0.0f, 0.0f, 0.0f}, b.center), frame_);
    worldToBoxes.push_back(Engine::Multiply(Engine::Inverse(boxWorld), toUnitCube));
  }
}

Engine::Vector3 FloatingFortress::GetPartRotation(int) const {
  return {pitch_, yaw_, roll_};
}

bool FloatingFortress::CanPartFire() const { return state_->CanPartsFire(); }

void FloatingFortress::OnPartDestroyed(int index) {
  if (index < 0 || index >= kPartCount || !parts_[index]) {
    return;
  }
  parts_[index] = nullptr;
  aliveParts_--;

  // 気嚢が壊れたら、その側へ傾く（右が下がるのは z 回転の負、前が下がるのは x 回転の正）
  const PartSpec spec = GetPartSpecs()[index];
  if (spec.role == EnemyPart::Role::Balloon) {
    targetRoll_ -= (spec.localPosition.x > 0.0f ? 1.0f : -1.0f) * config_.balloonRoll;
    targetPitch_ += (spec.localPosition.z > 0.0f ? 1.0f : -1.0f) * config_.balloonPitch;
  }

  // 全部壊れたら、今の状態に知らせ、次の状態が返ってきたら入れ替える
  if (aliveParts_ <= 0) {
    if (std::unique_ptr<State> next = state_->OnAllPartsDestroyed(spec.localPosition)) {
      ChangeState(std::move(next));
    }
  }
}

void FloatingFortress::BeginEnduring(const Engine::Vector3 &lastPartPosition) {
  deadRollStart_ = targetRoll_;
  deadPitchStart_ = targetPitch_;
  deadRollBase_ = (targetRoll_ < 0.0f ? -1.0f : 1.0f) * config_.fallRoll;
  deadTiltRate_ = 0.0f;
  deadTime_ = 0.0f;
  fallTime_ = 0.0f;
  deadPathU_ = (railCamera_->GetT() - spawnT_) / pathSpanT_ * static_cast<float>(path_.size() - 1);
  deadPathHeight_ = PathPoint(deadPathU_).y;
  hasDeadSpeedLimit_ = false;
  enduringTimer_ = 0.0f;
  lastPartPosition_ = lastPartPosition;
  events_.push_back(Event::Killed);
}

void FloatingFortress::StartDeath(const Engine::Vector3 &lastPartPosition) {
  // 本体の箱それぞれで、部品の位置を箱の中へ押し込んだ点（箱の表面で一番近い点）を求め、一番近い箱の点を使う
  float bestDistance = (std::numeric_limits<float>::max)();
  Engine::Vector3 bestPoint = lastPartPosition;
  Engine::Vector3 bestNormal = {0.0f, 1.0f, 0.0f};
  for (const BodyBox &b : bodyBoxes_) {
    const Engine::Vector3 local = lastPartPosition - b.center;
    const Engine::Vector3 clamped = {std::clamp(local.x, -b.halfSize.x, b.halfSize.x),
                             std::clamp(local.y, -b.halfSize.y, b.halfSize.y),
                             std::clamp(local.z, -b.halfSize.z, b.halfSize.z)};
    const Engine::Vector3 outside = local - clamped;
    const float distance = Engine::Length(outside);
    if (distance >= bestDistance) {
      continue;
    }
    bestDistance = distance;
    bestPoint = clamped + b.center;
    // 外向きは、箱からはみ出した量が一番大きい軸の面の向き
    const Engine::Vector3 a = {std::abs(outside.x), std::abs(outside.y), std::abs(outside.z)};
    if (a.x >= a.y && a.x >= a.z && a.x > 0.0f) {
      bestNormal = {outside.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f};
    } else if (a.y >= a.z && a.y > 0.0f) {
      bestNormal = {0.0f, outside.y > 0.0f ? 1.0f : -1.0f, 0.0f};
    } else if (a.z > 0.0f) {
      bestNormal = {0.0f, 0.0f, outside.z > 0.0f ? 1.0f : -1.0f};
    } else {
      bestNormal = {0.0f, 1.0f, 0.0f};
    }
  }
  BreakIntoChunks();
  death_.Start(bestPoint, bestNormal);
}

std::vector<FloatingFortress::Event> FloatingFortress::TakeEvents() {
  std::vector<Event> events;
  events.swap(events_);
  return events;
}

void FloatingFortress::EmitThrusterFlames() {
  if (Engine::Length(velocity_) < config_.thrustSpeed) {
    flameTimer_ = 0;
    return;
  }
  if (flameTimer_-- > 0) {
    return;
  }
  flameTimer_ = config_.flameInterval;
  const auto &specs = GetPartSpecs();
  for (int i = 0; i < kPartCount; ++i) {
    if (specs[i].role != EnemyPart::Role::Thruster || !parts_[i]) {
      continue;
    }
    EmitThrusterFlame(i);
  }
}

void FloatingFortress::EmitThrusterFlame(int index) {
  const PartSpec spec = GetPartSpecs()[index];
  const Engine::Vector3 local =
      spec.localPosition + Engine::Vector3{0.0f, 0.0f, -(spec.halfSize.z + config_.flameBack)};
  EffectManager::GetInstance()->PlayEffect(EffectType::HitSpark, Engine::TransformPoint(local, frame_),
                                           config_.flameColor, config_.flameScale);
}

void FloatingFortress::BreakIntoChunks() {
  heldChunks_.clear();
  Engine::Object3dRenderer *renderer = PrefabManager::GetInstance()->GetObject3dRenderer();
  if (!renderer) {
    return;
  }
  const BigEnemyDeath::Config &config = EffectManager::GetInstance()->GetDeathConfig();

  // 塊の外側は体の色、割れ口は火の色に光らせる（割れ目が開くにつれて明るくなる）
  FractureDebris::Look look;
  look.color = {config_.bodyColor.x * config.chunkColorRate, config_.bodyColor.y * config.chunkColorRate,
                config_.bodyColor.z * config.chunkColorRate, config_.bodyColor.w};
  look.capGlowColor = Engine::Vector4{config.chunkCapColor.x * config.chunkCapIntensity,
                              config.chunkCapColor.y * config.chunkCapIntensity,
                              config.chunkCapColor.z * config.chunkCapIntensity, 1.0f};

  // 放したあとの飛び方
  FractureDebris::Params params;
  params.explosionSpeed = config.chunkSpeed;
  params.gravity = {0.0f, -config.chunkGravity, 0.0f};
  params.maxAngularSpeed = config.chunkSpin;
  params.lifetime = config.chunkLifetime;
  params.drag = config.chunkDrag;

  // 放したあとの燃え方（割れ口は暗く冷め、割れ口から炎と黒煙を出す）
  FractureDebris::Burning burning;
  burning.coolSeconds = config.chunkCoolSeconds;
  burning.cooledColor = {(*look.capGlowColor).x * config.chunkCooledRate,
                         (*look.capGlowColor).y * config.chunkCooledRate,
                         (*look.capGlowColor).z * config.chunkCooledRate, 1.0f};
  burning.flameRate = config.chunkFlameRate;
  burning.smokeRate = config.chunkSmokeRate;
  burning.trailInherit = config.chunkTrailInherit;

  // 箱ごとに、箱の今の位置・向きへ、箱の大きさで塊を並べる（割れる形がなければその箱は nullptr）
  for (size_t i = 0; i < bodyBoxes_.size(); ++i) {
    const FracturePieceSet *pieceSet =
        FractureCache::GetInstance()->Find(boxes_[i]->GetModel(), chunkSeedCounts_[i]);
    if (!pieceSet) {
      heldChunks_.push_back(nullptr);
      continue;
    }
    heldChunks_.push_back(std::make_unique<FractureDebris>(
        renderer, *pieceSet, Engine::Multiply(Engine::MakeTranslateMatrix(bodyBoxes_[i].center), frame_),
        bodyBoxes_[i].halfSize * 2.0f, look, params));
    heldChunks_.back()->SetBurning(burning);
  }
}

void FloatingFortress::ReleaseChunks() {
  // 放した塊は ActorManager に渡し、寿命まで飛ばしてもらう
  for (auto &chunks : heldChunks_) {
    if (!chunks) {
      continue;
    }
    chunks->Release(velocity_);
    Engine::ActorManager::GetInstance()->AddActor(std::move(chunks));
  }
  heldChunks_.clear();
}
