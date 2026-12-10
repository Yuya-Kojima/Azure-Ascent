#include "StageIntro.h"
#include "Camera/GameCamera.h"
#include "Camera/RailCamera.h"
#include "Render/Particle/BillboardParticleEmitter.h"
#include "CaptionCard.h"
#include <algorithm>

#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace {
// 1フレームの時間（秒）
const float kFrameSec = 1.0f / 60.0f;
// 真上
const Vector3 kWorldUp = {0.0f, 1.0f, 0.0f};

/// <summary>
/// 目標カード（画面の上に「第一空域」と「天空を奪還せよ」）の時刻と置き場所
/// </summary>
CaptionCard::Settings MakeObjectiveCardSettings() {
  CaptionCard::Settings settings;
  settings.upperPath = "resources/UI/StageIntro/stage_name.png";
  settings.lowerPath = "resources/UI/StageIntro/objective.png";
  settings.cardInTime = 2.75f;
  settings.cardOutTime = 4.2f;
  settings.lineY = 100.0f;
  settings.lineWidth = 560.0f;
  settings.upperY = 72.0f;
  settings.lowerY = 150.0f;
  return settings;
}

// 雲の粒の出し方 1 つぶんの決まった値（大きさは x・y・z に同じ値を入れる）
struct CloudPuffSpec {
  uint32_t count;         // 一度に出す数
  Vector3 velocityRandom; // 初速のばらつき（±）
  float lifeMin;          // 最短寿命（秒）
  float lifeMax;          // 最長寿命（秒）
  float baseScale;        // 生まれたときの大きさ
  float scaleRandom;      // 大きさのばらつき
  float scaleVelocity;    // 1 秒あたりに広がる量
};
// 突き破った瞬間：一度にたくさん、大きくはね上げる
const CloudPuffSpec kBurstPuff = {36, {3.0f, 2.0f, 3.0f}, 0.5f, 1.0f, 0.4f, 0.5f, 2.5f};
// 盛り上がり：細い湯気を 1 粒ずつ
const CloudPuffSpec kSwellPuff = {1, {0.5f, 0.8f, 0.5f}, 0.4f, 0.7f, 0.4f, 0.3f, 1.2f};
// 突き破った直後：上昇するドラゴンの後ろに 2 粒ずつ
const CloudPuffSpec kTrailPuff = {2, {0.8f, 0.8f, 0.8f}, 0.3f, 0.5f, 0.3f, 0.3f, 1.0f};
} // namespace

StageIntro::StageIntro() : camera_(std::make_unique<GameCamera>()) {}

StageIntro::~StageIntro() = default;

void StageIntro::Initialize(SpriteRenderer *spriteRenderer,
                            CloudSeaEvents *cloudSeaEvents) {
  cloudSeaEvents_ = cloudSeaEvents;

  cloudParticles_ = std::make_unique<BillboardParticleEmitter>();
  cloudParticles_->Initialize("resources/cloud_puff.png");
  cloudParticles_->SetBlendMode(IParticleEmitter::BlendMode::Alpha);

  text_ = std::make_unique<CaptionCard>();
  text_->Initialize(spriteRenderer, MakeObjectiveCardSettings());
}

