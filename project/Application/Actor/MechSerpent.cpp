#include "Actor/MechSerpent.h"
#include "Actor/InterceptCue.h"
#include "Actor/Player.h"
#include "Audio/SoundManager.h"
#include "Camera/RailCamera.h"
#include "Effect/EffectManager.h"
#include "Framework/ConfigValue.h"
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include <algorithm>
#include <cmath>

namespace {
const std::string kBoxModelPath = "__builtin_box";                 // エンジン組み込みの一辺 1 の箱
constexpr Engine::Vector3 kWorldUp = {0.0f, 1.0f, 0.0f};
// 機械の大蛇の調整値のファイル
const char *const kSerpentConfigPath = "resources/config/SerpentConfig.json";
// ゼロ割防止用の最小通過秒数
constexpr float kMinPathSeconds = 1e-3f;
// 弧長補間のゼロ割防止しきい値
constexpr float kArcSpanEpsilon = 1e-5f;
// 区間を作るための最小点数
constexpr size_t kMinPathPoints = 2;
// 死亡時火花ランダム用ハッシュソルト
constexpr unsigned int kDyingSparkHashSalt = 99;
// 進行方向ベクトルのゼロ判定しきい値
constexpr float kHeadingEpsilon = 1e-4f;
// 節間方向・外側ベクトルのゼロ判定しきい値
constexpr float kSegmentDirEpsilon = 1e-3f;
// 死亡時揺れ用ハッシュの 3 軸分のストライド
constexpr int kShakeHashStride = 3;
} // namespace

MechSerpent::Config MechSerpent::config_;

void MechSerpent::LoadConfig() { LoadConfigFile(kSerpentConfigPath, config_); }

void MechSerpent::DrawConfigImGui() { ::DrawConfigImGui(kSerpentConfigPath, config_); }

//=======================
// 状態
//=======================

/// <summary>
/// 状態の基底クラス。毎フレームの動きと次の状態を決め、大蛇の今の様子に答える
/// </summary>
class MechSerpent::State {
public:
  explicit State(MechSerpent &serpent) : serpent_(serpent) {}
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
  /// 光る節を全部撃たれた。次の状態へ移るなら、その状態を返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<State> OnAllCoresDestroyed() { return nullptr; }

  /// <summary>
  /// 光る節の色と大きさを更新する
  /// </summary>
  virtual void UpdateGlow() {}

  /// <summary>
  /// 前触れの間に、壁が揺れたと知らせるか
  /// </summary>
  virtual bool RumblesWall() const { return false; }

  /// <summary>
  /// 体の節をがたがた揺らすか
  /// </summary>
  virtual bool ShakesSegments() const { return false; }

  /// <summary>
  /// 光る節を撃てるか
  /// </summary>
  virtual bool ArePartsActive() const { return false; }

  /// <summary>
  /// 壁の穴へ潜り終えた・爆発し終えたか
  /// </summary>
  virtual bool IsFinished() const { return false; }

protected:
  MechSerpent &GetSerpent() const { return serpent_; }

private:
  MechSerpent &serpent_;
};

/// <summary>
/// 終わり。何もしない
/// </summary>
class MechSerpent::FinishedState : public MechSerpent::State {
public:
  using State::State;
  bool IsFinished() const override { return true; }
};

/// <summary>
/// 最後の見せ場で倒された。揺れて電気をまとい、尾から頭へ爆発し終えたら終わりへ
/// </summary>
class MechSerpent::DyingState : public MechSerpent::State {
public:
  using State::State;

  void Enter() override { GetSerpent().StartDying(); }

  std::unique_ptr<State> Update() override {
    if (GetSerpent().UpdateDying()) {
      return std::make_unique<FinishedState>(GetSerpent());
    }
    return nullptr;
  }

  bool ShakesSegments() const override { return true; }
};

/// <summary>
/// 道筋の残りを這って壁の穴へ潜る。尾まで潜ったら終わりへ
/// </summary>
class MechSerpent::LeaveState : public MechSerpent::State {
public:
  using State::State;

