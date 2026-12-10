#pragma once
#include "Actor/DragonWingAnimator.h"
#include "Math/MathUtil.h"
#include "Scene/CloudSeaEvents.h"
#include <memory>
#include <string>

namespace Engine { class GameCamera; }
namespace Engine { class ICamera; }
class RailCamera;
namespace Engine { class BillboardParticleEmitter; }
namespace Engine { class SpriteRenderer; }
class CaptionCard;

/// <summary>
/// ステージ開始演出（絵コンテの S4〜S7）
/// S4 雲が晴れ、雲海が盛り上がる → S5 ドラゴンが雲海を突き破って上昇し、カメラは下から見上げる
/// → S6 カメラがドラゴンの後ろ上へ上がり、前方の空を見せる → S7 ドラゴンは操作開始の位置へ、カメラはレールカメラへ移る
/// → S8 レールが動き出す中でドラゴンが溜めて空へ吠え、一打ちで飛び出す。操作は飛び出しに合わせて少しずつ効かせる
/// 位置はすべて、Start の時点のレールの位置と向きを基準に求め、今のレールの位置と向きへ移す
/// </summary>
class StageIntro {
public:
  /// <summary>
  /// 吠える間のカメラ
  /// </summary>
  enum class RoarCamera {
    Follow,   // プレイ視点（レールカメラ）のまま
    Showcase, // 右後ろの低い位置から見上げ、飛び出しに合わせて後ろへ回り込む
  };

  StageIntro();
  ~StageIntro();

  /// <summary>
  /// 初期化（雲の粒のパーティクルと、目標カードを作る）
  /// </summary>
  /// <param name="cloudSeaEvents">雲海の出来事を登録する先</param>
  void Initialize(Engine::SpriteRenderer *spriteRenderer,
                  CloudSeaEvents *cloudSeaEvents);

  /// <summary>
  /// 演出を開始する
  /// </summary>
  /// <param name="railCamera">演出の最後に重ねるレールカメラ（停止中のもの）</param>
  /// <param name="dragonEndPos">演出終了時（操作開始時）のドラゴンの位置</param>
  /// <param name="dragonEndRot">演出終了時（操作開始時）のドラゴンの向き</param>
  /// <param name="seaHeight">雲海の面の高さ（ワールドのY）</param>
  void Start(const RailCamera &railCamera, const Engine::Vector3 &dragonEndPos,
             const Engine::Vector3 &dragonEndRot, float seaHeight);

  /// <summary>
  /// 飛ばす（溜めの直前まで進め、目標カードを消す。吠える合図は毎回見せる）
  /// </summary>
  void Skip();

  /// <summary>
  /// 止める（演出の途中で Play をやめたとき）
  /// </summary>
  void Stop();

  /// <summary>
  /// 更新（ドラゴンの位置・向き、演出カメラ、雲の粒の発生）
  /// </summary>
  /// <param name="railCamera">今のレールカメラ（進んだ距離と、最後に移るカメラの位置に使う）</param>
  void Update(const RailCamera &railCamera);

  /// <summary>
  /// 雲の粒の更新（ParticleManager の Update と Emit の間で呼ぶ）
  /// </summary>
  void UpdateParticles(const Engine::Matrix4x4 &viewMatrix,
                       const Engine::Matrix4x4 &projectionMatrix);

  /// <summary>
  /// 雲の粒の描画
  /// </summary>
  void DrawParticles();

  /// <summary>
  /// 目標カードの更新
  /// </summary>
  void UpdateCaption();

  /// <summary>
  /// 目標カードの描画
  /// </summary>
  void DrawCaption();

  /// <summary>
  /// 調整用UI
  /// </summary>
  void DrawImGui();

  /// <summary>
  /// 雲海の出来事の調整用UI と、その場で起こすボタン
  /// </summary>
  /// <param name="focus">ドラゴンの位置</param>
  /// <param name="forward">盛り上がり・裂け目を置く前方</param>
  void DrawCloudSeaImGui(const Engine::Vector3 &focus, const Engine::Vector3 &forward);

