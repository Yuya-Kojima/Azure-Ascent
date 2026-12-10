#include "StageIntro.h"
#include "Core/GameTime.h"
#include "Camera/GameCamera.h"
#include "Camera/RailCamera.h"
#include "Framework/ConfigValue.h"
#include "Math/MathUtil.h"
#include "Render/Particle/BillboardParticleEmitter.h"
#include "CaptionCard.h"
#include <algorithm>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace {
// 1フレームの時間（秒）
const float kFrameSec = Engine::kFixedDeltaTime;
// 真上
const Engine::Vector3 kWorldUp = {0.0f, 1.0f, 0.0f};

/// <summary>
/// 目標カード（画面の上に「第一空域」と「天空を奪還せよ」）の画像（時刻と置き場所は StageIntro の調整値で入れる）
/// </summary>
CaptionCard::Settings MakeObjectiveCardSettings() {
  CaptionCard::Settings settings;
  settings.upperPath = "resources/UI/StageIntro/stage_name.png";
  settings.lowerPath = "resources/UI/StageIntro/objective.png";
  return settings;
}

// ステージの始まりの調整値のファイル
const char *const kStageIntroConfigPath = "resources/config/StageIntroConfig.json";
} // namespace

StageIntro::StageIntro() : camera_(std::make_unique<Engine::GameCamera>()) {}

StageIntro::~StageIntro() = default;

void StageIntro::Initialize(Engine::SpriteRenderer *spriteRenderer,
                            CloudSeaEvents *cloudSeaEvents) {
  cloudSeaEvents_ = cloudSeaEvents;
  LoadConfigFile(kStageIntroConfigPath, config_);

  cloudParticles_ = std::make_unique<Engine::BillboardParticleEmitter>();
  cloudParticles_->Initialize("resources/cloud_puff.png");
  cloudParticles_->SetBlendMode(Engine::IParticleEmitter::BlendMode::Alpha);

  text_ = std::make_unique<CaptionCard>();
  CaptionCard::Settings cardSettings = MakeObjectiveCardSettings();
  cardSettings.cardInTime = config_.cardInTime;
  cardSettings.cardOutTime = config_.cardOutTime;
  cardSettings.lineY = config_.cardLineY;
  cardSettings.lineWidth = config_.cardLineWidth;
  cardSettings.upperY = config_.cardUpperY;
  cardSettings.lowerY = config_.cardLowerY;
  text_->Initialize(spriteRenderer, cardSettings);
}

void StageIntro::Start(const RailCamera &railCamera,
                       const Engine::Vector3 &dragonEndPos,
                       const Engine::Vector3 &dragonEndRot, float seaHeight) {
  timer_ = 0.0f;
  isFinished_ = false;
  hasBurst_ = false;
  isRoarCued_ = false;
  railOrigin_ = railCamera.GetRailPosition();
  liveRailOrigin_ = railOrigin_;
  railYawDelta_ = 0.0f;

  dragonEndPos_ = dragonEndPos;
  dragonEndRot_ = dragonEndRot;

  // レールの右・前を水平にする（雲海の面に対して上下がずれないようにする）
  Engine::Vector3 forward = railCamera.GetRailForward();
  railForward_ = Engine::Normalize(Engine::Vector3{forward.x, 0.0f, forward.z});
  railRight_ = Engine::Normalize(Engine::Cross(kWorldUp, railForward_));
  liveRailForward_ = railForward_;
  liveRailRight_ = railRight_;

  // レールカメラの位置・画角と、見ている点
  railCameraPos_ = railCamera.GetTranslate();
  railLookPos_ = railCameraPos_ + railCamera.GetForward() * RailCamera::GetLookDistance();
  railCameraFov_ = railCamera.GetFov();
  liveRailCameraPos_ = railCameraPos_;
  liveRailLookPos_ = railLookPos_;
  liveRailCameraFov_ = railCameraFov_;

  // 各ショットの位置
  hoverPos_ = ToWorld(dragonEndPos_, config_.hoverOffset);
  burstPos_ = {hoverPos_.x, seaHeight, hoverPos_.z};
  riseStartPos_ = burstPos_ - kWorldUp * config_.riseStartDepth;
  lowCameraPos_ = ToWorld(burstPos_, config_.lowCameraOffset);
  lowLookPos_ = burstPos_ + kWorldUp * config_.lowLookHeight;
  revealCameraPos_ = ToWorld(hoverPos_, config_.revealCameraOffset);
  revealLookPos_ = ToWorld(hoverPos_, config_.revealLookOffset);

  // 雲の粒を飛ばす向き：S4・S5 のカメラから突き破る点へ向かう水平の向き
  Engine::Vector3 away = burstPos_ - lowCameraPos_;
  awayFromCamera_ = Engine::Normalize(Engine::Vector3{away.x, 0.0f, away.z});

  // 上昇を始める時刻：雲海の面を通る時刻が config_.burstTime になるよう逆算する
  // 上昇は EaseOutQuad（進んだ割合 = 1 - (1 - s)^2）なので、
  // 割合 f を進む時間の割合 s は 1 - √(1 - f)
  float riseDistance = hoverPos_.y - riseStartPos_.y;
  float surfaceRatio = std::clamp(config_.riseStartDepth / riseDistance, 0.0f, 1.0f);
  float surfaceTimeRatio = 1.0f - std::sqrt(1.0f - surfaceRatio);
  riseStartTime_ = config_.burstTime - surfaceTimeRatio * config_.riseSec;

  dragonPos_ = riseStartPos_;
  dragonRot_ = {config_.risePitch, dragonEndRot_.y, 0.0f};
  followLookPos_ = lowLookPos_;

  // 雲海の出来事：突き破る点で盛り上がり → 裂け目
  if (cloudSeaEvents_) {
    cloudSeaEvents_->Clear();
    cloudSeaEvents_->SetTime(0.0f);
    cloudSeaEvents_->Add(
        MakeSwellEvent(config_.burstTime - config_.swellLeadSec, burstPos_));
    cloudSeaEvents_->Add(MakeTearEvent(config_.burstTime, burstPos_));
  }

  text_->Start();
}