  void Enter() override { GetSerpent().BeginLeave(); }

  std::unique_ptr<State> Update() override {
    if (GetSerpent().UpdateLeave()) {
      return std::make_unique<FinishedState>(GetSerpent());
    }
    return nullptr;
  }
};

/// <summary>
/// 溜めが止まった・電撃を撃った直後の間。間が過ぎたら去る
/// </summary>
class MechSerpent::ResultState : public MechSerpent::State {
public:
  using State::State;

  std::unique_ptr<State> Update() override {
    if (GetSerpent().stateTimer_ >= config_.resultSeconds) {
      return std::make_unique<LeaveState>(GetSerpent());
    }
    return nullptr;
  }
};

/// <summary>
/// 止まって溜める。溜め終えたら電撃を撃って間へ、光る節を全部撃たれたら溜めが止まる（最後の見せ場の出番はその場で倒れる）
/// </summary>
class MechSerpent::ChargeState : public MechSerpent::State {
public:
  using State::State;

  void Enter() override { GetSerpent().StartCharge(); }

  std::unique_ptr<State> Update() override {
    if (GetSerpent().UpdateCharge()) {
      return std::make_unique<ResultState>(GetSerpent());
    }
    return nullptr;
  }

  std::unique_ptr<State> OnAllCoresDestroyed() override {
    MechSerpent &serpent = GetSerpent();
    if (serpent.spec_.isFinal) {
      return std::make_unique<DyingState>(serpent);
    }
    serpent.StartFlinch();
    return std::make_unique<ResultState>(serpent);
  }

  void UpdateGlow() override { GetSerpent().UpdateChargeGlow(); }
  bool ArePartsActive() const override { return true; }
};

/// <summary>
/// 止まる所まで這う。止まる所に着いたら溜める
/// </summary>
class MechSerpent::ApproachState : public MechSerpent::State {
public:
  using State::State;

  std::unique_ptr<State> Update() override {
    if (GetSerpent().UpdateApproach()) {
      return std::make_unique<ChargeState>(GetSerpent());
    }
    return nullptr;
  }

  void UpdateGlow() override { GetSerpent().UpdateIdleGlow(); }
  bool RumblesWall() const override { return true; }
};

MechSerpent::MechSerpent() : state_(std::make_unique<ApproachState>(*this)) {}
MechSerpent::~MechSerpent() = default;