void StageIntro::Start(const RailCamera &railCamera,
                       const Vector3 &dragonEndPos,
                       const Vector3 &dragonEndRot, float seaHeight) {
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
  Vector3 forward = railCamera.GetRailForward();
  railForward_ = Normalize(Vector3{forward.x, 0.0f, forward.z});
  railRight_ = Normalize(Cross(kWorldUp, railForward_));
  liveRailForward_ = railForward_;
  liveRailRight_ = railRight_;

  // レールカメラの位置・画角と、見ている点
  const float kRailLookDistance = 10.0f;
  railCameraPos_ = railCamera.GetTranslate();
  railLookPos_ = railCameraPos_ + railCamera.GetForward() * kRailLookDistance;
  railCameraFov_ = railCamera.GetFov();
  liveRailCameraPos_ = railCameraPos_;
  liveRailLookPos_ = railLookPos_;
  liveRailCameraFov_ = railCameraFov_;

  // 各ショットの位置
  hoverPos_ = ToWorld(dragonEndPos_, hoverOffset_);
  burstPos_ = {hoverPos_.x, seaHeight, hoverPos_.z};
  riseStartPos_ = burstPos_ - kWorldUp * riseStartDepth_;
  lowCameraPos_ = ToWorld(burstPos_, lowCameraOffset_);
  lowLookPos_ = burstPos_ + kWorldUp * lowLookHeight_;
  revealCameraPos_ = ToWorld(hoverPos_, revealCameraOffset_);
  revealLookPos_ = ToWorld(hoverPos_, revealLookOffset_);

  // 雲の粒を飛ばす向き：S4・S5 のカメラから突き破る点へ向かう水平の向き
  Vector3 away = burstPos_ - lowCameraPos_;
  awayFromCamera_ = Normalize(Vector3{away.x, 0.0f, away.z});

  // 上昇を始める時刻：雲海の面を通る時刻が burstTime_ になるよう逆算する
  // 上昇は EaseOutQuad（進んだ割合 = 1 - (1 - s)^2）なので、
  // 割合 f を進む時間の割合 s は 1 - √(1 - f)
  float riseDistance = hoverPos_.y - riseStartPos_.y;
  float surfaceRatio = std::clamp(riseStartDepth_ / riseDistance, 0.0f, 1.0f);
  float surfaceTimeRatio = 1.0f - std::sqrt(1.0f - surfaceRatio);
  riseStartTime_ = burstTime_ - surfaceTimeRatio * riseSec_;

  dragonPos_ = riseStartPos_;
  dragonRot_ = {risePitch_, dragonEndRot_.y, 0.0f};
  followLookPos_ = lowLookPos_;

  // 雲海の出来事：突き破る点で盛り上がり → 裂け目
  if (cloudSeaEvents_) {
    cloudSeaEvents_->Clear();
    cloudSeaEvents_->SetTime(0.0f);
    cloudSeaEvents_->Add(
        MakeSwellEvent(burstTime_ - swellLeadSec_, burstPos_));
    cloudSeaEvents_->Add(MakeTearEvent(burstTime_, burstPos_));
  }

  text_->Start();
}

