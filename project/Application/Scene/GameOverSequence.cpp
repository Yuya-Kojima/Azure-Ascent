#include "GameOverSequence.h"
#include "Core/GameTime.h"
#include "Framework/JsonFile.h"
#include "Math/MathUtil.h"
#include "CaptionCard.h"
#include "Camera/GameCamera.h"
#include "Camera/RailCamera.h"
#include "Core/WindowSystem.h"
#include "Sprite/Sprite.h"
#include "../../externals/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <numbers>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace {
// 調整値の保存先
const char *const kConfigDirectory = "resources/config";
const char *const kConfigPath = "resources/config/GameOverConfig.json";
// 使う一打ちの数の JSON のキー
const char *const kBeatCountKey = "beatCount";

// 1フレームの時間（秒）
const float kFrameSec = Engine::kFixedDeltaTime;
// 真上
const Engine::Vector3 kWorldUp = {0.0f, 1.0f, 0.0f};
// UV は画像全体をそのまま使う
const Engine::Transform kUvTransform = {
    {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};

/// <summary>
/// 「GAME OVER」のカードの画像（時刻・置き場所・線の色は GameOverSequence の調整値で入れる）
/// </summary>
CaptionCard::Settings MakeGameOverCardSettings() {
  CaptionCard::Settings settings;
  settings.upperPath = "resources/UI/GameOver/gameover_title.png";
  settings.lowerPath = "resources/UI/GameOver/gameover_result.png";
  return settings;
}

/// <summary>
/// 落ちる速さの上限を 1 としたときの、動きの時間 motionTime までに下がった距離
/// 速さは accelSec かけて 0 から上限まで一定の割合で上がり、そのあとは一定
/// </summary>
float UnitFallDistance(float motionTime, float accelSec) {
  if (motionTime <= 0.0f) {
    return 0.0f;
  }
  if (accelSec <= 0.0f) {
    return motionTime;
  }
  if (motionTime < accelSec) {
    return 0.5f * motionTime * motionTime / accelSec;
  }
  return motionTime - 0.5f * accelSec;
}
} // namespace

GameOverSequence::GameOverSequence()
    : camera_(std::make_unique<Engine::GameCamera>()) {}

GameOverSequence::~GameOverSequence() = default;

void GameOverSequence::Initialize(Engine::SpriteRenderer *spriteRenderer) {
  curtain_ = std::make_unique<Engine::Sprite>();
  curtain_->Initialize(spriteRenderer, "resources/white1x1.png");
  curtain_->SetAnchorPoint({0.0f, 0.0f});
  curtain_->SetPosition({0.0f, 0.0f});
  curtain_->SetSize({static_cast<float>(Engine::WindowSystem::kClientWidth),
                     static_cast<float>(Engine::WindowSystem::kClientHeight)});

  LoadConfig();

  // カードは調整値の時刻・置き場所・線の色で作る
  CaptionCard::Settings settings = MakeGameOverCardSettings();
  settings.cardInTime = cardInTime_;
  settings.cardOutTime = cardOutTime_;
  settings.lineY = cardLineY_;
  settings.lineWidth = cardLineWidth_;
  settings.upperY = cardUpperY_;
  settings.lowerY = cardLowerY_;
  settings.lineColor = cardLineColor_;
  card_ = std::make_unique<CaptionCard>();
  card_->Initialize(spriteRenderer, settings);
}

void GameOverSequence::ApplyCardConfig() {
  if (!card_) {
    return;
  }
  CaptionCard::Timing timing;
  timing.cardInTime = cardInTime_;
  timing.cardOutTime = cardOutTime_;
  card_->SetTiming(timing);
  CaptionCard::Layout layout;
  layout.lineY = cardLineY_;
  layout.lineWidth = cardLineWidth_;
  layout.upperY = cardUpperY_;
  layout.lowerY = cardLowerY_;
  card_->SetLayout(layout);
}