void MechSerpent::Initialize(Engine::Object3dRenderer *renderer, const RailCamera *railCamera, Player *player,
                             InterceptCue *cue, const std::vector<Engine::Vector3> &path, float spawnT,
                             float pathSeconds, const SerpentSpec &spec) {
  path_ = path;
  railCamera_ = railCamera;
  player_ = player;
  cue_ = cue;
  pathSeconds_ = (std::max)(pathSeconds, kMinPathSeconds);
  spec_ = spec;
  std::sort(spec_.coreSegments.begin(), spec_.coreSegments.end());
  state_ = std::make_unique<ApproachState>(*this);
  stateTimer_ = 0.0f;
  hasAppeared_ = false;
  events_.clear();
  explodedCount_ = 0;
  flinchTimer_ = 0.0f;
  lastRailT_ = railCamera_ ? railCamera_->GetT() : spawnT;
  headSeconds_ = (std::max)(lastRailT_ - spawnT, 0.0f) / kPathTPerSecond_;

  // 道筋の長さの表: 点の番号を細かく区切り、区切りごとの初めからの長さを足していく
  arcIndex_.clear();
  arcLength_.clear();
  const int pointCount = static_cast<int>(path_.size()) - 1;
  const int samples = (std::max)(pointCount, 1) * kArcSamplesPerPoint_;
  float length = 0.0f;
  Engine::Vector3 previous = PathPoint(0.0f);
  for (int k = 0; k <= samples; ++k) {
    const float u = static_cast<float>(k) / static_cast<float>(kArcSamplesPerPoint_);
    const Engine::Vector3 p = PathPoint(u);
    length += Engine::Length(p - previous);
    previous = p;
    arcIndex_.push_back(u);
    arcLength_.push_back(length);
  }

  // 部品: 光る節の核は、体の節の外側（カメラの側）の面に突き出た箱
  partSpecs_.clear();
  for (int segment : spec_.coreSegments) {
    if (segment < 0 || segment >= kSegmentCount) {
      continue;
    }
    const float half = segment == 0 ? config_.headHalf : config_.segmentHalf;
    partSpecs_.push_back({segment, EnemyPart::Role::Core, {0.0f, half + config_.coreHalf - config_.coreSink, 0.0f},
                          {config_.coreHalf, config_.coreHalf, config_.coreHalf}, config_.coreDimColor});
  }
  parts_.assign(partSpecs_.size(), nullptr);
  cueIds_.assign(partSpecs_.size(), 0);
  chargeFlashTimer_ = 0.0f;
  aliveCores_ = 0;

  for (int i = 0; i < kSegmentCount; ++i) {
    const float half = i == 0 ? config_.headHalf : config_.segmentHalf;
    auto obj = std::make_unique<Engine::Object3d>();
    obj->Initialize(renderer);
    obj->SetModel(kBoxModelPath);
    obj->SetScale({half * 2.0f, half * 2.0f, half * 2.0f});
    obj->SetColor(config_.bodyColor);
    obj->SetSpecularScale(0.0f);
    segments_[i] = std::move(obj);
    segmentForwards_[i] = {0.0f, 0.0f, 1.0f};
  }

  warnLamp_.reset();
  if (spec_.warnSeconds > 0.0f) {
    // 前触れの灯り: 出る所の壁の穴の中心から、壁の外へ少し出した薄い板
    const Engine::Vector3 outward = {std::sin(spec_.warnYaw), 0.0f, std::cos(spec_.warnYaw)};
    warnLamp_ = std::make_unique<Engine::Object3d>();
    warnLamp_->Initialize(renderer);
    warnLamp_->SetModel(kBoxModelPath);
    warnLamp_->SetTranslation(spec_.warnPoint + outward * config_.warnLampOut);
    warnLamp_->SetRotation({0.0f, spec_.warnYaw, 0.0f});
    warnLamp_->SetScale({config_.warnLampHalfX * 2.0f, config_.warnLampHalfY * 2.0f, config_.warnLampHalfZ * 2.0f});
    warnLamp_->SetSpecularScale(0.0f);
  }

  // 出たときにもう止まる所を過ぎていたら、止まる所から始める
  if (headSeconds_ >= spec_.stopSeconds) {
    headSeconds_ = spec_.stopSeconds;
  }
  PlaceSegments();
  BuildSegments();
}

EnemyPart::Spec MechSerpent::GetPartSpec(int index) const {
  const PartSpec &spec = partSpecs_[index];
  return {spec.role, spec.localPosition, spec.halfSize, spec.color};
}

void MechSerpent::SetPart(int index, EnemyPart *part) {
  if (index < 0 || index >= static_cast<int>(parts_.size())) {
    return;
  }
  if (!parts_[index] && part) {
    aliveCores_++;
  }
  parts_[index] = part;
  if (part) {
    part->SetBaseColor(config_.coreDimColor);
  }
}

Engine::Vector3 MechSerpent::PathPoint(float u) const {
  const int n = static_cast<int>(path_.size()) - 1;
  if (n <= 0) {
    return path_.empty() ? Engine::Vector3{0.0f, 0.0f, 0.0f} : path_.front();
  }
  u = std::clamp(u, 0.0f, static_cast<float>(n));
  const int i = (std::min)(static_cast<int>(u), n - 1);
  const float t = u - static_cast<float>(i);
  const Engine::Vector3 &p0 = path_[(std::max)(i - 1, 0)];
  const Engine::Vector3 &p1 = path_[i];
  const Engine::Vector3 &p2 = path_[i + 1];
  const Engine::Vector3 &p3 = path_[(std::min)(i + 2, n)];
  const float t2 = t * t;
  const float t3 = t2 * t;
  return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
          (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) *
         0.5f;
}