void StageIntro::Skip() {
  if (isFinished_) {
    return;
  }
  // 溜めの直前まで進める（雲海を突き破る雲の粒は出さない）
  timer_ = (std::max)(timer_, config_.crouchStartTime);
  hasBurst_ = true;
  text_->Stop();
}

void StageIntro::Stop() {
  isFinished_ = true;
  text_->Stop();
  if (cloudSeaEvents_) {
    cloudSeaEvents_->Clear();
  }
}

void StageIntro::Update(const RailCamera &railCamera) {
  if (isFinished_) {
    return;
  }

  timer_ += kFrameSec;

  // 今のレールの位置・向き（右・前は水平にする）と、今のレールカメラ
  liveRailOrigin_ = railCamera.GetRailPosition();
  Engine::Vector3 forward = railCamera.GetRailForward();
  liveRailForward_ = Engine::Normalize(Engine::Vector3{forward.x, 0.0f, forward.z});
  liveRailRight_ = Engine::Normalize(Engine::Cross(kWorldUp, liveRailForward_));
  // 曲がった角度は -π 〜 π に収める
  railYawDelta_ = std::remainder(
      std::atan2(liveRailForward_.x, liveRailForward_.z) -
          std::atan2(railForward_.x, railForward_.z),
      2.0f * std::numbers::pi_v<float>);
  liveRailCameraPos_ = railCamera.GetTranslate();
  liveRailLookPos_ = liveRailCameraPos_ + railCamera.GetForward() * RailCamera::GetLookDistance();
  liveRailCameraFov_ = railCamera.GetFov();

  UpdateDragon();
  UpdateCamera();
  EmitCloudParticles();

  // 雲海の出来事の時刻を進める
  if (cloudSeaEvents_) {
    cloudSeaEvents_->SetTime(timer_);
  }

  if (timer_ >= GetEndTime()) {
    isFinished_ = true;
  }
}