  bool IsFinished() const { return isFinished_; }
  // 飛ばして先へ進む間か（溜め始める前まで）
  bool CanSkip() const { return !isFinished_ && timer_ < config_.crouchStartTime; }
  // 吠え声からの秒（鳴る前は負）
  float GetTimeSinceRoar() const { return timer_ - config_.roarSoundTime; }
  const Engine::ICamera *GetCamera() const;
  const Engine::Vector3 &GetDragonPosition() const { return dragonPos_; }
  const Engine::Vector3 &GetDragonRotation() const { return dragonRot_; }
  // 操作開始の位置（今のレールの位置と向きに合わせたもの）
  Engine::Vector3 GetDragonEndPosition() const;
  // 今の場面での羽ばたきの状態（上昇: 強く速く → 止まる: 大きくゆっくり → 降りる: 畳み気味 → 通常）
  DragonWingAnimator::State GetWingState() const;
  // 羽ばたきに重ねる姿勢（溜め → 吠える → 飛び出し）
  DragonWingAnimator::Gesture GetGesture() const;

  // レールの速さの割合（0: 止める 〜 1: 通常）
  float GetRailSpeedRatio() const;
  // 操作の効き具合（0: 演出が自機を動かす 〜 1: 操作だけで動かす）
  float GetControlRatio() const;
  // HUD の不透明度（0〜1）
  float GetHudAlpha() const;
  // 操作を効かせ始めたか
  bool IsControlStarted() const {
    return isFinished_ || timer_ >= config_.controlStartTime;
  }
  // 吠え声を鳴らす時刻を過ぎた最初の1回だけ true
  bool ConsumeRoarCue();

private:
  /// <summary>
  /// 終了位置を原点に、x: レールの右, y: 真上, z: レールの前 で表した座標をワールド座標に変換する
  /// </summary>
  Engine::Vector3 ToWorld(const Engine::Vector3 &origin, const Engine::Vector3 &local) const;

  /// <summary>
  /// S6 で止まっている間の上下の揺れ（y の量と、体の傾き）
  /// </summary>
  void CalcHover(float time, float &bobY, float &roll) const;

  /// <summary>
  /// ドラゴンの位置と向きを更新する
  /// </summary>
  void UpdateDragon();

  /// <summary>
  /// 演出カメラを更新する
  /// </summary>
  void UpdateCamera();

  /// <summary>
  /// 雲の粒を発生させる
  /// </summary>
  void EmitCloudParticles();

  /// <summary>
  /// 重ねる姿勢に合わせて、体を起こす・丸める（体の中心まわりに回し、上下させる）
  /// </summary>
  void ApplyGestureBody(const DragonWingAnimator::Gesture &gesture);

  /// <summary>
  /// 吠える声の大きさに合わせた震え・揺れの強さ（0〜1）
  /// </summary>
  float CalcTremble() const;

  /// <summary>
  /// 演出の終わる時刻（姿勢・操作・カメラのうち最後に終わるもの）
  /// </summary>
  float GetEndTime() const;

  /// <summary>
  /// Start の時点のレールを基準に求めた位置を、今のレールの位置と向きへ移す
  /// </summary>
  Engine::Vector3 FollowRail(const Engine::Vector3 &startPosition) const;

  /// <summary>
  /// 雲海の出来事を作る（startTime は出来事の時刻の秒）
  /// </summary>
  CloudSeaEvents::Event MakeSwellEvent(float startTime,
                                       const Engine::Vector3 &center) const;
  CloudSeaEvents::Event MakeTearEvent(float startTime,
                                      const Engine::Vector3 &center) const;

private:
  // 演出カメラ
  std::unique_ptr<Engine::GameCamera> camera_;
  // 雲の粒
  std::unique_ptr<Engine::BillboardParticleEmitter> cloudParticles_;
  // 目標カード
  std::unique_ptr<CaptionCard> text_;
  // 雲海の出来事の登録先
  CloudSeaEvents *cloudSeaEvents_ = nullptr;