float MechSerpent::IndexAtLength(float length) const {
  if (arcLength_.empty() || length <= 0.0f) {
    return 0.0f;
  }
  if (length >= arcLength_.back()) {
    return arcIndex_.back();
  }
  // 長さの表から、length をはさむ 2 つの区切りを探して間を割る
  const auto it = std::upper_bound(arcLength_.begin(), arcLength_.end(), length);
  const size_t hi = static_cast<size_t>(it - arcLength_.begin());
  const size_t lo = hi - 1;
  const float span = arcLength_[hi] - arcLength_[lo];
  const float k = span > kArcSpanEpsilon ? (length - arcLength_[lo]) / span : 0.0f;
  return arcIndex_[lo] + (arcIndex_[hi] - arcIndex_[lo]) * k;
}

float MechSerpent::HeadLength(float seconds) const {
  if (arcLength_.size() < kMinPathPoints) {
    return 0.0f;
  }
  const int pointCount = static_cast<int>(path_.size()) - 1;
  // 秒数を点の番号に直し、長さの表の区切りの間を割る
  auto lengthAtIndex = [this](float u) {
    const float k = std::clamp(u * kArcSamplesPerPoint_, 0.0f, static_cast<float>(arcLength_.size() - 1));
    const size_t lo = (std::min)(static_cast<size_t>(k), arcLength_.size() - 2);
    const float f = k - static_cast<float>(lo);
    return arcLength_[lo] + (arcLength_[lo + 1] - arcLength_[lo]) * f;
  };
  const float u = (std::max)(seconds, 0.0f) / pathSeconds_ * static_cast<float>(pointCount);
  if (u <= static_cast<float>(pointCount)) {
    return lengthAtIndex(u);
  }
  // 道筋の終わりを過ぎたら、最後の点の間の速さのまま進む
  const float pointSeconds = pathSeconds_ / static_cast<float>(pointCount);
  const float endSpeed = (arcLength_.back() - lengthAtIndex(static_cast<float>(pointCount - 1))) / pointSeconds;
  return arcLength_.back() + (seconds - pathSeconds_) * endSpeed;
}

void MechSerpent::Update() {
  if (state_->IsFinished()) {
    return;
  }
  stateTimer_ += kFrameTime_;
  if (std::unique_ptr<State> next = state_->Update()) {
    ChangeState(std::move(next));
  }
  if (state_->IsFinished()) {
    return;
  }
  if (flinchTimer_ > 0.0f) {
    flinchTimer_ = (std::max)(flinchTimer_ - kFrameTime_, 0.0f);
    flinchClock_ += kFrameTime_;
  }
  if (!hasAppeared_ && headSeconds_ >= spec_.appearSeconds) {
    hasAppeared_ = true;
    events_.push_back(Event::Appeared);
  }
  UpdateWarn();
  BuildSegments();
  state_->UpdateGlow();
}

void MechSerpent::ChangeState(std::unique_ptr<State> next) {
  state_ = std::move(next);
  stateTimer_ = 0.0f;
  state_->Enter();
}

bool MechSerpent::IsFinished() const { return state_->IsFinished(); }

bool MechSerpent::UpdateApproach() {
  // レールが進んだ分だけ道筋を進む（巻き戻しはそのまま戻る）
  const float railT = railCamera_ ? railCamera_->GetT() : lastRailT_;
  headSeconds_ = (std::max)(headSeconds_ + (railT - lastRailT_) / kPathTPerSecond_, 0.0f);
  lastRailT_ = railT;
  if (headSeconds_ >= spec_.stopSeconds) {
    headSeconds_ = spec_.stopSeconds;
    PlaceSegments();
    return true;
  }
  PlaceSegments();
  return false;
}