void StageIntro::UpdateDragon() {
  float riseEndTime = riseStartTime_ + config_.riseSec;

  if (timer_ < riseStartTime_) {
    //===========================
    // 雲海の下で待つ
    //===========================
    dragonPos_ = riseStartPos_;
    dragonRot_ = {config_.risePitch, dragonEndRot_.y, 0.0f};
  } else if (timer_ < riseEndTime) {
    //===========================
    // S5 上昇：雲海の面を最速で抜け、頂点で止まる（EaseOutQuad）
    // 機首は上昇の終わりの方で水平に戻す
    //===========================
    float progress = (timer_ - riseStartTime_) / config_.riseSec;
    dragonPos_ = Engine::Lerp(riseStartPos_, hoverPos_, Engine::EaseOutQuad(progress));
    float levelOff = Engine::EaseInOutCubic(std::clamp(
        (progress - config_.levelOffStart) / (1.0f - config_.levelOffStart), 0.0f, 1.0f));
    dragonRot_ = {Engine::Lerp(config_.risePitch, config_.hoverPitch, levelOff), dragonEndRot_.y,
                  0.0f};
  } else if (timer_ < config_.turnStartTime) {
    //===========================
    // S6 頂点で止まり、ゆっくり上下しながら体を傾ける
    //===========================
    float bobY = 0.0f;
    float roll = 0.0f;
    CalcHover(timer_ - riseEndTime, bobY, roll);
    dragonPos_ = hoverPos_ + kWorldUp * bobY;
    dragonRot_ = {config_.hoverPitch, dragonEndRot_.y, roll};
  } else {
    //===========================
    // S7 止まっていた位置から、中間が下がる弧（2次ベジェ曲線）を描いて終了位置へ
    // B(e) = (1-e)^2 * 始点 + 2(1-e)e * 中間 + e^2 * 終点
    //===========================
    float progress = (std::min)((timer_ - config_.turnStartTime) / config_.turnSec, 1.0f);
    float ease = Engine::EaseInOutCubic(progress);

    float bobY = 0.0f;
    float roll = 0.0f;
    CalcHover(config_.turnStartTime - riseEndTime, bobY, roll);
    Engine::Vector3 from = hoverPos_ + kWorldUp * bobY;
    Engine::Vector3 mid = (from + dragonEndPos_) * 0.5f - kWorldUp * config_.diveDepth;

    float inv = 1.0f - ease;
    dragonPos_ = from * (inv * inv) + mid * (2.0f * inv * ease) +
                 dragonEndPos_ * (ease * ease);

    // 進む向き：ベジェ曲線の接線 B'(e) = 2(1-e)(中間 - 始点) + 2e(終点 - 中間)
    Engine::Vector3 tangent =
        (mid - from) * (2.0f * inv) + (dragonEndPos_ - mid) * (2.0f * ease);
    float horizontal = std::sqrt(tangent.x * tangent.x + tangent.z * tangent.z);
    float pathPitch = std::clamp(std::atan2(-tangent.y, horizontal),
                                 -config_.maxTurnPitch, config_.maxTurnPitch);
    // 体の傾き：横（レールの右）へ進む割合に合わせて、進む側の翼を下げる（右へ進むと負）
    float sideRatio = horizontal > 0.0f ? Engine::Dot(tangent, railRight_) / horizontal
                                        : 0.0f;
    float bankRoll = -config_.turnBank * sideRatio;

    // 機首：止まっていたときの角度 → 進む向き → 終了時の角度
    float enter = Engine::EaseInOutCubic((std::min)(progress / config_.enterRatio, 1.0f));
    float settle = Engine::EaseInOutCubic(std::clamp(
        (progress - config_.settleStart) / (1.0f - config_.settleStart), 0.0f, 1.0f));
    float pitch = Engine::Lerp(Engine::Lerp(config_.hoverPitch, pathPitch, enter), dragonEndRot_.x,
                       settle);
    float bank = Engine::Lerp(Engine::Lerp(roll, bankRoll, enter), dragonEndRot_.z, settle);
    dragonRot_ = {pitch, dragonEndRot_.y, bank};

    if (progress >= 1.0f) {
      dragonPos_ = dragonEndPos_;
      dragonRot_ = dragonEndRot_;
    }
  }

  //===========================
  // S8 操作開始の位置に着いてからも、操作が効ききるまでゆっくり上下させ、体を傾ける
  //===========================
  float arriveTime = config_.turnStartTime + config_.turnSec;
  if (timer_ >= arriveTime) {
    float bobY = 0.0f;
    float roll = 0.0f;
    CalcHover(timer_ - arriveTime, bobY, roll);
    float remain = 1.0f - GetControlRatio();
    dragonPos_ += kWorldUp * (bobY * remain);
    dragonRot_.z += roll * remain;
  }

  //===========================
  // S8 溜め・吠える・飛び出しに合わせて体を起こし、今のレールの位置と向きへ移す
  //===========================
  ApplyGestureBody(GetGesture());
  dragonPos_ = FollowRail(dragonPos_);
  dragonRot_.y += railYawDelta_;
}

Engine::Vector3 StageIntro::FollowRail(const Engine::Vector3 &startPosition) const {
  // Start の時点のレールから見た右・上・前の量を求め、今のレールの右・上・前で組み立て直す
  Engine::Vector3 offset = startPosition - railOrigin_;
  float right = Engine::Dot(offset, railRight_);
  float forward = Engine::Dot(offset, railForward_);
  return liveRailOrigin_ + liveRailRight_ * right + kWorldUp * offset.y +
         liveRailForward_ * forward;
}

Engine::Vector3 StageIntro::GetDragonEndPosition() const {
  return FollowRail(dragonEndPos_);
}

float StageIntro::GetHudAlpha() const {
  if (isFinished_) {
    return 1.0f;
  }
  return Engine::EaseInOutCubic(
      std::clamp((timer_ - config_.hudStartTime) / config_.hudSec, 0.0f, 1.0f));
}