  // ステージに入ってからの経過時間（秒）
  float timer_ = 0.0f;
  bool isFinished_ = true;
  // 前のフレームで雲海を突き破っていたか
  bool hasBurst_ = false;
  // 吠え声を鳴らす合図を出したか
  bool isRoarCued_ = false;

  // Start の時点のレールの位置と、今のレールの位置・向き（右・前は水平にしたもの）
  Engine::Vector3 railOrigin_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 liveRailOrigin_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 liveRailRight_ = {1.0f, 0.0f, 0.0f};
  Engine::Vector3 liveRailForward_ = {0.0f, 0.0f, 1.0f};
  float railYawDelta_ = 0.0f; // Start の時点からレールが左右に曲がった角度（ラジアン）
  // 今のレールカメラの位置・見る点・画角
  Engine::Vector3 liveRailCameraPos_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 liveRailLookPos_ = {0.0f, 0.0f, 0.0f};
  float liveRailCameraFov_ = 0.0f;

  // レールの向き（右・前は水平にしたもの）
  Engine::Vector3 railRight_ = {1.0f, 0.0f, 0.0f};
  Engine::Vector3 railForward_ = {0.0f, 0.0f, 1.0f};

  // Start で決まる位置
  Engine::Vector3 dragonEndPos_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 dragonEndRot_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 hoverPos_ = {0.0f, 0.0f, 0.0f};        // S6 で止まる位置（上昇の頂点）
  Engine::Vector3 burstPos_ = {0.0f, 0.0f, 0.0f};        // 雲海を突き破る点
  Engine::Vector3 riseStartPos_ = {0.0f, 0.0f, 0.0f};    // 上昇を始める位置（雲海の下）
  Engine::Vector3 lowCameraPos_ = {0.0f, 0.0f, 0.0f};    // S4・S5 のカメラ位置
  Engine::Vector3 lowLookPos_ = {0.0f, 0.0f, 0.0f};      // S4 でカメラが見る点
  Engine::Vector3 revealCameraPos_ = {0.0f, 0.0f, 0.0f}; // S6 のカメラ位置
  Engine::Vector3 revealLookPos_ = {0.0f, 0.0f, 0.0f};   // S6 でカメラが見る点
  Engine::Vector3 railCameraPos_ = {0.0f, 0.0f, 0.0f};   // レールカメラの位置
  Engine::Vector3 railLookPos_ = {0.0f, 0.0f, 0.0f};     // レールカメラが見る点
  float railCameraFov_ = 0.0f;
  float riseStartTime_ = 0.0f;                   // 上昇を始める時刻（突き破る時刻から逆算）
  Engine::Vector3 awayFromCamera_ = {0.0f, 0.0f, 1.0f};  // S4・S5 のカメラから遠ざかる水平の向き

  // 現在の状態
  Engine::Vector3 dragonPos_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 dragonRot_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 followLookPos_ = {0.0f, 0.0f, 0.0f};   // S5 でカメラが追う点（ドラゴンに遅れてついて行く）