void MechSerpent::StartCharge() {
  events_.push_back(Event::ChargeStarted);
  Engine::SoundManager::GetInstance()->PlaySE("boss_charge");
  // 溜め始め: 光る節が白く光り、火花が散る
  chargeFlashTimer_ = config_.chargeFlashSeconds;
  for (size_t i = 0; i < parts_.size(); ++i) {
    if (!parts_[i]) {
      continue;
    }
    EffectManager::GetInstance()->PlayEffect(EffectType::HitSpark, CorePosition(static_cast<int>(i)),
                                             config_.electricColor, config_.chargeSparkScale);
    if (cue_) {
      cueIds_[i] = cue_->AddMark();
    }
  }
}

bool MechSerpent::UpdateCharge() {
  if (stateTimer_ >= spec_.chargeSeconds) {
    FireZap();
    return true;
  }
  return false;
}

void MechSerpent::FireZap() {
  const Engine::Vector3 &head = segmentPositions_[0];
  if (spec_.wallZap) {
    // 予告: 頭から壁を伝って真下へ走る
    if (cue_) {
      cue_->PlayZap(head, head - kWorldUp * config_.wallZapLength);
    }
  } else if (aliveCores_ > 0 && player_) {
    // 残った光る節の数だけ自機へ電撃が走る。ダメージは決まりの上限まで
    const Engine::Vector3 target = player_->GetTransform().translate;
    if (cue_) {
      for (size_t i = 0; i < parts_.size(); ++i) {
        if (parts_[i]) {
          cue_->PlayZap(CorePosition(static_cast<int>(i)), target);
        }
      }
    }
    int damage = aliveCores_ * config_.damagePerLine;
    if (spec_.zapMax > 0) {
      damage = (std::min)(damage, spec_.zapMax);
    }
    player_->TakeDamage(damage);
  }
  Engine::SoundManager::GetInstance()->PlaySE("laser_shot");
  VanishParts();
}

void MechSerpent::StartFlinch() {
  flinchTimer_ = config_.flinchSeconds;
  Engine::SoundManager::GetInstance()->PlaySE("boss_counter");
}

void MechSerpent::BeginLeave() {
  if (spec_.isFinal) {
    events_.push_back(Event::Ended);
  }
}

bool MechSerpent::UpdateLeave() {
  // 道筋の残りを速く進み、尾まで道筋の終わりの先（壁の中）に入ったら終わる
  headSeconds_ += kFrameTime_ * config_.leaveRate;
  PlaceSegments();
  const float tailLength = HeadLength(headSeconds_) - static_cast<float>(kSegmentCount - 1) * config_.segmentSpacing;
  if (arcLength_.empty() || tailLength >= arcLength_.back()) {
    VanishParts();
    return true;
  }
  return false;
}

void MechSerpent::StartDying() {
  sparkTimer_ = 0.0f;
  explodedCount_ = 0;
  VanishParts();
}

bool MechSerpent::UpdateDying() {
  EffectManager *effects = EffectManager::GetInstance();
  const int alive = kSegmentCount - explodedCount_;

  // 残った節のどれかに電気の火花を出す
  sparkTimer_ -= kFrameTime_;
  if (sparkTimer_ <= 0.0f && alive > 0) {
    sparkTimer_ = config_.dyingSparkInterval;
    const unsigned int seed = static_cast<unsigned int>(stateTimer_ / kFrameTime_);
    const int segment = static_cast<int>((Engine::HashSigned(seed, kDyingSparkHashSalt) * 0.5f + 0.5f) * static_cast<float>(alive)) % alive;
    effects->PlayEffect(EffectType::HitSpark, segmentPositions_[segment], config_.electricColor, config_.dyingSparkScale);
  }

  // 尾から頭へ、決まった間で 1 節ずつ爆発する
  while (explodedCount_ < kSegmentCount &&
         stateTimer_ >= config_.dyingLead + config_.dyingStep * static_cast<float>(explodedCount_)) {
    const int segment = kSegmentCount - 1 - explodedCount_;
    const bool isHead = segment == 0;
    effects->PlayEffect(EffectType::EnemyDeath, segmentPositions_[segment], config_.explosionColor,
                        isHead ? config_.headExplosionScale : config_.explosionScale);
    if (isHead) {
      effects->PlayShockwave(segmentPositions_[segment]);
      Engine::SoundManager::GetInstance()->PlaySE("boss_explosion");
    } else {
      Engine::SoundManager::GetInstance()->PlaySE("enemy_destroy");
    }
    events_.push_back(isHead ? Event::HeadExploded : Event::SegmentExploded);
    explodedCount_++;
  }

  const float endSeconds = config_.dyingLead + config_.dyingStep * static_cast<float>(kSegmentCount - 1) + config_.dyingTail;
  if (explodedCount_ >= kSegmentCount && stateTimer_ >= endSeconds) {
    events_.push_back(Event::Ended);
    return true;
  }
  return false;
}