void GameOverSequence::VisitConfigValues(
    const std::function<void(const std::string &key, float &value)> &visit) {
  // 時間
  visit("slowSec", slowSec_);
  visit("slowScale", slowScale_);
  visit("slowRecoverSec", slowRecoverSec_);
  visit("releaseTime", releaseTime_);
  visit("releaseHoldSec", releaseHoldSec_);
  visit("limpStartTime", limpStartTime_);
  visit("limpEndTime", limpEndTime_);
  visit("pullStartTime", pullStartTime_);
  visit("sinkTime", sinkTime_);
  visit("darkenStartTime", darkenStartTime_);
  visit("darkenSec", darkenSec_);
  visit("skipLockSec", skipLockSec_);
  visit("hudFadeSec", hudFadeSec_);

  // ドラゴンの動き（角度はラジアン）
  visit("hitPushDistance", hitPushDistance_);
  visit("hitLift", hitLift_);
  visit("hitPushSec", hitPushSec_);
  visit("driftSpeed", driftSpeed_);
  visit("driftDecaySec", driftDecaySec_);
  visit("fallAccelSec", fallAccelSec_);
  visit("sinkDepth", sinkDepth_);
  visit("minFallDistance", minFallDistance_);
  visit("hitRoll", hitRoll_);
  visit("limpRoll", limpRoll_);
  visit("hitPitch", hitPitch_);
  visit("limpPitch", limpPitch_);
  visit("bodyFallDelay", bodyFallDelay_);
  visit("bodyFallSec", bodyFallSec_);
  visit("sinkPitch", sinkPitch_);
  visit("struggleRoll", struggleRoll_);
  visit("liftSpeed", liftSpeed_);
  visit("liftReturnSec", liftReturnSec_);
  visit("heavePitch", heavePitch_);

  // 翼
  visit("hitFold", hitWing_.fold);
  visit("hitHover", hitWing_.hover);
  visit("struggleFold", struggleWing_.fold);
  visit("struggleHover", struggleWing_.hover);
  visit("limpFold", limpWing_.fold);
  visit("limpHover", limpWing_.hover);
  visit("hitRiseSec", hitRiseSec_);
  visit("hitUpAngle", hitUpAngle_);
  for (size_t i = 0; i < kMaxBeatCount_; ++i) {
    StruggleBeat &beat = beats_[i];
    const std::string prefix = "beat" + std::to_string(i + 1) + ".";
    visit(prefix + "time", beat.time);
    visit(prefix + "downSec", beat.downSec);
    visit(prefix + "downAngle", beat.downAngle);
    visit(prefix + "upSec", beat.upSec);
    visit(prefix + "leftUpAngle", beat.leftUpAngle);
    visit(prefix + "rightUpAngle", beat.rightUpAngle);
    visit(prefix + "rightDelay", beat.rightDelay);
    visit(prefix + "buckle", beat.buckle);
    visit(prefix + "flail", beat.flail);
    visit(prefix + "lift", beat.lift);
    visit(prefix + "tremble", beat.tremble);
  }
  visit("foldRootAngle", foldRootAngle_);
  visit("faceUpAngle", faceUpAngle_);
  visit("hangStartTime", hangStartTime_);
  visit("hangSec", hangSec_);
  visit("neckTrembleRatio", neckTrembleRatio_);
  visit("struggleResponse", struggleResponse_);

  // 脚
  visit("paddleStartTime", paddleStartTime_);
  visit("paddleRiseSec", paddleRiseSec_);
  visit("paddleTiredTime", paddleTiredTime_);
  visit("paddleTiredStrength", paddleTiredStrength_);
  visit("paddleSurgeTime", paddleSurgeTime_);
  visit("paddleSurgeSec", paddleSurgeSec_);
  visit("paddleSurgeStrength", paddleSurgeStrength_);
  visit("paddleReleaseSec", paddleReleaseSec_);
  visit("paddleStartSec", paddleStartSec_);
  visit("paddleEndSec", paddleEndSec_);

  // 頭
  visit("headFollow", headFollow_);
  visit("struggleFaceUpScale", struggleFaceUpScale_);
  visit("releaseHeadSec", releaseHeadSec_);
  visit("releaseHeadDrop", releaseHeadDrop_);
  visit("releaseHeadDropSec", releaseHeadDropSec_);
  visit("releaseHeadBackTime", releaseHeadBackTime_);
  visit("releaseHeadRest", releaseHeadRest_);

  // 風・ぐらつき
  visit("windRiseSec", windRiseSec_);
  visit("wobbleRoll", wobbleRoll_);
  visit("wobbleYaw", wobbleYaw_);
  visit("wobbleRollFrequency", wobbleRollFrequency_);
  visit("wobbleYawFrequency", wobbleYawFrequency_);
  visit("wobbleRollOffset", wobbleRollOffset_);
  visit("wobbleYawOffset", wobbleYawOffset_);

  // カメラ
  visit("sideMoveStartTime", sideMoveStartTime_);
  visit("sideMoveSec", sideMoveSec_);
  auto visitVector = [&](const std::string &key, Engine::Vector3 &value) {
    visit(key + ".x", value.x);
    visit(key + ".y", value.y);
    visit(key + ".z", value.z);
  };
  visitVector("sideCameraOffset", sideCameraOffset_);
  visitVector("sideLookOffset", sideLookOffset_);
  visitVector("pullCameraOffset", pullCameraOffset_);
  visit("pullSec", pullSec_);
  visit("pullBrakeSec", pullBrakeSec_);
  visit("cameraLagSec", cameraLagSec_);
  visit("cameraLagRiseSec", cameraLagRiseSec_);
  visit("hitShake", hitShake_);
  visit("hitShakeSec", hitShakeSec_);

  // 竜の力の光（長さはモデルの単位）
  visitVector("glow.patternColor", glowLook_.patternColor);
  visit("glow.pattern", glowLook_.pattern);
  visit("glow.patternLow", glowLook_.patternLow);
  visit("glow.patternHigh", glowLook_.patternHigh);
  visitVector("glow.woundColor", glowLook_.woundColor);
  visit("glow.woundRadius", glowLook_.woundRadius);
  visit("glow.crackLength", glowLook_.crackLength);
  visit("glow.crackWidth", glowLook_.crackWidth);
  visit("glow.rimWidth", glowLook_.rimWidth);
  visit("glow.rimJag", glowLook_.rimJag);
  visit("glow.spill", glowLook_.spill);
  visit("glow.offSec", glowOffSec_);
  visit("glow.woundOpenSec", woundOpenSec_);
  visit("glow.woundHitGlow", woundHitGlow_);
  for (size_t i = 0; i < kMaxBeatCount_; ++i) {
    visit("glow.woundBeat" + std::to_string(i + 1), woundBeatGlow_[i]);
  }
  visit("glow.woundRestRatio", woundRestRatio_);
  visit("glow.woundGlowScale", woundGlowScale_);

  // 「GAME OVER」のカード
  visit("card.inTime", cardInTime_);
  visit("card.outTime", cardOutTime_);
  visit("card.lineY", cardLineY_);
  visit("card.lineWidth", cardLineWidth_);
  visit("card.upperY", cardUpperY_);
  visit("card.lowerY", cardLowerY_);
  visit("card.lineColor.r", cardLineColor_.x);
  visit("card.lineColor.g", cardLineColor_.y);
  visit("card.lineColor.b", cardLineColor_.z);
}

void GameOverSequence::LoadConfig() {
  nlohmann::json root;
  if (!LoadJsonFile(kConfigPath, root)) {
    return;
  }
  // ファイルにないキーは今の値のまま
  VisitConfigValues([&](const std::string &key, float &value) {
    if (root.contains(key) && root[key].is_number()) {
      value = root[key].get<float>();
    }
  });
  if (root.contains(kBeatCountKey) && root[kBeatCountKey].is_number_integer()) {
    beatCount_ = root[kBeatCountKey].get<int>();
  }
  ApplyCardConfig();
}

void GameOverSequence::SaveConfig() {
  nlohmann::json root;
  VisitConfigValues(
      [&](const std::string &key, float value) { root[key] = value; });
  root[kBeatCountKey] = beatCount_;
  SaveJsonFile(kConfigPath, root);
}

void GameOverSequence::Start(const RailCamera &railCamera,
                             const Engine::Vector3 &dragonPos,
                             const Engine::Vector3 &dragonRot, float seaHeight) {
  isActive_ = true;
  isTransitionCued_ = false;
  isCueReady_ = false;
  timer_ = 0.0f;
  motionTime_ = 0.0f;

  startPos_ = dragonPos;
  startRot_ = dragonRot;
  dragonPos_ = dragonPos;
  dragonRot_ = dragonRot;

  // レールの右・前を水平にする
  Engine::Vector3 forward = railCamera.GetRailForward();
  railForward_ = Engine::Normalize(Engine::Vector3{forward.x, 0.0f, forward.z});
  railRight_ = Engine::Normalize(Engine::Cross(kWorldUp, railForward_));

  // レールカメラの位置・画角と、見ている点
  const Engine::ICamera::WorldAxes railAxes = railCamera.GetWorldAxes();
  railCameraPos_ = railAxes.position;
  railLookPos_ = railCameraPos_ + Engine::Normalize(railAxes.forward) * RailCamera::GetLookDistance();
  railCameraFov_ = railCamera.GetFov();

  // sinkTime_ に、雲海の面から sinkDepth_ だけ沈んでいるように、落ちる速さの上限を決める
  float fallDistance =
      (std::max)(dragonPos.y - (seaHeight - sinkDepth_), minFallDistance_);
  float unitDistance =
      UnitFallDistance(MotionTimeAt(sinkTime_), fallAccelSec_);
  fallSpeed_ = fallDistance / (std::max)(unitDistance, kFrameSec);

  wingState_ = hitWing_;
  gesture_ = {};
  leftPush_ = 0.0f;
  rightPush_ = 0.0f;
  lift_ = 0.0f;
  beatAngles_ = {};
  curtainAlpha_ = 0.0f;
  card_->Start();
  UpdateCamera();
}