void StageIntro::ApplyGestureBody(const DragonWingAnimator::Gesture &gesture) {
  float pitch = gesture.crouch * config_.crouchBodyPitch +
                gesture.roar * config_.roarBodyPitch +
                gesture.launch * config_.launchBodyPitch;
  float lift = gesture.crouch * config_.crouchBodyLift +
               gesture.roar * config_.roarBodyLift + gesture.launch * config_.launchBodyLift;

  // 原点（足元）まわりの回転を体の中心（config_.bodyPivot）まわりにするため、中心がずれた分を戻す
  // 機首を下げる向き（正）に a 回すと、点 (y, z) は (y cos a - z sin a, y sin a + z cos a) へ移る
  float c = std::cos(pitch);
  float s = std::sin(pitch);
  float rotatedY = config_.bodyPivot.y * c - config_.bodyPivot.z * s;
  float rotatedZ = config_.bodyPivot.y * s + config_.bodyPivot.z * c;
  dragonPos_ += kWorldUp * (config_.bodyPivot.y - rotatedY + lift) +
                railForward_ * (config_.bodyPivot.z - rotatedZ);
  dragonRot_.x += pitch;
}

DragonWingAnimator::Gesture StageIntro::GetGesture() const {
  DragonWingAnimator::Gesture gesture;
  if (isFinished_) {
    return gesture;
  }
  // 区間の進み具合（0〜1）
  auto progress = [&](float start, float end) {
    return std::clamp((timer_ - start) / (end - start), 0.0f, 1.0f);
  };
  if (timer_ < config_.crouchPeakTime) {
    // 通常 → 溜め
    gesture.crouch =
        Engine::EaseInOutCubic(progress(config_.crouchStartTime, config_.crouchPeakTime));
  } else if (timer_ < config_.roarPeakTime) {
    // 溜め → 吠える（声が大きくなるまでに一気に起こす）
    float rise = Engine::EaseOutCubic(progress(config_.crouchPeakTime, config_.roarPeakTime));
    gesture.crouch = 1.0f - rise;
    gesture.roar = rise;
  } else if (timer_ < config_.roarEndTime) {
    gesture.roar = 1.0f;
  } else if (timer_ < config_.launchPeakTime) {
    // 吠える → 飛び出しの一打ち（翼を打ち下ろす）
    float beat = Engine::EaseInOutCubic(progress(config_.roarEndTime, config_.launchPeakTime));
    gesture.roar = 1.0f - beat;
    gesture.launch = beat;
  } else {
    // 一打ち → 通常の飛行（羽ばたきが戻ってくる）
    gesture.launch =
        1.0f - Engine::EaseInOutCubic(progress(config_.launchPeakTime, config_.gestureEndTime));
  }
  gesture.tremble = CalcTremble();
  return gesture;
}

float StageIntro::CalcTremble() const {
  // 声が鳴ってから姿勢を起こしきるまでで強め、最大を過ぎたら吠える姿勢を解くまでに弱める
  if (timer_ < config_.roarSoundTime || timer_ >= config_.roarEndTime) {
    return 0.0f;
  }
  if (timer_ < config_.roarPeakTime) {
    return (timer_ - config_.roarSoundTime) / (config_.roarPeakTime - config_.roarSoundTime);
  }
  if (timer_ < config_.trembleFadeTime) {
    return 1.0f;
  }
  return 1.0f - (timer_ - config_.trembleFadeTime) / (config_.roarEndTime - config_.trembleFadeTime);
}

float StageIntro::GetEndTime() const {
  return (std::max)({config_.gestureEndTime, config_.controlStartTime + config_.controlSec,
                     config_.hudStartTime + config_.hudSec,
                     config_.cameraReturnTime + config_.cameraReturnSec,
                     config_.turnStartTime + config_.turnSec});
}

float StageIntro::GetRailSpeedRatio() const {
  if (isFinished_) {
    return 1.0f;
  }
  return Engine::EaseInOutCubic(
      std::clamp((timer_ - config_.railStartTime) / config_.railRampSec, 0.0f, 1.0f));
}

float StageIntro::GetControlRatio() const {
  if (isFinished_) {
    return 1.0f;
  }
  return Engine::EaseInOutCubic(
      std::clamp((timer_ - config_.controlStartTime) / config_.controlSec, 0.0f, 1.0f));
}

bool StageIntro::ConsumeRoarCue() {
  if (isFinished_ || isRoarCued_ || timer_ < config_.roarSoundTime) {
    return false;
  }
  isRoarCued_ = true;
  return true;
}