void MechSerpent::UpdateWarn() {
  if (!warnLamp_) {
    return;
  }
  warnClock_ += kFrameTime_;
  const float brightness = config_.warnPulseBase + config_.warnPulseRange * std::sin(warnClock_ * config_.warnPulseSpeed);
  warnLamp_->SetColor({config_.warnColor.x * brightness, config_.warnColor.y * brightness,
                       config_.warnColor.z * brightness, 1.0f});

  // 出るまでの間、決まった間隔で壁が揺れたと知らせる
  if (headSeconds_ < spec_.warnSeconds && state_->RumblesWall()) {
    warnShakeTimer_ -= kFrameTime_;
    if (warnShakeTimer_ <= 0.0f) {
      warnShakeTimer_ = config_.warnShakeInterval;
      events_.push_back(Event::WallRumbled);
    }
  }
}

void MechSerpent::PlaceSegments() {
  if (path_.size() < kMinPathPoints) {
    return;
  }
  const int pointCount = static_cast<int>(path_.size()) - 1;
  const Engine::Vector3 end = path_.back();
  const Engine::Vector3 endDir = Engine::SafeNormalize(path_.back() - path_[pointCount - 1]);
  const float endLength = arcLength_.empty() ? 0.0f : arcLength_.back();

  // 節 i は、頭から道筋の上を i × 間隔 だけ戻った所。道筋の終わりの先は、終わりの向きのまま伸ばす
  const float headLength = HeadLength(headSeconds_);
  for (int i = 0; i < kSegmentCount; ++i) {
    const float length = headLength - static_cast<float>(i) * config_.segmentSpacing;
    if (length > endLength) {
      segmentPositions_[i] = end + endDir * (length - endLength);
    } else {
      segmentPositions_[i] = PathPoint(IndexAtLength(length));
    }
  }

  // 向き: 頭は道筋の前後の点から、体の節は 1 つ前の節の方を向く
  if (headLength > endLength) {
    segmentForwards_[0] = endDir;
  } else {
    const float headIndex = IndexAtLength(headLength);
    const Engine::Vector3 headDir = PathPoint(headIndex + kHeadingStep_) - PathPoint(headIndex - kHeadingStep_);
    if (Engine::Length(headDir) > kHeadingEpsilon) {
      segmentForwards_[0] = Engine::Normalize(headDir);
    }
  }
  for (int i = 1; i < kSegmentCount; ++i) {
    const Engine::Vector3 toFront = segmentPositions_[i - 1] - segmentPositions_[i];
    segmentForwards_[i] = Engine::Length(toFront) > kSegmentDirEpsilon ? Engine::Normalize(toFront) : segmentForwards_[i - 1];
  }
}