void GameOverSequence::Stop() {
  isActive_ = false;
  isCueReady_ = false;
  gesture_ = {};
  curtainAlpha_ = 0.0f;
  card_->Stop();
}

void GameOverSequence::Update(bool isSkipPressed) {
  if (!isActive_) {
    return;
  }

  // 止めている間は、つまみで決めた時刻の姿を映し、合図は出さない
  if (isPaused_) {
    motionTime_ = MotionTimeAt(timer_);
    UpdateDragon();
    UpdateWing();
    UpdateCamera();
    UpdateScreen();
    return;
  }

  const float motionDelta = kFrameSec * GetTimeScale();
  motionTime_ += motionDelta;
  timer_ += kFrameSec;

  // 打ち下ろしで浮き、浮いた高さは落ちる道筋へ戻っていく
  const float push = 0.5f * (leftPush_ + rightPush_);
  lift_ += liftSpeed_ * CurrentBeat().lift * push * motionDelta;
  lift_ *= std::exp(-motionDelta / liftReturnSec_);

  // カードが閉じきった時刻か、決定キーで、拠点への遷移の合図を出す
  const bool canSkip = isSkipPressed && timer_ >= skipLockSec_;
  if (!isTransitionCued_ && (timer_ >= card_->GetEndTime() || canSkip)) {
    isTransitionCued_ = true;
    isCueReady_ = true;
  }

  UpdateDragon();
  UpdateWing();
  UpdateCamera();
  UpdateScreen();
}

void GameOverSequence::UpdateScreen() {
  //===========================
  // 黒い幕：カードが出たあと、その後ろで場面が暗くなっていき、真っ黒のまま
  //===========================
  curtainAlpha_ =
      Engine::EaseInOutQuad(Engine::Progress(timer_, darkenStartTime_, darkenSec_));
  curtain_->SetColor({0.0f, 0.0f, 0.0f, curtainAlpha_});
  curtain_->Update(kUvTransform);

  // カードは演出の時計に合わせる（止めてつまみで時刻を動かしても同じ姿になる）
  card_->SetTime(timer_);
}

void GameOverSequence::Draw() {
  if (!isActive_) {
    return;
  }
  if (curtainAlpha_ > 0.0f) {
    curtain_->Draw();
  }
  card_->Draw();
}

bool GameOverSequence::ConsumeTransitionCue() {
  if (!isCueReady_) {
    return false;
  }
  isCueReady_ = false;
  return true;
}

float GameOverSequence::GetTimeScale() const {
  if (!isActive_) {
    return 1.0f;
  }
  // slowSec_ の終わりの slowRecoverSec_ の間に、ゆっくりから普通の速さへ戻す
  const float recoverStart = slowSec_ - slowRecoverSec_;
  return Engine::Lerp(slowScale_, 1.0f, Engine::Progress(timer_, recoverStart, slowRecoverSec_));
}

float GameOverSequence::MotionTimeAt(float time) const {
  // GetTimeScale の速さを 0 から time まで足し合わせたもの
  const float recoverStart = (std::max)(slowSec_ - slowRecoverSec_, 0.0f);
  const float recoverSec = slowSec_ - recoverStart;
  if (time <= recoverStart) {
    return slowScale_ * time;
  }
  float motion = slowScale_ * recoverStart;
  if (time <= slowSec_ && recoverSec > 0.0f) {
    // 速さは slowScale_ から 1 へ一定の割合で上がるので、台形の面積になる
    float elapsed = time - recoverStart;
    float scaleNow = Engine::Lerp(slowScale_, 1.0f, elapsed / recoverSec);
    return motion + 0.5f * (slowScale_ + scaleNow) * elapsed;
  }
  motion += 0.5f * (slowScale_ + 1.0f) * recoverSec;
  return motion + (time - slowSec_);
}

float GameOverSequence::GetHudAlpha() const {
  if (!isActive_) {
    return 1.0f;
  }
  return 1.0f - Engine::Progress(timer_, 0.0f, hudFadeSec_);
}

const Engine::ICamera *GameOverSequence::GetCamera() const { return camera_.get(); }

Engine::Vector3 GameOverSequence::ToWorld(const Engine::Vector3 &base,
                                  const Engine::Vector3 &offset) const {
  return base + railRight_ * offset.x + kWorldUp * offset.y +
         railForward_ * offset.z;
}

Engine::Vector3 GameOverSequence::DragonPositionAt(float motionTime) const {
  // 右へ弾かれて少し浮き、前へ進む勢いが落ちながら、速さを上げて落ちる
  const float push = Engine::EaseOutCubic(Engine::Progress(motionTime, 0.0f, hitPushSec_));
  // 浮き上がりは弾かれる時間の2倍で、上がって戻る（sin の半周）
  const float liftPhase = Engine::Progress(motionTime, 0.0f, hitPushSec_ * 2.0f);
  const float lift = hitLift_ * std::sin(std::numbers::pi_v<float> * liftPhase);
  const float drift = driftSpeed_ * driftDecaySec_ *
                      (1.0f - std::exp(-motionTime / driftDecaySec_));
  return ToWorld(startPos_, {hitPushDistance_ * push, lift, drift}) -
         kWorldUp * FallDistance(motionTime);
}

float GameOverSequence::CameraMotionTimeAt(float time, float motionTime) const {
  return motionTime -
         cameraLagSec_ *
             Engine::EaseInOutQuad(Engine::Progress(time, releaseTime_, cameraLagRiseSec_));
}

float GameOverSequence::WindAt(float time) const {
  return Engine::EaseInQuad(Engine::Progress(time, releaseTime_, windRiseSec_));
}

float GameOverSequence::GlowRemainAt(float time) const {
  return 1.0f - Engine::EaseOutCubic(Engine::Progress(time, releaseTime_, glowOffSec_));
}

float GameOverSequence::WoundPulseAt(float time) const {
  // 被弾：あふれた光が、最初の一打ちまでに、一打ち目の休みの強さへ下がる
  const float firstRest = woundBeatGlow_.front() * woundRestRatio_;
  if (time < beats_.front().time) {
    return Engine::Lerp(woundHitGlow_, firstRest,
                Engine::EaseOutQuad(Engine::Progress(time, 0.0f, beats_.front().time)));
  }

  // 一打ち：前の一打ちの休みの強さから、打ち下ろしで山へ強まり、打ち上げで休みの強さへ弱まる
  const StruggleBeat &beat = BeatAt(time);
  const size_t index = static_cast<size_t>(&beat - beats_.data());
  const float peak = woundBeatGlow_[index];
  const float rest = peak * woundRestRatio_;
  const float previousRest =
      (index == 0) ? firstRest : woundBeatGlow_[index - 1] * woundRestRatio_;
  const float downEnd = beat.time + beat.downSec;
  if (time < downEnd) {
    return Engine::Lerp(previousRest, peak,
                Engine::EaseOutQuad(Engine::Progress(time, beat.time, beat.downSec)));
  }
  return Engine::Lerp(peak, rest,
              Engine::EaseInOutQuad(Engine::Progress(time, downEnd, beat.upSec)));
}