void StageIntro::Skip() {
  if (isFinished_) {
    return;
  }
  // 溜めの直前まで進める（雲海を突き破る雲の粒は出さない）
  timer_ = (std::max)(timer_, crouchStartTime_);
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
  const float kRailLookDistance = 10.0f;
  liveRailOrigin_ = railCamera.GetRailPosition();
  Vector3 forward = railCamera.GetRailForward();
  liveRailForward_ = Normalize(Vector3{forward.x, 0.0f, forward.z});
  liveRailRight_ = Normalize(Cross(kWorldUp, liveRailForward_));
  // 曲がった角度は -π 〜 π に収める
  railYawDelta_ = std::remainder(
      std::atan2(liveRailForward_.x, liveRailForward_.z) -
          std::atan2(railForward_.x, railForward_.z),
      2.0f * std::numbers::pi_v<float>);
  liveRailCameraPos_ = railCamera.GetTranslate();
  liveRailLookPos_ = liveRailCameraPos_ + railCamera.GetForward() * kRailLookDistance;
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
  float riseEndTime = riseStartTime_ + riseSec_;

  if (timer_ < riseStartTime_) {
    //===========================
    // 雲海の下で待つ
    //===========================
    dragonPos_ = riseStartPos_;
    dragonRot_ = {risePitch_, dragonEndRot_.y, 0.0f};
  } else if (timer_ < riseEndTime) {
    //===========================
    // S5 上昇：雲海の面を最速で抜け、頂点で止まる（EaseOutQuad）
    // 機首は上昇の終わりの方で水平に戻す
    //===========================
    const float kLevelOffStart = 0.6f; // 上昇の何割から機首を戻し始めるか
    float progress = (timer_ - riseStartTime_) / riseSec_;
    dragonPos_ = Lerp(riseStartPos_, hoverPos_, EaseOutQuad(progress));
    float levelOff = EaseInOutCubic(std::clamp(
        (progress - kLevelOffStart) / (1.0f - kLevelOffStart), 0.0f, 1.0f));
    dragonRot_ = {Lerp(risePitch_, hoverPitch_, levelOff), dragonEndRot_.y,
                  0.0f};
  } else if (timer_ < turnStartTime_) {
    //===========================
    // S6 頂点で止まり、ゆっくり上下しながら体を傾ける
    //===========================
    float bobY = 0.0f;
    float roll = 0.0f;
    CalcHover(timer_ - riseEndTime, bobY, roll);
    dragonPos_ = hoverPos_ + kWorldUp * bobY;
    dragonRot_ = {hoverPitch_, dragonEndRot_.y, roll};
  } else {
    //===========================
    // S7 止まっていた位置から、中間が下がる弧（2次ベジェ曲線）を描いて終了位置へ
    // B(e) = (1-e)^2 * 始点 + 2(1-e)e * 中間 + e^2 * 終点
    //===========================
    float progress = (std::min)((timer_ - turnStartTime_) / turnSec_, 1.0f);
    float ease = EaseInOutCubic(progress);

    float bobY = 0.0f;
    float roll = 0.0f;
    CalcHover(turnStartTime_ - riseEndTime, bobY, roll);
    Vector3 from = hoverPos_ + kWorldUp * bobY;
    Vector3 mid = (from + dragonEndPos_) * 0.5f - kWorldUp * diveDepth_;

    float inv = 1.0f - ease;
    dragonPos_ = from * (inv * inv) + mid * (2.0f * inv * ease) +
                 dragonEndPos_ * (ease * ease);

    // 進む向き：ベジェ曲線の接線 B'(e) = 2(1-e)(中間 - 始点) + 2e(終点 - 中間)
    Vector3 tangent =
        (mid - from) * (2.0f * inv) + (dragonEndPos_ - mid) * (2.0f * ease);
    float horizontal = std::sqrt(tangent.x * tangent.x + tangent.z * tangent.z);
    float pathPitch = std::clamp(std::atan2(-tangent.y, horizontal),
                                 -maxTurnPitch_, maxTurnPitch_);
    // 体の傾き：横（レールの右）へ進む割合に合わせて、進む側の翼を下げる（右へ進むと負）
    float sideRatio = horizontal > 0.0f ? Dot(tangent, railRight_) / horizontal
                                        : 0.0f;
    float bankRoll = -turnBank_ * sideRatio;

    // 機首：止まっていたときの角度 → 進む向き → 終了時の角度
    const float kEnterRatio = 0.3f;  // 進む向きに合わせきるまでの割合
    const float kSettleStart = 0.7f; // 終了時の角度へ戻し始める割合
    float enter = EaseInOutCubic((std::min)(progress / kEnterRatio, 1.0f));
    float settle = EaseInOutCubic(std::clamp(
        (progress - kSettleStart) / (1.0f - kSettleStart), 0.0f, 1.0f));
    float pitch = Lerp(Lerp(hoverPitch_, pathPitch, enter), dragonEndRot_.x,
                       settle);
    float bank = Lerp(Lerp(roll, bankRoll, enter), dragonEndRot_.z, settle);
    dragonRot_ = {pitch, dragonEndRot_.y, bank};

    if (progress >= 1.0f) {
      dragonPos_ = dragonEndPos_;
      dragonRot_ = dragonEndRot_;
    }
  }

  //===========================
  // S8 操作開始の位置に着いてからも、操作が効ききるまでゆっくり上下させ、体を傾ける
  //===========================
  float arriveTime = turnStartTime_ + turnSec_;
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

Vector3 StageIntro::FollowRail(const Vector3 &startPosition) const {
  // Start の時点のレールから見た右・上・前の量を求め、今のレールの右・上・前で組み立て直す
  Vector3 offset = startPosition - railOrigin_;
  float right = Dot(offset, railRight_);
  float forward = Dot(offset, railForward_);
  return liveRailOrigin_ + liveRailRight_ * right + kWorldUp * offset.y +
         liveRailForward_ * forward;
}

Vector3 StageIntro::GetDragonEndPosition() const {
  return FollowRail(dragonEndPos_);
}

float StageIntro::GetHudAlpha() const {
  if (isFinished_) {
    return 1.0f;
  }
  return EaseInOutCubic(
      std::clamp((timer_ - hudStartTime_) / hudSec_, 0.0f, 1.0f));
}

void StageIntro::ApplyGestureBody(const DragonWingAnimator::Gesture &gesture) {
  float pitch = gesture.crouch * crouchBodyPitch_ +
                gesture.roar * roarBodyPitch_ +
                gesture.launch * launchBodyPitch_;
  float lift = gesture.crouch * crouchBodyLift_ +
               gesture.roar * roarBodyLift_ + gesture.launch * launchBodyLift_;

  // 原点（足元）まわりの回転を体の中心（bodyPivot_）まわりにするため、中心がずれた分を戻す
  // 機首を下げる向き（正）に a 回すと、点 (y, z) は (y cos a - z sin a, y sin a + z cos a) へ移る
  float c = std::cos(pitch);
  float s = std::sin(pitch);
  float rotatedY = bodyPivot_.y * c - bodyPivot_.z * s;
  float rotatedZ = bodyPivot_.y * s + bodyPivot_.z * c;
  dragonPos_ += kWorldUp * (bodyPivot_.y - rotatedY + lift) +
                railForward_ * (bodyPivot_.z - rotatedZ);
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
  if (timer_ < crouchPeakTime_) {
    // 通常 → 溜め
    gesture.crouch =
        EaseInOutCubic(progress(crouchStartTime_, crouchPeakTime_));
  } else if (timer_ < roarPeakTime_) {
    // 溜め → 吠える（声が大きくなるまでに一気に起こす）
    float rise = EaseOutCubic(progress(crouchPeakTime_, roarPeakTime_));
    gesture.crouch = 1.0f - rise;
    gesture.roar = rise;
  } else if (timer_ < roarEndTime_) {
    gesture.roar = 1.0f;
  } else if (timer_ < launchPeakTime_) {
    // 吠える → 飛び出しの一打ち（翼を打ち下ろす）
    float beat = EaseInOutCubic(progress(roarEndTime_, launchPeakTime_));
    gesture.roar = 1.0f - beat;
    gesture.launch = beat;
  } else {
    // 一打ち → 通常の飛行（羽ばたきが戻ってくる）
    gesture.launch =
        1.0f - EaseInOutCubic(progress(launchPeakTime_, gestureEndTime_));
  }
  gesture.tremble = CalcTremble();
  return gesture;
}

float StageIntro::CalcTremble() const {
  // 声が鳴ってから姿勢を起こしきるまでで強め、最大を過ぎたら吠える姿勢を解くまでに弱める
  if (timer_ < roarSoundTime_ || timer_ >= roarEndTime_) {
    return 0.0f;
  }
  if (timer_ < roarPeakTime_) {
    return (timer_ - roarSoundTime_) / (roarPeakTime_ - roarSoundTime_);
  }
  if (timer_ < trembleFadeTime_) {
    return 1.0f;
  }
  return 1.0f - (timer_ - trembleFadeTime_) / (roarEndTime_ - trembleFadeTime_);
}

float StageIntro::GetEndTime() const {
  return (std::max)({gestureEndTime_, controlStartTime_ + controlSec_,
                     hudStartTime_ + hudSec_,
                     cameraReturnTime_ + cameraReturnSec_,
                     turnStartTime_ + turnSec_});
}

float StageIntro::GetRailSpeedRatio() const {
  if (isFinished_) {
    return 1.0f;
  }
  return EaseInOutCubic(
      std::clamp((timer_ - railStartTime_) / railRampSec_, 0.0f, 1.0f));
}

float StageIntro::GetControlRatio() const {
  if (isFinished_) {
    return 1.0f;
  }
  return EaseInOutCubic(
      std::clamp((timer_ - controlStartTime_) / controlSec_, 0.0f, 1.0f));
}

bool StageIntro::ConsumeRoarCue() {
  if (isFinished_ || isRoarCued_ || timer_ < roarSoundTime_) {
    return false;
  }
  isRoarCued_ = true;
  return true;
}

void StageIntro::UpdateCamera() {
  Vector3 cameraPos = lowCameraPos_;
  Vector3 lookPos = lowLookPos_;
  float fov = lowCameraFov_;

  if (timer_ >= burstTime_) {
    //===========================
    // S5 突き破ったあとは、ドラゴンに少し遅れてついて行く点を見る
    // 毎フレーム、差の (1 - e^(-1フレーム/時定数)) だけ近づける
    //===========================
    float follow = 1.0f - std::exp(-kFrameSec / followLagSec_);
    followLookPos_ = Lerp(followLookPos_, dragonPos_, follow);
    lookPos = followLookPos_;
  }

  if (timer_ >= craneStartTime_) {
    //===========================
    // S6 カメラがドラゴンの後ろ上へ上がる
    // 見る点は、カメラが移動の途中まで上がってからドラゴンから前方の空へ移す
    //===========================
    float progress = (std::min)((timer_ - craneStartTime_) / craneSec_, 1.0f);
    cameraPos = Lerp(lowCameraPos_, revealCameraPos_, EaseInOutCubic(progress));
    float lookEase = EaseInOutCubic(std::clamp(
        (progress - craneLookDelay_) / (1.0f - craneLookDelay_), 0.0f, 1.0f));
    lookPos = Lerp(followLookPos_, revealLookPos_, lookEase);
  }

  if (timer_ >= turnStartTime_) {
    //===========================
    // S7 位置・見る点・画角を、吠える間のカメラ（レールカメラか、右後ろの低い位置）へ移す
    // 見る点を補間するので、途中もドラゴンが画面に残る
    //===========================
    Vector3 roarCameraPos = railCameraPos_;
    Vector3 roarLookPos = railLookPos_;
    if (roarCamera_ == RoarCamera::Showcase) {
      roarCameraPos = ToWorld(dragonEndPos_, roarCameraOffset_);
      roarLookPos = ToWorld(dragonEndPos_, roarLookOffset_);
    }
    float ease = EaseInOutCubic(
        (std::min)((timer_ - turnStartTime_) / turnSec_, 1.0f));
    cameraPos = Lerp(revealCameraPos_, roarCameraPos, ease);
    lookPos = Lerp(revealLookPos_, roarLookPos, ease);
    fov = Lerp(lowCameraFov_, railCameraFov_, ease);
  }

  // ここまでは Start の時点のレールを基準に求めたので、今のレールの位置と向きへ移す
  cameraPos = FollowRail(cameraPos);
  lookPos = FollowRail(lookPos);

  //===========================
  // S8 飛び出しに合わせて、今のレールカメラへ移る（移りきると操作中のカメラと同じになる）
  //===========================
  if (timer_ >= cameraReturnTime_) {
    float ease = EaseInOutCubic(
        (std::min)((timer_ - cameraReturnTime_) / cameraReturnSec_, 1.0f));
    cameraPos = Lerp(cameraPos, liveRailCameraPos_, ease);
    lookPos = Lerp(lookPos, liveRailLookPos_, ease);
    fov = Lerp(fov, liveRailCameraFov_, ease);
  }

  Vector3 cameraRot = LookRotation(cameraPos, lookPos);

  // 吠える間の揺れ：震えと同じ強さで、突き破った瞬間の揺れと同じ形に揺らす
  float roarPower = roarShake_ * CalcTremble();
  if (roarPower > 0.0f) {
    float elapsed = timer_ - roarSoundTime_;
    cameraPos += Vector3{std::sin(elapsed * 53.0f),
                         std::sin(elapsed * 71.0f + 1.3f),
                         std::sin(elapsed * 37.0f + 0.7f)} *
                 roarPower;
  }

  // 突き破った瞬間の揺れ：3つの周波数のsinでずらし、残り時間の2乗で弱める
  if (timer_ >= burstTime_) {
    float elapsed = timer_ - burstTime_;
    float remain = 1.0f - (std::min)(elapsed / burstShakeSec_, 1.0f);
    float power = burstShake_ * remain * remain;
    cameraPos += Vector3{std::sin(elapsed * 53.0f),
                         std::sin(elapsed * 71.0f + 1.3f),
                         std::sin(elapsed * 37.0f + 0.7f)} *
                 power;
  }

  camera_->SetTranslate(cameraPos);
  camera_->SetRotate(cameraRot);
  camera_->SetFovY(fov);
  camera_->Update();
}

void StageIntro::EmitCloudParticles() {
  const float kTrailSec = 0.3f;     // 突き破ったあと、後ろに雲を引く時間（秒）
  const float kTailDistance = 2.5f; // ドラゴンの位置から雲を引く位置までの距離（下向き）
  const float kFullTurn = 2.0f * std::numbers::pi_v<float>;

  float swellStartTime = burstTime_ - swellLeadSec_;

  // 粒は小さく生んで広げる（不透明度は生まれたときが最大で、寿命に合わせて下がる）
  // 速さには、カメラから遠ざかる向き（awayFromCamera_）を乱れの幅より大きく入れる
  // spec の決まった値に、場面ごとに計算した位置・出る範囲・初速を足して粒を出す
  const auto emitPuff = [&](const CloudPuffSpec &spec, const Vector3 &position,
                            const Vector3 &spawnRandom, const Vector3 &baseVelocity) {
    ParticleEmitDesc desc{};
    desc.color = {puffColor_.x, puffColor_.y, puffColor_.z, 1.0f};
    desc.rotateRandom = {0.0f, 0.0f, kFullTurn};
    desc.position = position;
    desc.count = spec.count;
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

  if (!hasBurst_ && timer_ >= burstTime_) {
    //===========================
    // 突き破った瞬間：雲の粒を奥と上へはね上げる
    //===========================
    const float kAwaySpeed = 4.0f; // カメラから遠ざかる速さ
    const float kUpSpeed = 6.0f;   // 上へ向かう速さ
    hasBurst_ = true;
    emitPuff(kBurstPuff, burstPos_, {1.5f, 0.2f, 1.5f},
             awayFromCamera_ * kAwaySpeed + kWorldUp * kUpSpeed);
  } else if (timer_ >= swellStartTime && timer_ < burstTime_) {
    //===========================
    // S4 盛り上がり：突き破る点から細い湯気が立ちのぼり、だんだん広く・速くなる
    //===========================
    const float kAwaySpeed = 1.0f; // カメラから遠ざかる速さ
    float swell = (timer_ - swellStartTime) / swellLeadSec_;
    float spread = 0.5f + 0.5f * swell;
    emitPuff(kSwellPuff, burstPos_, {spread, 0.0f, spread},
             awayFromCamera_ * kAwaySpeed + kWorldUp * (2.0f + 3.0f * swell));
  } else if (hasBurst_ && timer_ < burstTime_ + kTrailSec) {
    //===========================
    // 突き破った直後：上昇するドラゴンの後ろ（下側）に雲の粒を引く
    //===========================
    const float kAwaySpeed = 1.5f; // カメラから遠ざかる速さ
    const float kFallSpeed = 3.0f; // 下へ落ちる速さ
    emitPuff(kTrailPuff, dragonPos_ - kWorldUp * kTailDistance, {0.5f, 0.5f, 0.5f},
             awayFromCamera_ * kAwaySpeed - kWorldUp * kFallSpeed);
  }
}

void StageIntro::UpdateParticles(const Matrix4x4 &viewMatrix,
                                 const Matrix4x4 &projectionMatrix) {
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

const ICamera *StageIntro::GetCamera() const { return camera_.get(); }

DragonWingAnimator::State StageIntro::GetWingState() const {
  if (timer_ < riseStartTime_ + riseSec_) {
    return riseWing_;
  }
  if (timer_ < turnStartTime_) {
    return hoverWing_;
  }
  if (timer_ < turnStartTime_ + turnSec_ * diveWingRatio_) {
    return diveWing_;
  }
  return endWing_;
}

CloudSeaEvents::Event StageIntro::MakeSwellEvent(float startTime,
                                                 const Vector3 &center) const {
  CloudSeaEvents::Event e;
  e.kind = CloudSeaEvents::Kind::Swell;
  e.startTime = startTime;
  e.riseSec = swellLeadSec_;
  e.riseEase = CloudSeaEvents::Ease::In;
  e.fallSec = swellFallSec_;
  e.fallEase = CloudSeaEvents::Ease::InOut;
  e.position = center;
  e.size = swellRadius_;
  e.amount = swellHeight_;
  e.crack = swellCrack_;
  return e;
}

CloudSeaEvents::Event StageIntro::MakeTearEvent(float startTime,
                                                const Vector3 &center) const {
  CloudSeaEvents::Event e;
  e.kind = CloudSeaEvents::Kind::Tear;
  e.startTime = startTime;
  e.riseSec = tearOpenSec_;
  e.riseEase = CloudSeaEvents::Ease::Out;
  e.holdSec = tearHoldSec_;
  e.fallSec = tearCloseSec_;
  e.fallEase = CloudSeaEvents::Ease::InOut;
  e.position = center;
  e.size = tearRadius_;
  e.amount = tearLip_;
  return e;
}

Vector3 StageIntro::ToWorld(const Vector3 &origin, const Vector3 &local) const {
  return origin + railRight_ * local.x + kWorldUp * local.y +
         railForward_ * local.z;
}

void StageIntro::CalcHover(float time, float &bobY, float &roll) const {
  // 止まり始めの揺れを 0 から立ち上げる時間（秒）
  const float kHoverRampSec = 0.3f;
  // 上下の揺れに対する傾きの位相のずれ（ラジアン）
  const float kRollPhaseOffset = 1.0f;

  float ramp = (std::min)(time / kHoverRampSec, 1.0f);
  float phase = 2.0f * std::numbers::pi_v<float> * time / bobPeriod_;
  bobY = bobHeight_ * std::sin(phase) * ramp;
  roll = bobRoll_ * std::sin(phase + kRollPhaseOffset) * ramp;
}

void StageIntro::DrawImGui() {
#ifdef USE_IMGUI
  ImGui::Text("Time %.2f / %.2f", timer_, GetEndTime());
  int roarCamera = static_cast<int>(roarCamera_);
  ImGui::RadioButton("Roar Camera: Follow (A)", &roarCamera,
                     static_cast<int>(RoarCamera::Follow));
  ImGui::SameLine();
  ImGui::RadioButton("Showcase (B)", &roarCamera,
                     static_cast<int>(RoarCamera::Showcase));
  roarCamera_ = static_cast<RoarCamera>(roarCamera);
  ImGui::SeparatorText("Timing");
  ImGui::DragFloat("Burst Time", &burstTime_, 0.01f, 0.0f, 5.0f);
  ImGui::DragFloat("Swell Lead Sec", &swellLeadSec_, 0.01f, 0.0f, 2.0f);
  ImGui::DragFloat("Rise Sec", &riseSec_, 0.01f, 0.1f, 5.0f);
  ImGui::DragFloat("Crane Start Time", &craneStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Crane Sec", &craneSec_, 0.01f, 0.1f, 5.0f);
  ImGui::SliderFloat("Crane Look Delay", &craneLookDelay_, 0.0f, 0.95f);
  ImGui::DragFloat("Turn Start Time", &turnStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Turn Sec", &turnSec_, 0.01f, 0.1f, 5.0f);
  ImGui::SeparatorText("Roar Timing");
  ImGui::DragFloat("Rail Start Time", &railStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Rail Ramp Sec", &railRampSec_, 0.01f, 0.1f, 5.0f);
  ImGui::DragFloat("Crouch Start Time", &crouchStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Crouch Peak Time", &crouchPeakTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Roar Sound Time", &roarSoundTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Roar Peak Time", &roarPeakTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Tremble Fade Time", &trembleFadeTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Roar End Time", &roarEndTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Launch Peak Time", &launchPeakTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Gesture End Time", &gestureEndTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Hud Start Time", &hudStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Hud Sec", &hudSec_, 0.01f, 0.01f, 5.0f);
  ImGui::DragFloat("Control Start Time", &controlStartTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Control Sec", &controlSec_, 0.01f, 0.01f, 5.0f);
  ImGui::DragFloat("Camera Return Time", &cameraReturnTime_, 0.01f, 0.0f, 10.0f);
  ImGui::DragFloat("Camera Return Sec", &cameraReturnSec_, 0.01f, 0.01f, 5.0f);
  ImGui::SeparatorText("Roar Body");
  ImGui::SliderFloat("Crouch Body Pitch", &crouchBodyPitch_, -1.0f, 1.0f);
  ImGui::SliderFloat("Roar Body Pitch", &roarBodyPitch_, -1.0f, 1.0f);
  ImGui::SliderFloat("Launch Body Pitch", &launchBodyPitch_, -1.0f, 1.0f);
  ImGui::DragFloat("Crouch Body Lift", &crouchBodyLift_, 0.01f);
  ImGui::DragFloat("Roar Body Lift", &roarBodyLift_, 0.01f);
  ImGui::DragFloat("Launch Body Lift", &launchBodyLift_, 0.01f);
  ImGui::DragFloat3("Body Pivot", &bodyPivot_.x, 0.05f);
  ImGui::DragFloat3("Roar Camera Offset", &roarCameraOffset_.x, 0.1f);
  ImGui::DragFloat3("Roar Look Offset", &roarLookOffset_.x, 0.1f);
  ImGui::DragFloat("Roar Shake", &roarShake_, 0.005f, 0.0f, 1.0f);
  ImGui::SeparatorText("Position");
  ImGui::DragFloat3("Hover Offset", &hoverOffset_.x, 0.1f);
  ImGui::DragFloat("Rise Start Depth", &riseStartDepth_, 0.1f, 0.0f, 30.0f);
  ImGui::DragFloat3("Low Camera Offset", &lowCameraOffset_.x, 0.1f);
  ImGui::DragFloat("Low Look Height", &lowLookHeight_, 0.1f);
  ImGui::DragFloat3("Reveal Camera Offset", &revealCameraOffset_.x, 0.1f);
  ImGui::DragFloat3("Reveal Look Offset", &revealLookOffset_.x, 0.1f);
  ImGui::DragFloat("Dive Depth", &diveDepth_, 0.05f);
  ImGui::SeparatorText("Motion");
  ImGui::SliderFloat("Rise Pitch", &risePitch_, -1.5f, 0.0f);
  ImGui::SliderFloat("Hover Pitch", &hoverPitch_, -0.5f, 0.5f);
  ImGui::SliderFloat("Max Turn Pitch", &maxTurnPitch_, 0.0f, 1.2f);
  ImGui::SliderFloat("Turn Bank", &turnBank_, 0.0f, 1.5f);
  ImGui::DragFloat("Bob Height", &bobHeight_, 0.01f);
  ImGui::DragFloat("Bob Period", &bobPeriod_, 0.05f, 0.1f, 10.0f);
  ImGui::DragFloat("Bob Roll", &bobRoll_, 0.005f);
  ImGui::DragFloat("Follow Lag Sec", &followLagSec_, 0.005f, 0.005f, 1.0f);
  ImGui::DragFloat("Burst Shake", &burstShake_, 0.01f);
  ImGui::DragFloat("Burst Shake Sec", &burstShakeSec_, 0.01f, 0.01f, 2.0f);
  ImGui::SliderFloat("Low Camera Fov", &lowCameraFov_, 0.3f, 1.5f);
  ImGui::SeparatorText("Wing (strength / freq / fold / asym)");
  ImGui::DragFloat4("Rise Wing", &riseWing_.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("Hover Wing", &hoverWing_.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("Dive Wing", &diveWing_.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("End Wing", &endWing_.strength, 0.01f, -1.0f, 4.0f);
  ImGui::SliderFloat("Rise Wing Hover", &riseWing_.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("Hover Wing Hover", &hoverWing_.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("Dive Wing Hover", &diveWing_.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("End Wing Hover", &endWing_.hover, 0.0f, 1.0f);
  ImGui::SliderFloat("Dive Wing Ratio", &diveWingRatio_, 0.0f, 1.0f);
  ImGui::ColorEdit3("Puff Color", &puffColor_.x);
  ImGui::SeparatorText("Objective Card");
  text_->DrawImGui();
#endif
}

void StageIntro::DrawCloudSeaImGui(const Vector3 &focus,
                                   const Vector3 &forward) {
#ifdef USE_IMGUI
  ImGui::SeparatorText("Cloud Sea Events");
  if (ImGui::TreeNode("Swell / Tear")) {
    ImGui::DragFloat("Swell Radius", &swellRadius_, 0.1f, 0.5f, 100.0f);
    ImGui::DragFloat("Swell Height", &swellHeight_, 0.05f, 0.0f, 20.0f);
    ImGui::SliderFloat("Swell Crack", &swellCrack_, 0.0f, 1.0f);
    ImGui::DragFloat("Swell Fall Sec", &swellFallSec_, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Tear Radius", &tearRadius_, 0.1f, 0.5f, 50.0f);
    ImGui::DragFloat("Tear Lip", &tearLip_, 0.05f, 0.0f, 10.0f);
    ImGui::DragFloat("Tear Open Sec", &tearOpenSec_, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Tear Hold Sec", &tearHoldSec_, 0.01f, 0.0f, 5.0f);
    ImGui::DragFloat("Tear Close Sec", &tearCloseSec_, 0.01f, 0.0f, 10.0f);
    ImGui::TreePop();
  }

  if (!cloudSeaEvents_) {
    return;
  }
  // その場で起こす：盛り上がり・裂け目はドラゴンの前方に置く
  ImGui::DragFloat("Trigger Ahead Distance", &triggerAheadDistance_, 0.5f,
                   0.0f, 200.0f);
  const Vector3 flatForward = Normalize(Vector3{forward.x, 0.0f, forward.z});
  const Vector3 ahead = focus + flatForward * triggerAheadDistance_;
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
    cloudSeaEvents_->Add(MakeTearEvent(now + swellLeadSec_, ahead));
  }
  ImGui::SameLine();
  if (ImGui::Button("Clear Events")) {
    cloudSeaEvents_->Clear();
  }
#endif
}