void MechSerpent::BuildSegments() {
  const Engine::Vector3 eye = railCamera_ ? railCamera_->GetRailPosition() : Engine::Vector3{0.0f, 0.0f, 0.0f};
  const float flinch = flinchTimer_ / config_.flinchSeconds;
  const unsigned int shakeSeed = static_cast<unsigned int>(stateTimer_ / kFrameTime_);
  for (int i = 0; i < kSegmentCount; ++i) {
    const Engine::Vector3 &forward = segmentForwards_[i];

    // 節の外の向き: カメラの方を、前の向きに直角にしたもの
    Engine::Vector3 toEye = eye - segmentPositions_[i];
    toEye = toEye - forward * Engine::Dot(toEye, forward);
    if (Engine::Length(toEye) < kSegmentDirEpsilon) {
      toEye = kWorldUp - forward * Engine::Dot(kWorldUp, forward);
    }
    const Engine::Vector3 up = Engine::SafeNormalize(toEye);
    const Engine::Vector3 right = Engine::Cross(up, forward);

    // 溜めを止められた間は、頭から尾へ伝わる波で外の向きに揺れる
    const float wave = std::sin(flinchClock_ * config_.flinchFrequency - static_cast<float>(i) * config_.flinchWave);
    Engine::Vector3 position = segmentPositions_[i] + up * (config_.flinchAmplitude * wave * flinch);

    // 倒された間は、毎フレームばらばらの向きにがたがた揺れる
    if (state_->ShakesSegments()) {
      const int hashBase = i * kShakeHashStride;
      position = position + Engine::Vector3{Engine::HashSigned(shakeSeed, hashBase), Engine::HashSigned(shakeSeed, hashBase + 1),
                                    Engine::HashSigned(shakeSeed, hashBase + 2)} *
                                config_.dyingShake;
    }

    // 行は 右・外・前・位置（行ベクトルを掛ける向き）
    Engine::Matrix4x4 &frame = segmentFrames_[i];
    frame = Engine::MakeIdentity4x4();
    frame.m[0][0] = right.x;    frame.m[0][1] = right.y;    frame.m[0][2] = right.z;
    frame.m[1][0] = up.x;       frame.m[1][1] = up.y;       frame.m[1][2] = up.z;
    frame.m[2][0] = forward.x;  frame.m[2][1] = forward.y;  frame.m[2][2] = forward.z;
    frame.m[3][0] = position.x; frame.m[3][1] = position.y; frame.m[3][2] = position.z;

    // 同じ向きのオイラー角（MakeRotateMatrix は X → Y → Z の順に回す）
    segmentRotations_[i] = {std::atan2(up.z, forward.z), std::asin(std::clamp(-right.z, -1.0f, 1.0f)),
                            std::atan2(right.y, right.x)};

    segments_[i]->SetTranslation(position);
    segments_[i]->SetRotation(segmentRotations_[i]);
  }
  UpdateTransform();
}

void MechSerpent::UpdateIdleGlow() {
  // 溜める前は、核がゆっくり脈打つ
  idleClock_ += kFrameTime_;
  const float pulse = 0.5f + 0.5f * std::sin(idleClock_ * config_.idlePulseSpeed);
  for (EnemyPart *part : parts_) {
    if (part) {
      part->SetBaseColor(Engine::Lerp(config_.coreDimColor, config_.coreIdleColor, pulse));
    }
  }
}

void MechSerpent::UpdateChargeGlow() {
  // 光る節は頭の側から順に強まり、迎撃の合図の拍ごとに明るく膨らむ。鳴りっぱなしの間は白く焼けて膨らんだまま
  // 溜め始めの少しのあいだは白く光る
  const float charge = spec_.chargeSeconds > 0.0f ? std::clamp(stateTimer_ / spec_.chargeSeconds, 0.0f, 1.0f) : 1.0f;
  const float beat = cue_ ? cue_->GetBeat() : 0.0f;
  const bool isSteady = cue_ && cue_->IsSteady();
  chargeFlashTimer_ = (std::max)(chargeFlashTimer_ - kFrameTime_, 0.0f);
  const float flash = chargeFlashTimer_ / config_.chargeFlashSeconds;
  const int count = static_cast<int>(parts_.size());
  for (int i = 0; i < count; ++i) {
    if (!parts_[i]) {
      continue;
    }
    const float start = count > 1 ? config_.glowLead * static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f;
    const float glow = std::clamp((charge - start) / config_.glowRamp, 0.0f, 1.0f);
    Engine::Vector4 color = isSteady ? config_.coreWhiteHotColor
                             : Engine::Lerp(Engine::Lerp(config_.coreIdleColor, config_.coreGlowColor, glow), config_.coreBeatColor, beat);
    color = Engine::Lerp(color, config_.coreFlashColor, flash);
    parts_[i]->SetBaseColor(color);
    const float pulse = 1.0f + config_.coreBeatScale * (isSteady ? 1.0f : beat);
    parts_[i]->SetPulseScale(pulse);
    if (cue_ && cueIds_[i] != 0) {
      cue_->UpdateMark(cueIds_[i], CorePosition(i), partSpecs_[i].halfSize.x * pulse, spec_.chargeSeconds - stateTimer_);
    }
  }
}