float GameOverSequence::WoundGlowAt(float time) const {
  return WoundPulseAt(time) * GlowRemainAt(time);
}

DragonModel::Glow GameOverSequence::GetDragonGlow() const {
  DragonModel::Glow glow = glowLook_;
  glow.woundOpen = 0.0f;
  glow.woundGlow = 0.0f;
  if (!isActive_) {
    return glow;
  }
  // 模様と傷の光は抜ける時刻に一緒に消え、穴とひびは暗いまま残る
  glow.pattern = glowLook_.pattern * GlowRemainAt(timer_);
  glow.woundOpen = Engine::EaseOutCubic(Engine::Progress(timer_, 0.0f, woundOpenSec_));
  glow.woundGlow = woundGlowScale_ * WoundGlowAt(timer_);
  return glow;
}

float GameOverSequence::FallDistance(float motionTime) const {
  return fallSpeed_ * UnitFallDistance(motionTime, fallAccelSec_);
}

void GameOverSequence::UpdateDragon() {
  //===========================
  // 位置：落ちる道筋に、打ち下ろしで浮いた高さを足す
  //===========================
  dragonPos_ = DragonPositionAt(motionTime_) + kWorldUp * lift_;
  const float hitPush =
      Engine::EaseOutCubic(Engine::Progress(motionTime_, 0.0f, hitPushSec_));

  //===========================
  // 向き：弾かれて傾き機首が上がる → もがく間は機首を上げたまま
  // → 抜けて少し遅れてから、機首がゆっくり落ち始めて加速する → limpPitch_ からはその速さのまま緩めて sinkPitch_ で止まる
  //===========================
  const float struggleStartTime = beats_.front().time;
  const float struggleToLimp = Engine::EaseInOutQuad(
      Engine::Progress(timer_, struggleStartTime, limpEndTime_ - struggleStartTime));
  const float fallEnd = releaseTime_ + bodyFallDelay_ + bodyFallSec_;

  float roll = hitRoll_ * hitPush;
  float pitch = Engine::Lerp(startRot_.x, hitPitch_, hitPush);
  if (timer_ >= struggleStartTime) {
    roll = Engine::Lerp(hitRoll_, limpRoll_, struggleToLimp);
    pitch = Engine::Lerp(hitPitch_, limpPitch_, BodyFallAt(timer_));
  }
  if (timer_ >= fallEnd) {
    // 倒れる曲線（t²）の終わりの速さは 2 × 角度 / 時間、緩める曲線（EaseOutQuad）の始めの速さも 2 × 角度 / 時間
    // 両方の速さがそろうように、緩める時間を角度の比で決める
    const float kMinFallAngle = 1.0e-3f; // これより小さい倒れ方は、緩めずに止める（ラジアン）
    const float fallAngle = limpPitch_ - hitPitch_;
    const float settleSec =
        std::abs(fallAngle) > kMinFallAngle
            ? (std::max)(bodyFallSec_ * (sinkPitch_ - limpPitch_) / fallAngle,
                         0.0f)
            : 0.0f;
    pitch = Engine::Lerp(limpPitch_, sinkPitch_,
                 Engine::EaseOutQuad(Engine::Progress(timer_, fallEnd, settleSec)));
  }

  // もがく間：左右の打ち下ろしの差で体が傾き、打ち下ろしで機首が上がる。力が抜けると止まる
  if (timer_ >= struggleStartTime) {
    const float active =
        1.0f - Engine::Progress(timer_, limpStartTime_, limpEndTime_ - limpStartTime_);
    const float push = 0.5f * (leftPush_ + rightPush_);
    roll += struggleRoll_ * (leftPush_ - rightPush_) * active;
    pitch -= heavePitch_ * CurrentBeat().lift * push * active;
  }

  // 抜けたあと：風にあおられて、左右とひねりに小さく不規則にぐらつく
  const float wind = WindAt(timer_);
  roll += wobbleRoll_ * wind *
          Engine::IrregularWave(timer_, wobbleRollFrequency_, wobbleRollOffset_);
  const float yaw = wobbleYaw_ * wind *
                    Engine::IrregularWave(timer_, wobbleYawFrequency_, wobbleYawOffset_);

  dragonRot_ = {pitch, startRot_.y + yaw, startRot_.z + roll};
}

void GameOverSequence::RecordWingAngle(float left, float right) {
  // もがく間だけ、今の一打ちの最小・最大を更新する
  if (!isActive_ || timer_ < beats_.front().time || timer_ >= limpStartTime_) {
    return;
  }
  const size_t index = static_cast<size_t>(&CurrentBeat() - beats_.data());
  WingAngleRange &range = beatAngles_[index];
  if (!range.isRecorded) {
    range = {left, left, right, right, true};
    return;
  }
  range.leftMin = (std::min)(range.leftMin, left);
  range.leftMax = (std::max)(range.leftMax, left);
  range.rightMin = (std::min)(range.rightMin, right);
  range.rightMax = (std::max)(range.rightMax, right);
}

size_t GameOverSequence::UsedBeatCount() const {
  return static_cast<size_t>(
      std::clamp(beatCount_, 1, static_cast<int>(kMaxBeatCount_)));
}

const GameOverSequence::StruggleBeat &
GameOverSequence::BeatAt(float time) const {
  // 使う一打ちのうち、始める時刻を過ぎた最後のもの（もがき始める前は最初の一打ち）
  const StruggleBeat *current = &beats_.front();
  for (size_t i = 0; i < UsedBeatCount(); ++i) {
    if (time >= beats_[i].time) {
      current = &beats_[i];
    }
  }
  return *current;
}

float GameOverSequence::WingRootAngle(bool isRight, float delaySec) const {
  float time = timer_ - delaySec;
  // 右の翼は、その時刻に打っている一打ちの遅れの分だけ前の角度にする
  if (isRight) {
    time -= BeatAt(time).rightDelay;
  }
  return RootAngleAt(isRight, time);
}

float GameOverSequence::RootAngleAt(bool isRight, float time) const {
  if (time < limpStartTime_) {
    return StruggleRootAngleAt(isRight, time);
  }
  // 畳まれる：もがき終わった角度から、畳まれたときの角度へ（最初が速い）
  const float limp = Engine::EaseOutQuad(
      Engine::Progress(time, limpStartTime_, limpEndTime_ - limpStartTime_));
  return Engine::Lerp(StruggleRootAngleAt(isRight, limpStartTime_), foldRootAngle_,
              limp);
}