  // 雲の粒の出し方 1 つぶん（大きさは x・y・z に同じ値を入れる）
  struct CloudPuffSpec {
    int count;              // 一度に出す数
    Engine::Vector3 velocityRandom; // 初速のばらつき（±）
    float lifeMin;          // 最短寿命（秒）
    float lifeMax;          // 最長寿命（秒）
    float baseScale;        // 生まれたときの大きさ
    float scaleRandom;      // 大きさのばらつき
    float scaleVelocity;    // 1 秒あたりに広がる量
    Engine::Vector3 spawnRandom;    // 出る範囲（±）
    float awaySpeed;        // カメラから遠ざかる速さ
    float upSpeed;          // 上へ向かう速さ

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("count", count);
      visit("velocityRandom", velocityRandom);
      visit("lifeMin", lifeMin);
      visit("lifeMax", lifeMax);
      visit("baseScale", baseScale);
      visit("scaleRandom", scaleRandom);
      visit("scaleVelocity", scaleVelocity);
      visit("spawnRandom", spawnRandom);
      visit("awaySpeed", awaySpeed);
      visit("upSpeed", upSpeed);
    }
  };

  /// <summary>
  /// ステージの始まりの調整値（resources/config/StageIntroConfig.json）
  /// </summary>
  struct Config {
    //===========================
    // 調整値：時刻（秒。ステージに入ってからの時刻）
    //===========================
    float burstTime = 0.9f;      // 雲海を突き破る時刻
    float swellLeadSec = 0.6f;   // 突き破る何秒前から雲海が盛り上がり始めるか
    float riseSec = 1.2f;        // 上昇の開始から頂点までの時間
    float craneStartTime = 1.8f; // S6 でカメラが上がり始める時刻
    float craneSec = 1.1f;       // S6 でカメラが上がりきるまでの時間
    float craneLookDelay = 0.5f; // S6 のカメラの移動のうち、見る点を前方の空へ移し始める割合
    float turnStartTime = 4.4f;  // S7 を始める時刻
    float turnSec = 1.4f;        // S7 にかける時間

    // S8 吠える・飛び出す（溜め → 吠える → 吠え続ける → 飛び出しの一打ち → 通常の飛行）
    float railStartTime = 5.0f;      // レールが動き出す時刻
    float railRampSec = 1.8f;        // レールが通常の速さになるまでの時間
    float crouchStartTime = 5.45f;   // 溜め始める時刻
    float crouchPeakTime = 5.75f;    // 溜めきる時刻
    float roarSoundTime = 5.8f;      // 吠え声を鳴らす時刻
    float roarPeakTime = 6.0f;       // 吠える姿勢になりきる時刻（声が大きくなる）
    float trembleFadeTime = 6.2f;    // 震えを弱め始める時刻（声が最大を過ぎる）
    float roarEndTime = 6.55f;       // 吠える姿勢を解き始める時刻
    float launchPeakTime = 6.75f;    // 飛び出しの一打ちで翼を打ち下ろしきる時刻
    float gestureEndTime = 7.1f;     // 通常の飛行姿勢に戻りきる時刻
    float hudStartTime = 6.3f;       // HUD を現し始める時刻（声が弱まり始める）
    float hudSec = 0.6f;             // HUD が現れきるまでの時間
    float controlStartTime = 6.85f;  // 操作と照準を効かせ始める時刻（一打ちのあと）
    float controlSec = 0.5f;         // 操作が効ききるまでの時間
    float cameraReturnTime = 6.55f;  // 吠えるカメラからレールカメラへ移り始める時刻
    float cameraReturnSec = 0.55f;   // レールカメラへ移りきるまでの時間

    //===========================
    // 調整値：位置
    // 「終了位置を原点に、x: レールの右, y: 真上, z: レールの前」で表す
    //===========================
    Engine::Vector3 hoverOffset = {-2.0f, 4.0f, -4.0f};       // S6 で止まる位置（終了位置から）
    float riseStartDepth = 6.0f;                      // 上昇を始める位置の、雲海の面からの深さ
    Engine::Vector3 lowCameraOffset = {3.0f, 3.0f, -10.0f};   // S4・S5 のカメラ位置（突き破る点から）
    float lowLookHeight = 2.0f;                       // S4 でカメラが見る点の、突き破る点からの高さ
    Engine::Vector3 revealCameraOffset = {1.5f, 2.0f, -8.0f}; // S6 のカメラ位置（止まる位置から）
    Engine::Vector3 revealLookOffset = {0.0f, 1.0f, 20.0f};   // S6 でカメラが見る点（止まる位置から）
    float diveDepth = 1.5f;                           // S7 で弧の中間が下がる量
    Engine::Vector3 roarCameraOffset = {3.5f, 0.6f, -7.0f};   // 吠えるカメラ（Showcase）の位置（終了位置から）
    Engine::Vector3 roarLookOffset = {0.0f, 2.0f, 1.0f};      // 吠えるカメラが見る点（終了位置から）
    Engine::Vector3 bodyPivot = {0.0f, 1.1f, 0.5f};           // 体を起こす中心（ドラゴンの原点から。x は使わない）

    //===========================
    // 調整値：動き・見た目
    //===========================
    float risePitch = -1.2f;      // 上昇中の機首の角度（ラジアン。負で上を向く）
    float hoverPitch = -0.1f;     // 止まっている間の機首の角度（ラジアン）
    float maxTurnPitch = 0.15f;   // S7 で進む向きに合わせる機首の角度の上限（ラジアン）
    float turnBank = 0.6f;        // S7 で横へ進むときの体の傾き（真横へ進むときの角度。ラジアン）
    float bobHeight = 0.15f;      // 止まっている間の上下の揺れ幅
    float bobPeriod = 2.0f;       // 上下の揺れの周期（秒）
    float bobRoll = 0.06f;        // 止まっている間の体の傾きの大きさ（ラジアン）
    float followLagSec = 0.06f;   // S5 でカメラがドラゴンを追う遅れ（時定数、秒）
    float burstShake = 0.35f;     // 突き破った瞬間のカメラの揺れの大きさ
    float burstShakeSec = 0.35f;  // 揺れが収まるまでの時間（秒）
    float lowCameraFov = 0.87f;   // S4〜S6 のカメラの画角（ラジアン）
    int roarCamera = 0; // 吠える間のカメラ（0: Follow、1: Showcase）
    // 体の起こし（ラジアン。正で機首が下がる）と上下（上が正）。溜め・吠える・飛び出しの姿勢ごと
    float crouchBodyPitch = 0.1f;
    float roarBodyPitch = -0.35f;
    float launchBodyPitch = 0.14f;
    float crouchBodyLift = -0.1f;
    float roarBodyLift = 0.25f;
    float launchBodyLift = 0.15f;
    float roarShake = 0.07f;      // 吠える間のカメラの揺れの大きさ
    Engine::Vector3 puffColor = {0.30f, 0.30f, 0.33f}; // 雲の粒の色（HDR）

    //===========================
    // 調整値：雲海の出来事
    //===========================
    // 盛り上がり（突き破る点が中心。始まりは burstTime - swellLeadSec、だんだん速く高くなる）
    float swellRadius = 12.0f;   // 広がりの半径
    float swellHeight = 3.0f;    // 高さ
    float swellCrack = 1.0f;     // ひびの濃さ
    float swellFallSec = 0.5f;   // 突き破ってから崩れて沈みきるまでの時間
    // 裂け目（突き破る点が中心。burstTime に開き始める）
    float tearRadius = 5.0f;     // 穴の最大の半径
    float tearLip = 1.2f;        // 縁のめくれの高さ
    float tearOpenSec = 0.2f;    // 開ききるまでの時間
    float tearHoldSec = 0.3f;    // 開いたままの時間
    float tearCloseSec = 1.6f;   // 閉じきるまでの時間
    // その場で起こすボタンで、盛り上がり・裂け目を置く前方の距離
    float triggerAheadDistance = 25.0f;

    //===========================
    // 調整値：羽ばたき（強さ, 1秒あたりの回数, 畳み具合, 左右差, 姿勢, 羽ばたきの姿勢の割合）
    //===========================
    DragonWingAnimator::State riseWing = {1.0f, 2.6f, 0.0f, 0.0f, 1.0f, 0.8f};  // 上昇（S5）
    DragonWingAnimator::State hoverWing = {0.9f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f}; // 止まる（S6）
    DragonWingAnimator::State diveWing = {0.3f, 1.5f, 0.6f, 0.0f, 1.0f, 0.0f};  // 降りる（S7 の前半）
    DragonWingAnimator::State endWing = {0.6f, 1.5f, 0.0f, 0.0f, 1.0f, 0.0f};   // 操作開始の前（S7 の後半）
    float diveWingRatio = 0.6f; // S7 のうち、畳み気味で降りる割合

    //===========================
    // 調整値：雲の粒
    //===========================
    // 突き破った瞬間：一度にたくさん、大きくはね上げる
    CloudPuffSpec burstPuff = {36, {3.0f, 2.0f, 3.0f}, 0.5f, 1.0f, 0.4f, 0.5f, 2.5f, {1.5f, 0.2f, 1.5f}, 4.0f, 6.0f};
    // 盛り上がり：細い湯気を 1 粒ずつ
    CloudPuffSpec swellPuff = {1, {0.5f, 0.8f, 0.5f}, 0.4f, 0.7f, 0.4f, 0.3f, 1.2f, {0.5f, 0.0f, 0.5f}, 1.0f, 2.0f};
    // 突き破った直後：上昇するドラゴンの後ろに 2 粒ずつ（上へ向かう速さが負で下へ落ちる）
    CloudPuffSpec trailPuff = {2, {0.8f, 0.8f, 0.8f}, 0.3f, 0.5f, 0.3f, 0.3f, 1.0f, {0.5f, 0.5f, 0.5f}, 1.5f, -3.0f};
    float swellSpreadGrow = 0.5f; // 盛り上がりの粒の出る範囲が、盛り上がりきるまでに広がる量
    float swellUpGrow = 3.0f;     // 盛り上がりの粒の上へ向かう速さが、盛り上がりきるまでに増える量
    float trailSec = 0.3f;        // 突き破ったあと、後ろに雲を引く時間（秒）
    float tailDistance = 2.5f;    // ドラゴンの位置から雲を引く位置までの距離（下向き）

    //===========================
    // 調整値：動きの割合
    //===========================
    float levelOffStart = 0.6f;    // 上昇の何割から機首を戻し始めるか
    float enterRatio = 0.3f;       // S7 で進む向きに合わせきるまでの割合
    float settleStart = 0.7f;      // S7 で終了時の角度へ戻し始める割合
    float hoverRampSec = 0.3f;     // 止まり始めの揺れを 0 から立ち上げる時間（秒）
    float rollPhaseOffset = 1.0f;  // 上下の揺れに対する傾きの位相のずれ（ラジアン）

    //===========================
    // 調整値：目標カード（時刻はステージに入ってからの秒、置き場所は 1280x720 の px）
    //===========================
    float cardInTime = 2.75f;   // 横線が伸び始める時刻
    float cardOutTime = 4.2f;   // 消し始める時刻
    float cardLineY = 100.0f;   // 横線の高さ
    float cardLineWidth = 560.0f; // 横線の長さ
    float cardUpperY = 72.0f;   // 線の上の文字の中心の高さ
    float cardLowerY = 150.0f;  // 線の下の文字の中心の高さ

    template <class Visitor> void Visit(Visitor &&visit) {
      const auto visitWing = [&visit](const std::string &prefix, DragonWingAnimator::State &wing) {
        visit(prefix + "strength", wing.strength);
        visit(prefix + "frequency", wing.frequency);
        visit(prefix + "fold", wing.fold);
        visit(prefix + "asymmetry", wing.asymmetry);
        visit(prefix + "pose", wing.pose);
        visit(prefix + "hover", wing.hover);
        visit(prefix + "sideLag", wing.sideLag);
        visit(prefix + "buckle", wing.buckle);
        visit(prefix + "flail", wing.flail);
        visit(prefix + "response", wing.response);
        visit(prefix + "foldToGlide", wing.foldToGlide);
      };
      const auto visitPuff = [&visit](const std::string &prefix, CloudPuffSpec &puff) {
        puff.Visit([&visit, &prefix](const std::string &key, auto &value) { visit(prefix + key, value); });
      };
      visit("burstTime", burstTime);
      visit("swellLeadSec", swellLeadSec);
      visit("riseSec", riseSec);
      visit("craneStartTime", craneStartTime);
      visit("craneSec", craneSec);
      visit("craneLookDelay", craneLookDelay);
      visit("turnStartTime", turnStartTime);
      visit("turnSec", turnSec);
      visit("railStartTime", railStartTime);
      visit("railRampSec", railRampSec);
      visit("crouchStartTime", crouchStartTime);
      visit("crouchPeakTime", crouchPeakTime);
      visit("roarSoundTime", roarSoundTime);
      visit("roarPeakTime", roarPeakTime);
      visit("trembleFadeTime", trembleFadeTime);
      visit("roarEndTime", roarEndTime);
      visit("launchPeakTime", launchPeakTime);
      visit("gestureEndTime", gestureEndTime);
      visit("hudStartTime", hudStartTime);
      visit("hudSec", hudSec);
      visit("controlStartTime", controlStartTime);
      visit("controlSec", controlSec);
      visit("cameraReturnTime", cameraReturnTime);
      visit("cameraReturnSec", cameraReturnSec);
      visit("hoverOffset", hoverOffset);
      visit("riseStartDepth", riseStartDepth);
      visit("lowCameraOffset", lowCameraOffset);
      visit("lowLookHeight", lowLookHeight);
      visit("revealCameraOffset", revealCameraOffset);
      visit("revealLookOffset", revealLookOffset);
      visit("diveDepth", diveDepth);
      visit("roarCameraOffset", roarCameraOffset);
      visit("roarLookOffset", roarLookOffset);
      visit("bodyPivot", bodyPivot);
      visit("risePitch", risePitch);
      visit("hoverPitch", hoverPitch);
      visit("maxTurnPitch", maxTurnPitch);
      visit("turnBank", turnBank);
      visit("bobHeight", bobHeight);
      visit("bobPeriod", bobPeriod);
      visit("bobRoll", bobRoll);
      visit("followLagSec", followLagSec);
      visit("burstShake", burstShake);
      visit("burstShakeSec", burstShakeSec);
      visit("lowCameraFov", lowCameraFov);
      visit("roarCamera", roarCamera);
      visit("crouchBodyPitch", crouchBodyPitch);
      visit("roarBodyPitch", roarBodyPitch);
      visit("launchBodyPitch", launchBodyPitch);
      visit("crouchBodyLift", crouchBodyLift);
      visit("roarBodyLift", roarBodyLift);
      visit("launchBodyLift", launchBodyLift);
      visit("roarShake", roarShake);
      visit("puffColor", puffColor);
      visit("swellRadius", swellRadius);
      visit("swellHeight", swellHeight);
      visit("swellCrack", swellCrack);
      visit("swellFallSec", swellFallSec);
      visit("tearRadius", tearRadius);
      visit("tearLip", tearLip);
      visit("tearOpenSec", tearOpenSec);
      visit("tearHoldSec", tearHoldSec);
      visit("tearCloseSec", tearCloseSec);
      visit("triggerAheadDistance", triggerAheadDistance);
      visitWing("riseWing.", riseWing);
      visitWing("hoverWing.", hoverWing);
      visitWing("diveWing.", diveWing);
      visitWing("endWing.", endWing);
      visit("diveWingRatio", diveWingRatio);
      visitPuff("burstPuff.", burstPuff);
      visitPuff("swellPuff.", swellPuff);
      visitPuff("trailPuff.", trailPuff);
      visit("swellSpreadGrow", swellSpreadGrow);
      visit("swellUpGrow", swellUpGrow);
      visit("trailSec", trailSec);
      visit("tailDistance", tailDistance);
      visit("levelOffStart", levelOffStart);
      visit("enterRatio", enterRatio);
      visit("settleStart", settleStart);
      visit("hoverRampSec", hoverRampSec);
      visit("rollPhaseOffset", rollPhaseOffset);
      visit("cardInTime", cardInTime);
      visit("cardOutTime", cardOutTime);
      visit("cardLineY", cardLineY);
      visit("cardLineWidth", cardLineWidth);
      visit("cardUpperY", cardUpperY);
      visit("cardLowerY", cardLowerY);
    }
  };

  Config config_; // ステージの始まりの調整値

};