void StageIntro::UpdateCamera() {
  Engine::Vector3 cameraPos = lowCameraPos_;
  Engine::Vector3 lookPos = lowLookPos_;
  float fov = config_.lowCameraFov;

  if (timer_ >= config_.burstTime) {
    //===========================
    // S5 突き破ったあとは、ドラゴンに少し遅れてついて行く点を見る
    // 毎フレーム、差の (1 - e^(-1フレーム/時定数)) だけ近づける
    //===========================
    float follow = 1.0f - std::exp(-kFrameSec / config_.followLagSec);
    followLookPos_ = Engine::Lerp(followLookPos_, dragonPos_, follow);
    lookPos = followLookPos_;
  }

  if (timer_ >= config_.craneStartTime) {
    //===========================
    // S6 カメラがドラゴンの後ろ上へ上がる
    // 見る点は、カメラが移動の途中まで上がってからドラゴンから前方の空へ移す
    //===========================
    float progress = (std::min)((timer_ - config_.craneStartTime) / config_.craneSec, 1.0f);
    cameraPos = Engine::Lerp(lowCameraPos_, revealCameraPos_, Engine::EaseInOutCubic(progress));
    float lookEase = Engine::EaseInOutCubic(std::clamp(
        (progress - config_.craneLookDelay) / (1.0f - config_.craneLookDelay), 0.0f, 1.0f));
    lookPos = Engine::Lerp(followLookPos_, revealLookPos_, lookEase);
  }

  if (timer_ >= config_.turnStartTime) {
    //===========================
    // S7 位置・見る点・画角を、吠える間のカメラ（レールカメラか、右後ろの低い位置）へ移す
    // 見る点を補間するので、途中もドラゴンが画面に残る
    //===========================
    Engine::Vector3 roarCameraPos = railCameraPos_;
    Engine::Vector3 roarLookPos = railLookPos_;
    if (static_cast<RoarCamera>(config_.roarCamera) == RoarCamera::Showcase) {
      roarCameraPos = ToWorld(dragonEndPos_, config_.roarCameraOffset);
      roarLookPos = ToWorld(dragonEndPos_, config_.roarLookOffset);
    }
    float ease = Engine::EaseInOutCubic(
        (std::min)((timer_ - config_.turnStartTime) / config_.turnSec, 1.0f));
    cameraPos = Engine::Lerp(revealCameraPos_, roarCameraPos, ease);
    lookPos = Engine::Lerp(revealLookPos_, roarLookPos, ease);
    fov = Engine::Lerp(config_.lowCameraFov, railCameraFov_, ease);
  }

  // ここまでは Start の時点のレールを基準に求めたので、今のレールの位置と向きへ移す
  cameraPos = FollowRail(cameraPos);
  lookPos = FollowRail(lookPos);

  //===========================
  // S8 飛び出しに合わせて、今のレールカメラへ移る（移りきると操作中のカメラと同じになる）
  //===========================
  if (timer_ >= config_.cameraReturnTime) {
    float ease = Engine::EaseInOutCubic(
        (std::min)((timer_ - config_.cameraReturnTime) / config_.cameraReturnSec, 1.0f));
    cameraPos = Engine::Lerp(cameraPos, liveRailCameraPos_, ease);
    lookPos = Engine::Lerp(lookPos, liveRailLookPos_, ease);
    fov = Engine::Lerp(fov, liveRailCameraFov_, ease);
  }

  Engine::Vector3 cameraRot = Engine::LookRotation(cameraPos, lookPos);

  // 吠える間の揺れ：震えと同じ強さで、突き破った瞬間の揺れと同じ形に揺らす
  float roarPower = config_.roarShake * CalcTremble();
  if (roarPower > 0.0f) {
    float elapsed = timer_ - config_.roarSoundTime;
    cameraPos += Engine::IrregularShake3D(elapsed) * roarPower;
  }

  // 突き破った瞬間の揺れ：3つの周波数のsinでずらし、残り時間の2乗で弱める
  if (timer_ >= config_.burstTime) {
    float elapsed = timer_ - config_.burstTime;
    float remain = 1.0f - (std::min)(elapsed / config_.burstShakeSec, 1.0f);
    float power = config_.burstShake * remain * remain;
    cameraPos += Engine::IrregularShake3D(elapsed) * power;
  }

  camera_->SetTranslate(cameraPos);
  camera_->SetRotate(cameraRot);
  camera_->SetFovY(fov);
  camera_->Update();
}