float GameOverSequence::StruggleRootAngleAt(bool isRight, float time) const {
  // 被弾：弾かれて上げきりまで跳ね上がる。速く出て、最初の一打ちの始まりで上げきる（被弾の前は被弾した瞬間の角度）
  if (time < beats_.front().time) {
    const float startAngle = isRight ? startRightRoot_ : startLeftRoot_;
    return Engine::Lerp(startAngle, hitUpAngle_,
                Engine::EaseOutQuad(Engine::Progress(time, 0.0f, hitRiseSec_)));
  }

  // 一打ち：前の一打ちの上げきりから下ろしきりへ打ち下ろし、上げきりへ打ち上げて止まる
  // どちらも始めと終わりがゆっくりの曲線でつなぐ
  const StruggleBeat &beat = BeatAt(time);
  const size_t index = static_cast<size_t>(&beat - beats_.data());
  auto upAngleOf = [isRight](const StruggleBeat &b) {
    return isRight ? b.rightUpAngle : b.leftUpAngle;
  };
  const float topAngle =
      (index == 0) ? hitUpAngle_ : upAngleOf(beats_[index - 1]);
  const float downEnd = beat.time + beat.downSec;
  if (time < downEnd) {
    return Engine::Lerp(topAngle, beat.downAngle,
                Engine::EaseInOutQuad(Engine::Progress(time, beat.time, beat.downSec)));
  }
  return Engine::Lerp(beat.downAngle, upAngleOf(beat),
              Engine::EaseInOutQuad(Engine::Progress(time, downEnd, beat.upSec)));
}

void GameOverSequence::UpdateWing() {
  //===========================
  // 付け根の角度は WingRootAngle が一打ちの表から決める。ここでは畳み具合・折れ・振り回され・首を決める
  // 被弾 → 一打ちごとに折れ・振り回されが変わる → 畳まれて体の力が抜ける
  //===========================
  const StruggleBeat &beat = CurrentBeat();
  const float limp = Engine::EaseOutQuad(
      Engine::Progress(timer_, limpStartTime_, limpEndTime_ - limpStartTime_));
  DragonWingAnimator::State struggle = hitWing_;
  if (timer_ >= beats_.front().time) {
    struggle = struggleWing_;
    struggle.buckle = beat.buckle;
    struggle.flail = beat.flail;
  }
  wingState_ = DragonWingAnimator::LerpState(struggle, limpWing_, limp);
  wingState_.response = struggleResponse_;
  // 翼は畳まれても体を起こした姿勢は保ち、体が倒れるのに合わせて滑空の姿勢へ寝かせる
  wingState_.hover = Engine::Lerp(struggle.hover, limpWing_.hover, BodyFallAt(timer_));
  wingState_.foldToGlide = 0.0f;

  // 顔は、被弾から最初の一打ちまでに空の方へ向け、体の傾きによらず抜ける時刻まで同じ向きに保つ
  // もがく間は、空へ向ける割合を弱め、頭を体の揺れについていかせる
  // 抜ける時刻に、空へ向けるのをやめて頭を体に任せ、首をがくっと下げる。脚は掻くのをやめ、脚と尾は重さで垂れる
  gesture_ = {};
  const float headShake = HeadShakeAt(timer_);
  const float headRelease = ReleaseAt(timer_, releaseHeadSec_);
  gesture_.faceUp = Engine::EaseOutQuad(Engine::Progress(timer_, 0.0f, beats_.front().time)) *
                    Engine::Lerp(1.0f, struggleFaceUpScale_, headShake) *
                    (1.0f - headRelease);
  gesture_.faceUpAngle = faceUpAngle_;
  gesture_.headFollow = Engine::Lerp(headFollow_ * headShake, 1.0f, headRelease);
  gesture_.headDrop = HeadDropAt(timer_);
  gesture_.hang = Engine::EaseOutQuad(Engine::Progress(timer_, hangStartTime_, hangSec_));
  gesture_.paddle = PaddleStrengthAt(timer_);
  gesture_.paddlePhase = PaddlePhaseAt(timer_);
  gesture_.wind = WindAt(timer_);

  // 打ち上げの間は指と首が震え、上げ始めと上げきりで 0、真ん中で一番強い。畳まれ始めたら弱めて 0 にする
  if (timer_ >= beats_.front().time) {
    const float upProgress =
        Engine::Progress(timer_, beat.time + beat.downSec, beat.upSec);
    gesture_.tremble = beat.tremble *
                       std::sin(std::numbers::pi_v<float> * upProgress) *
                       (1.0f - limp);
    gesture_.neckTrembleRatio = neckTrembleRatio_;
  }
}

float GameOverSequence::PaddleStrengthAt(float time) const {
  // 0 → 1 へ素早く上げ、始めは保ちながら paddleTiredStrength_ まで下げる
  const float riseEnd = paddleStartTime_ + paddleRiseSec_;
  float strength =
      time < riseEnd
          ? Engine::EaseOutQuad(Engine::Progress(time, paddleStartTime_, paddleRiseSec_))
          : Engine::Lerp(1.0f, paddleTiredStrength_,
                 Engine::EaseInQuad(Engine::Progress(time, riseEnd, paddleTiredTime_ - riseEnd)));
  // 最後の打ち下ろしで paddleSurgeStrength_ へ上げ直し、抜ける時刻から 0 へ
  strength = Engine::Lerp(strength, paddleSurgeStrength_,
                  Engine::EaseOutQuad(Engine::Progress(time, paddleSurgeTime_, paddleSurgeSec_)));
  return strength * (1.0f - ReleaseAt(time, paddleReleaseSec_));
}

float GameOverSequence::PaddlePhaseAt(float time) const {
  // 溜めの間（抜ける時刻の releaseHoldSec_ 前から抜ける時刻まで）は周期を進めず、そのあとは溜めの分だけ遅らせる
  const float holdStart = releaseTime_ - releaseHoldSec_;
  if (releaseHoldSec_ > 0.0f && time > holdStart) {
    time = time < releaseTime_ ? holdStart : time - releaseHoldSec_;
  }

  // 一掻きの長さ: 強さが 1 になるまでは paddleStartSec_、そこから下がりきるまでに一定の割合で paddleEndSec_ へ延ばし、そのあとはそのまま
  // 周期の数は、経過時間を一掻きの長さで割ったものを足し合わせる
  const float kMinPaddleSec = 0.05f; // 一掻きの長さの下限（秒）
  const float kMinRate = 1.0e-4f;    // これより小さい延び方は、長さが変わらないとみなす
  const float startSec = (std::max)(paddleStartSec_, kMinPaddleSec);
  const float endSec = (std::max)(paddleEndSec_, kMinPaddleSec);
  const float riseEnd = paddleStartTime_ + paddleRiseSec_;
  if (time <= riseEnd) {
    return (time - paddleStartTime_) / startSec;
  }
  float cycles = paddleRiseSec_ / startSec;

  // 長さ startSec + rate × s を、s で 1 / 長さ を積分すると log(長さ / startSec) / rate になる
  const float slowSec = (std::max)(paddleTiredTime_ - riseEnd, 0.0f);
  const float slowElapsed = (std::min)(time - riseEnd, slowSec);
  const float rate = slowSec > 0.0f ? (endSec - startSec) / slowSec : 0.0f;
  if (std::abs(rate) > kMinRate) {
    cycles += std::log((startSec + rate * slowElapsed) / startSec) / rate;
  } else {
    cycles += slowElapsed / startSec;
  }
  const float afterSlow = time - riseEnd - slowSec;
  if (afterSlow > 0.0f) {
    cycles += afterSlow / endSec;
  }
  return cycles;
}