Engine::Vector3 MechSerpent::GetCoreCenter() const {
  if (partSpecs_.empty()) {
    return segmentPositions_[0];
  }
  Engine::Vector3 sum = {0.0f, 0.0f, 0.0f};
  for (int i = 0; i < static_cast<int>(partSpecs_.size()); ++i) {
    sum = sum + CorePosition(i);
  }
  return sum * (1.0f / static_cast<float>(partSpecs_.size()));
}

Engine::Vector3 MechSerpent::CorePosition(int index) const {
  const PartSpec &spec = partSpecs_[index];
  return Engine::TransformPoint(spec.localPosition, segmentFrames_[spec.segment]);
}

void MechSerpent::UpdateTransform() {
  for (auto &segment : segments_) {
    if (segment) {
      segment->Update();
    }
  }
  if (warnLamp_) {
    warnLamp_->Update();
  }
}

void MechSerpent::Draw() {
  if (state_->IsFinished()) {
    return;
  }
  // 倒された後は、爆発し終えた尾の側の節を描かない
  const int visible = kSegmentCount - explodedCount_;
  for (int i = 0; i < visible; ++i) {
    segments_[i]->Draw();
  }
  // 前触れの灯りは、出るまでの間と出てから少しのあいだ点く
  if (warnLamp_ && headSeconds_ < spec_.warnSeconds + config_.warnLinger) {
    warnLamp_->Draw();
  }
}

std::vector<MechSerpent::Event> MechSerpent::TakeEvents() {
  std::vector<Event> events;
  events.swap(events_);
  return events;
}

const Engine::Matrix4x4 &MechSerpent::GetPartFrame(int index) const {
  if (index < 0 || index >= static_cast<int>(partSpecs_.size())) {
    return segmentFrames_[0];
  }
  return segmentFrames_[partSpecs_[index].segment];
}

Engine::Vector3 MechSerpent::GetPartRotation(int index) const {
  if (index < 0 || index >= static_cast<int>(partSpecs_.size())) {
    return segmentRotations_[0];
  }
  return segmentRotations_[partSpecs_[index].segment];
}

bool MechSerpent::IsPartActive(int index) const {
  (void)index;
  return state_->ArePartsActive();
}

void MechSerpent::OnPartDestroyed(int index) {
  if (index < 0 || index >= static_cast<int>(parts_.size()) || !parts_[index]) {
    return;
  }
  parts_[index] = nullptr;
  aliveCores_--;
  if (cue_ && cueIds_[index] != 0) {
    cue_->BreakMark(cueIds_[index]);
    cueIds_[index] = 0;
  }
  EffectManager::GetInstance()->PlayEffect(EffectType::HitSpark,
                                           CorePosition(index),
                                           config_.sparkColor, config_.coreSparkScale);

  // 光る節を全部撃たれたら、今の状態に知らせ、次の状態が返ってきたら入れ替える
  if (aliveCores_ <= 0) {
    if (std::unique_ptr<State> next = state_->OnAllCoresDestroyed()) {
      ChangeState(std::move(next));
    }
  }
}

void MechSerpent::VanishParts() {
  for (size_t i = 0; i < parts_.size(); ++i) {
    if (parts_[i]) {
      parts_[i]->Vanish();
      parts_[i] = nullptr;
    }
    if (cue_ && cueIds_[i] != 0) {
      cue_->RemoveMark(cueIds_[i]);
      cueIds_[i] = 0;
    }
  }
  aliveCores_ = 0;
}