void StageIntro::EmitCloudParticles() {
  const float kFullTurn = 2.0f * std::numbers::pi_v<float>;

  float swellStartTime = config_.burstTime - config_.swellLeadSec;

  // 粒は小さく生んで広げる（不透明度は生まれたときが最大で、寿命に合わせて下がる）
  // 速さには、カメラから遠ざかる向き（awayFromCamera_）を乱れの幅より大きく入れる
  // spec の値に、場面ごとに計算した位置・出る範囲・初速を足して粒を出す
  const auto emitPuff = [&](const CloudPuffSpec &spec, const Engine::Vector3 &position,
                            const Engine::Vector3 &spawnRandom, const Engine::Vector3 &baseVelocity) {
    Engine::ParticleEmitDesc desc{};
    desc.color = {config_.puffColor.x, config_.puffColor.y, config_.puffColor.z, 1.0f};
    desc.rotateRandom = {0.0f, 0.0f, kFullTurn};
    desc.position = position;
    desc.count = static_cast<uint32_t>((std::max)(spec.count, 0));
    desc.spawnRandom = spawnRandom;
    desc.baseVelocity = baseVelocity;
    desc.velocityRandom = spec.velocityRandom;
    desc.lifeMin = spec.lifeMin;
    desc.lifeMax = spec.lifeMax;
    desc.baseScale = {spec.baseScale, spec.baseScale, spec.baseScale};
    desc.scaleRandom = {spec.scaleRandom, spec.scaleRandom, spec.scaleRandom};
    desc.scaleVelocity = {spec.scaleVelocity, spec.scaleVelocity, spec.scaleVelocity};
    cloudParticles_->Emit(desc);
  };

  if (!hasBurst_ && timer_ >= config_.burstTime) {
    //===========================
    // 突き破った瞬間：雲の粒を奥と上へはね上げる
    //===========================
    const CloudPuffSpec &puff = config_.burstPuff;
    hasBurst_ = true;
    emitPuff(puff, burstPos_, puff.spawnRandom,
             awayFromCamera_ * puff.awaySpeed + kWorldUp * puff.upSpeed);
  } else if (timer_ >= swellStartTime && timer_ < config_.burstTime) {
    //===========================
    // S4 盛り上がり：突き破る点から細い湯気が立ちのぼり、だんだん広く・速くなる
    //===========================
    const CloudPuffSpec &puff = config_.swellPuff;
    float swell = (timer_ - swellStartTime) / config_.swellLeadSec;
    Engine::Vector3 spread = puff.spawnRandom + Engine::Vector3{config_.swellSpreadGrow, 0.0f, config_.swellSpreadGrow} * swell;
    emitPuff(puff, burstPos_, spread,
             awayFromCamera_ * puff.awaySpeed + kWorldUp * (puff.upSpeed + config_.swellUpGrow * swell));
  } else if (hasBurst_ && timer_ < config_.burstTime + config_.trailSec) {
    //===========================
    // 突き破った直後：上昇するドラゴンの後ろ（下側）に雲の粒を引く
    //===========================
    const CloudPuffSpec &puff = config_.trailPuff;
    emitPuff(puff, dragonPos_ - kWorldUp * config_.tailDistance, puff.spawnRandom,
             awayFromCamera_ * puff.awaySpeed + kWorldUp * puff.upSpeed);
  }
}

void StageIntro::UpdateParticles(const Engine::Matrix4x4 &viewMatrix,
                                 const Engine::Matrix4x4 &projectionMatrix) {
  if (cloudParticles_) {
    cloudParticles_->Update(viewMatrix, projectionMatrix);
  }
}

void StageIntro::DrawParticles() {
  if (cloudParticles_) {
    cloudParticles_->Draw();
  }
}

void StageIntro::UpdateCaption() {
  if (text_) {
    text_->Update();
  }
}

void StageIntro::DrawCaption() {
  if (text_) {
    text_->Draw();
  }
}

const Engine::ICamera *StageIntro::GetCamera() const { return camera_.get(); }

DragonWingAnimator::State StageIntro::GetWingState() const {
  if (timer_ < riseStartTime_ + config_.riseSec) {
    return config_.riseWing;
  }
  if (timer_ < config_.turnStartTime) {
    return config_.hoverWing;
  }
  if (timer_ < config_.turnStartTime + config_.turnSec * config_.diveWingRatio) {
    return config_.diveWing;
  }
  return config_.endWing;
}

CloudSeaEvents::Event StageIntro::MakeSwellEvent(float startTime,
                                                 const Engine::Vector3 &center) const {
  CloudSeaEvents::Event e;
  e.kind = CloudSeaEvents::Kind::Swell;
  e.startTime = startTime;
  e.riseSec = config_.swellLeadSec;
  e.riseEase = CloudSeaEvents::Ease::In;
  e.fallSec = config_.swellFallSec;
  e.fallEase = CloudSeaEvents::Ease::InOut;
  e.position = center;
  e.size = config_.swellRadius;
  e.amount = config_.swellHeight;
  e.crack = config_.swellCrack;
  return e;
}

CloudSeaEvents::Event StageIntro::MakeTearEvent(float startTime,
                                                const Engine::Vector3 &center) const {
  CloudSeaEvents::Event e;
  e.kind = CloudSeaEvents::Kind::Tear;
  e.startTime = startTime;
  e.riseSec = config_.tearOpenSec;
  e.riseEase = CloudSeaEvents::Ease::Out;
  e.holdSec = config_.tearHoldSec;
  e.fallSec = config_.tearCloseSec;
  e.fallEase = CloudSeaEvents::Ease::InOut;
  e.position = center;
  e.size = config_.tearRadius;
  e.amount = config_.tearLip;
  return e;
}