float GameOverSequence::HeadShakeAt(float time) const {
  // 掻き始めから強さが 1 になるまでに 0 → 1
  return Engine::EaseOutQuad(Engine::Progress(time, paddleStartTime_, paddleRiseSec_));
}

float GameOverSequence::ReleaseAt(float time, float releaseSec) const {
  return Engine::EaseOutQuad(Engine::Progress(time, releaseTime_, releaseSec));
}

float GameOverSequence::BodyFallAt(float time) const {
  return Engine::EaseInQuad(
      Engine::Progress(time, releaseTime_ + bodyFallDelay_, bodyFallSec_));
}

float GameOverSequence::HeadDropAt(float time) const {
  // 抜ける時刻から releaseHeadDropSec_ で下げきり、releaseHeadBackTime_ までに releaseHeadRest_ の割合まで跳ね返る
  const float drop = ReleaseAt(time, releaseHeadDropSec_);
  const float backStart = releaseTime_ + releaseHeadDropSec_;
  const float back = Engine::EaseInOutQuad(
      Engine::Progress(time, backStart, releaseHeadBackTime_ - releaseHeadDropSec_));
  return releaseHeadDrop_ * drop * Engine::Lerp(1.0f, releaseHeadRest_, back);
}

void GameOverSequence::UpdateCamera() {
  //===========================
  // レールカメラの位置から、ドラゴンの横へ回り込み、一緒に落ちる
  //===========================
  // 落ちる道筋を追い、打ち下ろしで浮いた高さは追わない。抜けたあとは道筋を遅れて追い、ドラゴンが画面の中で下へずれる
  const float cameraMotionTime = CameraMotionTimeAt(timer_, motionTime_);
  const Engine::Vector3 pathPos = DragonPositionAt(cameraMotionTime);
  const Engine::Vector3 sideCameraPos = ToWorld(pathPos, sideCameraOffset_);
  const Engine::Vector3 sideLookPos = ToWorld(pathPos, sideLookOffset_);
  const float sideEase =
      Engine::EaseInOutCubic(Engine::Progress(timer_, sideMoveStartTime_, sideMoveSec_));
  // 見る点は回り込みの半分の時間でドラゴンへ向けきる
  const float lookEase = Engine::EaseOutCubic(
      Engine::Progress(timer_, 0.0f, sideMoveStartTime_ + sideMoveSec_ * 0.5f));

  Engine::Vector3 cameraPos = Engine::Lerp(railCameraPos_, sideCameraPos, sideEase);
  Engine::Vector3 lookPos = Engine::Lerp(railLookPos_, sideLookPos, lookEase);

  //===========================
  // 見送る：カメラは落ちるのを pullBrakeSec_ で緩めて止まり、pullSec_ かけて上がりながら、落ちていくドラゴンへ下を向く
  //===========================
  if (timer_ >= pullStartTime_) {
    // 追う速さを 1 から 0 へ一定の割合で下げるので、追う道筋の動きの時間は pullBrakeSec_ ×（b − b² / 2）だけ進む
    const float brake = Engine::Progress(timer_, pullStartTime_, pullBrakeSec_);
    const float anchorMotionTime =
        CameraMotionTimeAt(pullStartTime_, MotionTimeAt(pullStartTime_)) +
        pullBrakeSec_ * (brake - 0.5f * brake * brake);
    const float pullEase =
        Engine::EaseInOutCubic(Engine::Progress(timer_, pullStartTime_, pullSec_));
    const Engine::Vector3 pullOffset =
        Engine::Lerp(sideCameraOffset_, pullCameraOffset_, pullEase);
    cameraPos = ToWorld(DragonPositionAt(anchorMotionTime), pullOffset);
    // 見る点は、横から見ていたずらしを外しながら、浮いた高さを含むドラゴンへ移す
    // 沈みきったあとは、沈みきった所を見たまま止める（雲海の下へ落ち続けるのを追わない）
    const float lookMotionTime =
        (std::min)(cameraMotionTime, MotionTimeAt(sinkTime_));
    lookPos = ToWorld(DragonPositionAt(lookMotionTime),
                      sideLookOffset_ * (1.0f - pullEase)) +
              kWorldUp * (lift_ * pullEase);
  }

  // 被弾の瞬間の揺れ：3つの周波数の sin でずらし、残り時間の2乗で弱める
  if (timer_ < hitShakeSec_) {
    const float remain = 1.0f - timer_ / hitShakeSec_;
    const float power = hitShake_ * remain * remain;
    cameraPos += Engine::IrregularShake3D(timer_) * power;
  }

  camera_->SetTranslate(cameraPos);
  camera_->SetRotate(Engine::LookRotation(cameraPos, lookPos));
  camera_->SetFovY(railCameraFov_);
  camera_->Update();
}

void GameOverSequence::DrawImGui() {
#ifdef USE_IMGUI
  ImGui::Text("Time %.2f / %.2f (motion %.2f, scale %.2f)", timer_,
              card_->GetEndTime(), motionTime_, GetTimeScale());
  // 止めて、つまみで時刻を動かし、その時刻の構図を見る
  // 調整値（文字カードの値は含まない）を JSON に保存・読み込みする
  if (ImGui::Button("Save Game Over Config")) {
    SaveConfig();
  }
  ImGui::SameLine();
  if (ImGui::Button("Load Game Over Config")) {
    LoadConfig();
  }
  ImGui::Checkbox("Pause", &isPaused_);
  if (isPaused_) {
    ImGui::SliderFloat("Scrub Time", &timer_, 0.0f, card_->GetEndTime());
  }
  ImGui::SeparatorText("Timing");
  ImGui::DragFloat("Slow Sec", &slowSec_, 0.01f, 0.0f, 2.0f);
  ImGui::SliderFloat("Slow Scale", &slowScale_, 0.05f, 1.0f);
  ImGui::DragFloat("Slow Recover Sec", &slowRecoverSec_, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Release Time", &releaseTime_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Release Hold Sec", &releaseHoldSec_, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Limp Start", &limpStartTime_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Limp End", &limpEndTime_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Pull Start", &pullStartTime_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Sink Time", &sinkTime_, 0.01f, 0.1f, 8.0f);
  ImGui::DragFloat("Darken Start", &darkenStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Darken Sec", &darkenSec_, 0.01f, 0.01f, 3.0f);
  ImGui::DragFloat("Skip Lock Sec", &skipLockSec_, 0.01f, 0.0f, 3.0f);
  ImGui::SeparatorText("Dragon");
  ImGui::DragFloat("Hit Push Distance", &hitPushDistance_, 0.05f, 0.0f, 10.0f);
  ImGui::DragFloat("Hit Lift", &hitLift_, 0.05f, 0.0f, 5.0f);
  ImGui::DragFloat("Hit Push Sec", &hitPushSec_, 0.01f, 0.01f, 2.0f);
  ImGui::DragFloat("Drift Speed", &driftSpeed_, 0.1f, 0.0f, 50.0f);
  ImGui::DragFloat("Drift Decay Sec", &driftDecaySec_, 0.01f, 0.05f, 5.0f);
  ImGui::DragFloat("Fall Accel Sec", &fallAccelSec_, 0.01f, 0.0f, 3.0f);
  ImGui::DragFloat("Sink Depth", &sinkDepth_, 0.1f, 0.0f, 50.0f);
  ImGui::DragFloat("Min Fall Distance", &minFallDistance_, 0.5f, 0.0f, 200.0f);
  ImGui::SliderAngle("Hit Roll", &hitRoll_, -90.0f, 90.0f);
  ImGui::SliderAngle("Limp Roll", &limpRoll_, -90.0f, 90.0f);
  ImGui::SliderAngle("Hit Pitch", &hitPitch_, -90.0f, 90.0f);
  ImGui::SliderAngle("Limp Pitch", &limpPitch_, -90.0f, 90.0f);
  ImGui::DragFloat("Body Fall Delay", &bodyFallDelay_, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Body Fall Sec", &bodyFallSec_, 0.01f, 0.05f, 2.0f);
  ImGui::SliderAngle("Sink Pitch", &sinkPitch_, -90.0f, 90.0f);
  ImGui::SliderAngle("Struggle Roll", &struggleRoll_, 0.0f, 60.0f);
  ImGui::DragFloat("Lift Speed", &liftSpeed_, 0.1f, 0.0f, 50.0f);
  ImGui::DragFloat("Lift Return Sec", &liftReturnSec_, 0.01f, 0.01f, 3.0f);
  ImGui::SliderAngle("Heave Pitch", &heavePitch_, 0.0f, 45.0f);
  ImGui::Text("lift %.2f / push L %.2f R %.2f", lift_, leftPush_, rightPush_);
  // 一打ちごとに、翼の付け根をどこまで上げ・どこまで下ろしたか（度。正で上）
  for (size_t i = 0; i < UsedBeatCount(); ++i) {
    const WingAngleRange &range = beatAngles_[i];
    if (range.isRecorded) {
      ImGui::Text("Beat %d root L %.0f..%.0f / R %.0f..%.0f",
                  static_cast<int>(i + 1), range.leftMin, range.leftMax,
                  range.rightMin, range.rightMax);
    }
  }
  ImGui::SeparatorText("Wing");
  // 付け根の角度（度。正で上）。一打ちの表から求めた今の値
  ImGui::Text("root L %.0f / R %.0f", WingRootAngle(false, 0.0f),
              WingRootAngle(true, 0.0f));
  ImGui::DragFloat("Hit Rise Sec", &hitRiseSec_, 0.01f, 0.01f, 1.0f);
  ImGui::DragFloat("Hit Up Angle", &hitUpAngle_, 0.5f, -90.0f, 90.0f);
  ImGui::SliderInt("Beat Count", &beatCount_, 1,
                   static_cast<int>(kMaxBeatCount_));
  for (size_t i = 0; i < UsedBeatCount(); ++i) {
    StruggleBeat &beat = beats_[i];
    ImGui::PushID(static_cast<int>(i));
    ImGui::Text("Beat %d", static_cast<int>(i + 1));
    ImGui::DragFloat("Time", &beat.time, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat2("Down Sec / Angle", &beat.downSec, 0.01f, -90.0f, 90.0f);
    ImGui::DragFloat3("Up Sec / L / R", &beat.upSec, 0.01f, -90.0f, 90.0f);
    ImGui::DragFloat("Right Delay", &beat.rightDelay, 0.005f, 0.0f, 0.5f);
    ImGui::DragFloat2("Buckle / Flail", &beat.buckle, 0.01f, 0.0f, 1.0f);
    ImGui::SliderFloat("Lift", &beat.lift, 0.0f, 1.0f);
    ImGui::SliderFloat("Tremble", &beat.tremble, 0.0f, 1.0f);
    ImGui::PopID();
  }
  ImGui::DragFloat("Fold Root Angle", &foldRootAngle_, 0.5f, -90.0f, 90.0f);
  ImGui::DragFloat("Face Up Angle", &faceUpAngle_, 0.5f, -60.0f, 80.0f);
  ImGui::Text("face angle %.0f / face up %.2f / head follow %.2f", faceAngle_,
              gesture_.faceUp, gesture_.headFollow);
  ImGui::SliderFloat("Head Follow", &headFollow_, 0.0f, 1.0f);
  ImGui::SliderFloat("Struggle Face Up Scale", &struggleFaceUpScale_, 0.0f,
                     1.0f);
  // 抜ける時刻からの頭（秒・度）
  ImGui::Text("head drop %.1f", gesture_.headDrop);
  ImGui::DragFloat("Release Head Sec", &releaseHeadSec_, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Release Head Drop", &releaseHeadDrop_, 0.5f, -60.0f, 60.0f);
  ImGui::DragFloat("Release Head Drop Sec", &releaseHeadDropSec_, 0.01f, 0.0f,
                   1.0f);
  ImGui::DragFloat("Release Head Back Time", &releaseHeadBackTime_, 0.01f,
                   0.0f, 2.0f);
  ImGui::SliderFloat("Release Head Rest", &releaseHeadRest_, 0.0f, 1.0f);
  // 抜けたあとに風を受ける強さと、体のぐらつき（角度はラジアン）
  ImGui::Text("wind %.2f", gesture_.wind);
  ImGui::DragFloat("Wind Rise Sec", &windRiseSec_, 0.01f, 0.0f, 3.0f);
  ImGui::SliderAngle("Wobble Roll", &wobbleRoll_, 0.0f, 30.0f);
  ImGui::SliderAngle("Wobble Yaw", &wobbleYaw_, 0.0f, 30.0f);
  ImGui::DragFloat("Wobble Roll Frequency", &wobbleRollFrequency_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Wobble Yaw Frequency", &wobbleYawFrequency_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Wobble Roll Offset", &wobbleRollOffset_, 0.01f, 0.0f, 6.3f);
  ImGui::DragFloat("Wobble Yaw Offset", &wobbleYawOffset_, 0.01f, 0.0f, 6.3f);
  ImGui::DragFloat("Hang Start", &hangStartTime_, 0.01f, 0.0f, 3.0f);
  ImGui::DragFloat("Hang Sec", &hangSec_, 0.01f, 0.0f, 3.0f);
  // 脚で掻く強さ・一掻きの長さ（時刻は被弾からの秒）
  ImGui::Text("leg paddle %.2f (phase %.2f)", gesture_.paddle,
              gesture_.paddlePhase);
  ImGui::DragFloat("Paddle Start", &paddleStartTime_, 0.01f, 0.0f, 3.0f);
  ImGui::DragFloat("Paddle Rise Sec", &paddleRiseSec_, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Paddle Tired Time", &paddleTiredTime_, 0.01f, 0.0f, 3.0f);
  ImGui::SliderFloat("Paddle Tired Strength", &paddleTiredStrength_, 0.0f,
                     1.0f);
  ImGui::DragFloat("Paddle Surge Time", &paddleSurgeTime_, 0.01f, 0.0f, 3.0f);
  ImGui::DragFloat("Paddle Surge Sec", &paddleSurgeSec_, 0.01f, 0.0f, 1.0f);
  ImGui::SliderFloat("Paddle Surge Strength", &paddleSurgeStrength_, 0.0f,
                     1.0f);
  ImGui::DragFloat("Paddle Release Sec", &paddleReleaseSec_, 0.01f, 0.0f,
                   1.0f);
  ImGui::DragFloat2("Paddle Sec Start / End", &paddleStartSec_, 0.01f, 0.05f,
                    2.0f);
  ImGui::SliderFloat("Neck Tremble", &neckTrembleRatio_, 0.0f, 1.0f);
  // 畳み具合と、羽ばたきの姿勢の割合（0: 滑空 〜 1: 体を起こす）
  ImGui::DragFloat("Hit Fold", &hitWing_.fold, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Hit Hover", &hitWing_.hover, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Struggle Fold", &struggleWing_.fold, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Struggle Hover", &struggleWing_.hover, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Limp Fold", &limpWing_.fold, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Limp Hover", &limpWing_.hover, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Struggle Response", &struggleResponse_, 0.1f, 0.0f, 60.0f);
  ImGui::SeparatorText("Camera");
  ImGui::DragFloat("Side Move Start", &sideMoveStartTime_, 0.01f, 0.0f, 3.0f);
  ImGui::DragFloat("Side Move Sec", &sideMoveSec_, 0.01f, 0.05f, 3.0f);
  ImGui::DragFloat3("Side Camera Offset", &sideCameraOffset_.x, 0.05f);
  ImGui::DragFloat3("Side Look Offset", &sideLookOffset_.x, 0.05f);
  ImGui::DragFloat3("Pull Camera Offset", &pullCameraOffset_.x, 0.05f);
  ImGui::DragFloat("Pull Sec", &pullSec_, 0.01f, 0.05f, 3.0f);
  ImGui::DragFloat("Pull Brake Sec", &pullBrakeSec_, 0.01f, 0.0f, 2.0f);
  ImGui::DragFloat("Camera Lag Sec", &cameraLagSec_, 0.005f, 0.0f, 0.5f);
  ImGui::DragFloat("Camera Lag Rise Sec", &cameraLagRiseSec_, 0.01f, 0.0f,
                   2.0f);
  ImGui::DragFloat("Hit Shake", &hitShake_, 0.01f, 0.0f, 2.0f);
  ImGui::DragFloat("Hit Shake Sec", &hitShakeSec_, 0.01f, 0.01f, 2.0f);
  ImGui::SeparatorText("Dragon Glow");
  // 今の値（傷の光は強さ 1 が打ち下ろしの山の基準）
  ImGui::Text("pattern %.2f / wound %.2f (pulse %.2f)",
              glowLook_.pattern * GlowRemainAt(timer_), WoundGlowAt(timer_),
              WoundPulseAt(timer_));
  // 模様の光：テクスチャの水色らしさ（min(緑, 青) − 赤）が Low〜High の所が光る
  ImGui::ColorEdit3("Pattern Color", &glowLook_.patternColor.x);
  ImGui::DragFloat("Pattern Strength", &glowLook_.pattern, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat2("Pattern Low / High", &glowLook_.patternLow, 0.005f,
                    -0.5f, 1.0f);
  ImGui::DragFloat("Glow Off Sec", &glowOffSec_, 0.01f, 0.0f, 1.0f);
  // 傷の形（長さはモデルの単位。穴の半径 0.035 ≒ 胴の高さの 1/3）
  ImGui::DragFloat("Wound Open Sec", &woundOpenSec_, 0.01f, 0.0f, 1.0f);
  ImGui::DragFloat("Wound Radius", &glowLook_.woundRadius, 0.0005f, 0.0f,
                   0.1f, "%.4f");
  ImGui::DragFloat("Crack Length", &glowLook_.crackLength, 0.0005f, 0.0f,
                   0.2f, "%.4f");
  ImGui::DragFloat("Crack Width", &glowLook_.crackWidth, 0.0001f, 0.0f,
                   0.02f, "%.4f");
  ImGui::DragFloat("Rim Width", &glowLook_.rimWidth, 0.01f, 0.0f, 2.0f);
  ImGui::DragFloat("Rim Jag", &glowLook_.rimJag, 0.01f, 0.0f, 0.9f);
  ImGui::DragFloat("Spill", &glowLook_.spill, 0.01f, 0.0f, 3.0f);
  // 傷の光の強さ：被弾の瞬間 → 一打ちごとの山 → 打ち上げで山 × Rest Ratio まで弱まる
  ImGui::ColorEdit3("Wound Color", &glowLook_.woundColor.x);
  ImGui::DragFloat("Wound Glow Scale", &woundGlowScale_, 0.05f, 0.0f, 20.0f);
  ImGui::DragFloat("Wound Hit Glow", &woundHitGlow_, 0.01f, 0.0f, 3.0f);
  for (size_t i = 0; i < UsedBeatCount(); ++i) {
    const std::string label = "Wound Beat " + std::to_string(i + 1);
    ImGui::DragFloat(label.c_str(), &woundBeatGlow_[i], 0.01f, 0.0f, 3.0f);
  }
  ImGui::SliderFloat("Wound Rest Ratio", &woundRestRatio_, 0.0f, 1.0f);
  ImGui::SeparatorText("Game Over Card");
  bool isCardChanged = false;
  isCardChanged |= ImGui::DragFloat("Card In Time", &cardInTime_, 0.01f, 0.0f, 20.0f);
  isCardChanged |= ImGui::DragFloat("Card Out Time", &cardOutTime_, 0.01f, 0.0f, 20.0f);
  isCardChanged |= ImGui::DragFloat("Card Line Y", &cardLineY_, 1.0f, 0.0f, Engine::WindowSystem::kClientHeightF);
  isCardChanged |= ImGui::DragFloat("Card Line Width", &cardLineWidth_, 1.0f, 0.0f, Engine::WindowSystem::kClientWidthF);
  isCardChanged |= ImGui::DragFloat("Card Upper Y", &cardUpperY_, 1.0f, 0.0f, Engine::WindowSystem::kClientHeightF);
  isCardChanged |= ImGui::DragFloat("Card Lower Y", &cardLowerY_, 1.0f, 0.0f, Engine::WindowSystem::kClientHeightF);
  ImGui::ColorEdit3("Card Line Color (applies on Initialize)", &cardLineColor_.x);
  if (isCardChanged) {
    ApplyCardConfig();
  }
  card_->DrawImGui();
#endif
}