Engine::Vector3 StageIntro::ToWorld(const Engine::Vector3 &origin, const Engine::Vector3 &local) const {
  return origin + railRight_ * local.x + kWorldUp * local.y +
         railForward_ * local.z;
}

void StageIntro::CalcHover(float time, float &bobY, float &roll) const {
  float ramp = (std::min)(time / config_.hoverRampSec, 1.0f);
  float phase = 2.0f * std::numbers::pi_v<float> * time / config_.bobPeriod;
  bobY = config_.bobHeight * std::sin(phase) * ramp;
  roll = config_.bobRoll * std::sin(phase + config_.rollPhaseOffset) * ramp;
}

void StageIntro::DrawImGui() {
#ifdef USE_IMGUI
  ImGui::Text("Time %.2f / %.2f", timer_, GetEndTime());
  ImGui::RadioButton("Roar Camera: Follow (A)", &config_.roarCamera,
                     static_cast<int>(RoarCamera::Follow));
  ImGui::SameLine();
  ImGui::RadioButton("Showcase (B)", &config_.roarCamera,
                     static_cast<int>(RoarCamera::Showcase));
  ImGui::SeparatorText("Timing");
  ImGui::DragFloat("Burst Time", &config_.burstTime, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Swell Lead Sec", &config_.swellLeadSec, 0.01f, 0.0f, 2.0f);
  ImGui::DragFloat("Rise Sec", &config_.riseSec, 0.01f, 0.1f, 5.0f);
  ImGui::DragFloat("Crane Start Time", &config_.craneStartTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Crane Sec", &config_.craneSec, 0.01f, 0.1f, 5.0f);
  ImGui::SliderFloat("Crane Look Delay", &config_.craneLookDelay, 0.0f, 0.95f);
  ImGui::DragFloat("Turn Start Time", &config_.turnStartTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Turn Sec", &config_.turnSec, 0.01f, 0.1f, 5.0f);
  ImGui::SeparatorText("Roar Timing");
  ImGui::DragFloat("Rail Start Time", &config_.railStartTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Rail Ramp Sec", &config_.railRampSec, 0.01f, 0.1f, 5.0f);
  ImGui::DragFloat("Crouch Start Time", &config_.crouchStartTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Crouch Peak Time", &config_.crouchPeakTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Roar Sound Time", &config_.roarSoundTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Roar Peak Time", &config_.roarPeakTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Tremble Fade Time", &config_.trembleFadeTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Roar End Time", &config_.roarEndTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Launch Peak Time", &config_.launchPeakTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Gesture End Time", &config_.gestureEndTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Hud Start Time", &config_.hudStartTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Hud Sec", &config_.hudSec, 0.01f, 0.01f, 5.0f);
  ImGui::DragFloat("Control Start Time", &config_.controlStartTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Control Sec", &config_.controlSec, 0.01f, 0.01f, 5.0f);
  ImGui::DragFloat("Camera Return Time", &config_.cameraReturnTime, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Camera Return Sec", &config_.cameraReturnSec, 0.01f, 0.01f, 5.0f);
  ImGui::SeparatorText("Roar Body");
  ImGui::SliderFloat("Crouch Body Pitch", &config_.crouchBodyPitch, -1.0f, 1.0f);
  ImGui::SliderFloat("Roar Body Pitch", &config_.roarBodyPitch, -1.0f, 1.0f);
  ImGui::SliderFloat("Launch Body Pitch", &config_.launchBodyPitch, -1.0f, 1.0f);
  ImGui::DragFloat("Crouch Body Lift", &config_.crouchBodyLift, 0.01f);
  ImGui::DragFloat("Roar Body Lift", &config_.roarBodyLift, 0.01f);
  ImGui::DragFloat("Launch Body Lift", &config_.launchBodyLift, 0.01f);
  ImGui::DragFloat3("Body Pivot", &config_.bodyPivot.x, 0.05f);
  ImGui::DragFloat3("Roar Camera Offset", &config_.roarCameraOffset.x, 0.1f);
  ImGui::DragFloat3("Roar Look Offset", &config_.roarLookOffset.x, 0.1f);
  ImGui::DragFloat("Roar Shake", &config_.roarShake, 0.005f, 0.0f, 1.0f);
  ImGui::SeparatorText("Position");
  ImGui::DragFloat3("Hover Offset", &config_.hoverOffset.x, 0.1f);
  ImGui::DragFloat("Rise Start Depth", &config_.riseStartDepth, 0.1f, 0.0f, 30.0f);
  ImGui::DragFloat3("Low Camera Offset", &config_.lowCameraOffset.x, 0.1f);
  ImGui::DragFloat("Low Look Height", &config_.lowLookHeight, 0.1f);
  ImGui::DragFloat3("Reveal Camera Offset", &config_.revealCameraOffset.x, 0.1f);
  ImGui::DragFloat3("Reveal Look Offset", &config_.revealLookOffset.x, 0.1f);
  ImGui::DragFloat("Dive Depth", &config_.diveDepth, 0.05f);
  ImGui::SeparatorText("Motion");
  ImGui::SliderFloat("Rise Pitch", &config_.risePitch, -1.5f, 0.0f);
  ImGui::SliderFloat("Hover Pitch", &config_.hoverPitch, -0.5f, 0.5f);
  ImGui::SliderFloat("Max Turn Pitch", &config_.maxTurnPitch, 0.0f, 1.2f);
  ImGui::SliderFloat("Turn Bank", &config_.turnBank, 0.0f, 1.5f);
  ImGui::DragFloat("Bob Height", &config_.bobHeight, 0.01f);
  ImGui::DragFloat("Bob Period", &config_.bobPeriod, 0.05f, 0.1f, 10.0f);
  ImGui::DragFloat("Bob Roll", &config_.bobRoll, 0.005f);
  ImGui::DragFloat("Follow Lag Sec", &config_.followLagSec, 0.005f, 0.005f, 1.0f);
  ImGui::DragFloat("Burst Shake", &config_.burstShake, 0.01f);
  ImGui::DragFloat("Burst Shake Sec", &config_.burstShakeSec, 0.01f, 0.01f, 2.0f);
  ImGui::SliderFloat("Low Camera Fov", &config_.lowCameraFov, 0.3f, 1.5f);
  ImGui::SeparatorText("Wing (strength / freq / fold / asym)");
  ImGui::DragFloat4("Rise Wing", &config_.riseWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("Hover Wing", &config_.hoverWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("Dive Wing", &config_.diveWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("End Wing", &config_.endWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::SliderFloat("Rise Wing Hover", &config_.riseWing.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("Hover Wing Hover", &config_.hoverWing.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("Dive Wing Hover", &config_.diveWing.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("End Wing Hover", &config_.endWing.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("Dive Wing Ratio", &config_.diveWingRatio, 0.0f, 1.0f);
  ImGui::ColorEdit3("Puff Color", &config_.puffColor.x);
  ImGui::SeparatorText("Objective Card");
  text_->DrawImGui();
  if (ImGui::CollapsingHeader("Stage Intro Config")) {
    DrawConfigImGui(kStageIntroConfigPath, config_);
  }
#endif
}

void StageIntro::DrawCloudSeaImGui(const Engine::Vector3 &focus,
                                   const Engine::Vector3 &forward) {
#ifdef USE_IMGUI
  ImGui::SeparatorText("Cloud Sea Events");
  if (ImGui::TreeNode("Swell / Tear")) {
    ImGui::DragFloat("Swell Radius", &config_.swellRadius, 0.1f, 0.5f, 100.0f);
    ImGui::DragFloat("Swell Height", &config_.swellHeight, 0.05f, 0.0f, 20.0f);
    ImGui::SliderFloat("Swell Crack", &config_.swellCrack, 0.0f, 1.0f);
    ImGui::DragFloat("Swell Fall Sec", &config_.swellFallSec, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Tear Radius", &config_.tearRadius, 0.1f, 0.5f, 50.0f);
    ImGui::DragFloat("Tear Lip", &config_.tearLip, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("Tear Open Sec", &config_.tearOpenSec, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Tear Hold Sec", &config_.tearHoldSec, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Tear Close Sec", &config_.tearCloseSec, 0.01f, 0.0f, 10.0f);
    ImGui::TreePop();
  }

  if (!cloudSeaEvents_) {
    return;
  }
  // その場で起こす：盛り上がり・裂け目はドラゴンの前方に置く
  ImGui::DragFloat("Trigger Ahead Distance", &config_.triggerAheadDistance, 0.5f,
                   0.0f, 200.0f);
  const Engine::Vector3 flatForward = Engine::Normalize(Engine::Vector3{forward.x, 0.0f, forward.z});
  const Engine::Vector3 ahead = focus + flatForward * config_.triggerAheadDistance;
  const float now = cloudSeaEvents_->GetTime();
  if (ImGui::Button("Swell")) {
    cloudSeaEvents_->Add(MakeSwellEvent(now, ahead));
  }
  ImGui::SameLine();
  if (ImGui::Button("Tear")) {
    cloudSeaEvents_->Add(MakeTearEvent(now, ahead));
  }
  ImGui::SameLine();
  if (ImGui::Button("Swell + Tear")) {
    cloudSeaEvents_->Add(MakeSwellEvent(now, ahead));
    cloudSeaEvents_->Add(MakeTearEvent(now + config_.swellLeadSec, ahead));
  }
  ImGui::SameLine();
  if (ImGui::Button("Clear Events")) {
    cloudSeaEvents_->Clear();
  }
#endif
}
