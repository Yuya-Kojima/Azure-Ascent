#pragma once
#include "Core/GameTime.h"
#include "Actor/EnemyPart.h"
#include "Math/Matrix4x4.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

class InterceptCue;
namespace Engine { class Object3d; }
namespace Engine { class Object3dRenderer; }
class Player;
class RailCamera;

/// <summary>
/// 大蛇の 1 回の出番の決まり（レベルの出し方に書く）
/// </summary>
struct SerpentSpec {
  std::vector<int> coreSegments;          // 溜めの間だけ光って撃てる節の番号（0 が頭）
  float stopSeconds = 0.0f;               // 道筋の初めから、止まって溜める所までの秒数
  float chargeSeconds = 0.0f;             // 溜めの秒数（これが過ぎると電撃）
  float appearSeconds = 0.0f;             // 道筋の初めから、頭が壁の穴から出るまでの秒数
  int zapMax = 0;                         // 電撃 1 回のダメージの上限（0 なら残った光る節の数のまま）
  bool wallZap = false;                   // 電撃を自機でなく壁に走らせる（予告。撃てる節がない）
  bool isFinal = false;                   // 最後の見せ場の出番（光る節を全部撃つと倒れる）
  float warnSeconds = 0.0f;               // 道筋をなぞり始めてから出るまでの前触れの秒数（0 なら前触れなし）
  Engine::Vector3 warnPoint = {0.0f, 0.0f, 0.0f}; // 前触れの灯りの中心（ワールド。出る所の壁の穴）
  float warnYaw = 0.0f;                   // 前触れの灯りの向き（y 回転のラジアン。壁の外向き）
};

/// <summary>
/// 区間 3 の機械の大蛇の 1 回の出番
/// 壁の穴から道筋を這って来て、止まる所で止まって電気を溜める。溜めの間だけ光る節が撃てる
/// 光る節を全部撃てば溜めが止まり、撃ち切れなければ残った節から自機へ電撃が走る。そのあと道筋の残りを這って壁の穴へ潜る
/// 最後の見せ場の出番は、光る節を全部撃つと、その場で揺れて電気をまとい、尾から頭へ順に爆発する
/// 体の節は、頭が通った道筋の上に一定の間隔で並ぶ
/// </summary>
class MechSerpent : public IEnemyPartOwner {
public:
  static constexpr int kSegmentCount = 10; // 頭 + 体の節 9 個

  // 外へ知らせる出来事
  enum class Event {
    Appeared,        // 頭が壁の穴から出た
    ChargeStarted,   // 止まって溜め始めた
    Ended,           // 出番が終わった（最後の見せ場で倒されて爆発し終えた・電撃のあと去り始めた）
    SegmentExploded, // 倒された体の節が 1 個爆発した
    HeadExploded,    // 倒された頭が爆発した
    WallRumbled      // 出る前の前触れで壁が揺れた（前触れの間、決まった間隔で出る）
  };

  // 部品 1 個の決まり（付く節・役・節の中の位置・半分の大きさ・色）。節の中の座標は x 右・y 外（カメラの側）・z 前
  struct PartSpec {
    int segment;
    EnemyPart::Role role;
    Engine::Vector3 localPosition;
    Engine::Vector3 halfSize;
    Engine::Vector4 color;
  };

  MechSerpent();
  ~MechSerpent() override;

  /// <summary>
  /// 機械の大蛇の調整値（resources/config/SerpentConfig.json）。すべての大蛇で共有する
  /// </summary>
  struct Config {
    float segmentSpacing = 17.0f; // 隣り合う節の、道筋の上の間（m）
    float leaveRate = 2.0f; // 去るときに道筋を進む速さの倍率
    float headHalf = 7.0f; // 頭の箱の半分の大きさ（m）
    float segmentHalf = 5.0f; // 体の節の箱の半分の大きさ（m）
    float coreHalf = 3.5f; // 光る節の核（体の節の外側に突き出た箱）の半分の大きさ（m）
    float coreSink = 1.0f; // 核を体の節の外側の面に埋める深さ（m）
    float idlePulseSpeed = 6.0f; // 溜める前の核が脈打つ速さ（ラジアン/秒）
    float glowLead = 0.4f; // 光る節が頭から順に強まり始める、溜めの割合の幅（尾の側の節ほど遅れる）
    float glowRamp = 0.6f; // 光る節 1 個が弱い光から強い光になるまでの、溜めの割合
    float chargeFlashSeconds = 0.2f; // 溜め始めに光る節が白く光る秒数
    float chargeSparkScale = 1.5f; // 溜め始めに光る節から散る火花の大きさの倍率
    float coreBeatScale = 0.25f; // 拍の瞬間に光る節が膨らむ量（元の大きさに対する割合）
    int damagePerLine = 1; // 電撃 1 本のダメージ
    float resultSeconds = 0.5f; // 溜めが止まった・電撃を撃ったあと、去り始めるまでの秒数
    float wallZapLength = 90.0f; // 予告の電撃を壁に走らせる長さ（m、頭から真下へ）
    float flinchSeconds = 0.5f; // 溜めを止められてから体が揺れる秒数
    float flinchAmplitude = 3.0f; // 体が揺れる幅（m、節の外の向き）
    float flinchFrequency = 30.0f; // 体が揺れる速さ（ラジアン/秒）
    float flinchWave = 0.8f; // 隣の節との揺れのずれ（ラジアン）。頭から尾へ波が伝わる
    float dyingLead = 0.6f; // 倒されてから、尾が初めに爆発するまでの秒数
    float dyingStep = 0.2f; // 隣の節が爆発するまでの間（秒）
    float dyingTail = 0.4f; // 頭が爆発してから終わるまでの秒数
    float dyingShake = 1.2f; // 倒された体ががたがた揺れる幅（m）
    float dyingSparkInterval = 0.06f; // 倒された体に電気の火花を出す間隔（秒）
    float dyingSparkScale = 2.5f; // 電気の火花の大きさの倍率
    float explosionScale = 3.0f; // 節 1 個の爆発の大きさの倍率
    float headExplosionScale = 5.0f; // 頭の爆発の大きさの倍率
    float warnLampHalfX = 7.0f; // 前触れの灯りの横の半分の大きさ（m）
    float warnLampHalfY = 7.0f; // 前触れの灯りの縦の半分の大きさ（m）
    float warnLampHalfZ = 0.8f; // 前触れの灯りの厚みの半分（m）
    float warnLampOut = 1.2f; // 前触れの灯りを壁の穴の中心から外へ出す距離（m）
    float warnPulseSpeed = 12.0f; // 前触れの灯りが明滅する速さ（ラジアン/秒）
    float warnLinger = 0.4f; // 出てからも灯りを残す秒数
    float warnShakeInterval = 0.25f; // 前触れの間に壁が揺れる間隔（秒）
    Engine::Vector4 bodyColor = {0.03f, 0.03f, 0.035f, 1.0f}; // 体の節の色（黒に近い機械の色）
    Engine::Vector4 coreDimColor = {0.45f, 0.06f, 0.05f, 1.0f}; // 溜める前の核の脈のいちばん暗い色
    Engine::Vector4 coreIdleColor = {1.1f, 0.16f, 0.12f, 1.0f}; // 溜める前の核の脈のいちばん明るい色
    Engine::Vector4 coreGlowColor = {2.4f, 0.35f, 0.3f, 1.0f}; // 溜まり切った光る節の色（1 を超える明るさで光らせる赤）
    Engine::Vector4 coreBeatColor = {4.0f, 0.8f, 0.5f, 1.0f}; // 拍の瞬間の光る節の色
    Engine::Vector4 coreWhiteHotColor = {4.0f, 3.2f, 2.8f, 1.0f}; // 溜まり切る直前（鳴りっぱなしの間）の光る節の色
    Engine::Vector4 coreFlashColor = {4.0f, 4.0f, 4.0f, 1.0f}; // 溜め始めに光る節が光る白
    Engine::Vector4 warnColor = {2.5f, 0.6f, 0.25f, 1.0f}; // 前触れの灯りのいちばん明るい色
    Engine::Vector4 sparkColor = {1.0f, 0.6f, 0.2f, 1.0f}; // 光る節を撃たれたときの火花の色
    Engine::Vector4 electricColor = {1.4f, 1.2f, 2.0f, 1.0f}; // 倒された体がまとう電気の火花の色（紫がかった白）
    Engine::Vector4 explosionColor = {1.0f, 0.55f, 0.2f, 1.0f}; // 節の爆発の色
    float warnPulseBase = 0.55f; // 前触れの灯りの明るさの真ん中（いちばん明るい色に対する割合）
    float warnPulseRange = 0.45f; // 前触れの灯りが明滅する幅（同じ割合）
    float coreSparkScale = 2.0f; // 光る節を撃たれたときの火花の大きさの倍率

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("segmentSpacing", segmentSpacing);
      visit("leaveRate", leaveRate);
      visit("headHalf", headHalf);
      visit("segmentHalf", segmentHalf);
      visit("coreHalf", coreHalf);
      visit("coreSink", coreSink);
      visit("idlePulseSpeed", idlePulseSpeed);
      visit("glowLead", glowLead);
      visit("glowRamp", glowRamp);
      visit("chargeFlashSeconds", chargeFlashSeconds);
      visit("chargeSparkScale", chargeSparkScale);
      visit("coreBeatScale", coreBeatScale);
      visit("damagePerLine", damagePerLine);
      visit("resultSeconds", resultSeconds);
      visit("wallZapLength", wallZapLength);
      visit("flinchSeconds", flinchSeconds);
      visit("flinchAmplitude", flinchAmplitude);
      visit("flinchFrequency", flinchFrequency);
      visit("flinchWave", flinchWave);
      visit("dyingLead", dyingLead);
      visit("dyingStep", dyingStep);
      visit("dyingTail", dyingTail);
      visit("dyingShake", dyingShake);
      visit("dyingSparkInterval", dyingSparkInterval);
      visit("dyingSparkScale", dyingSparkScale);
      visit("explosionScale", explosionScale);
      visit("headExplosionScale", headExplosionScale);
      visit("warnLampHalfX", warnLampHalfX);
      visit("warnLampHalfY", warnLampHalfY);
      visit("warnLampHalfZ", warnLampHalfZ);
      visit("warnLampOut", warnLampOut);
      visit("warnPulseSpeed", warnPulseSpeed);
      visit("warnLinger", warnLinger);
      visit("warnShakeInterval", warnShakeInterval);
      visit("bodyColor", bodyColor);
      visit("coreDimColor", coreDimColor);
      visit("coreIdleColor", coreIdleColor);
      visit("coreGlowColor", coreGlowColor);
      visit("coreBeatColor", coreBeatColor);
      visit("coreWhiteHotColor", coreWhiteHotColor);
      visit("coreFlashColor", coreFlashColor);
      visit("warnColor", warnColor);
      visit("sparkColor", sparkColor);
      visit("electricColor", electricColor);
      visit("explosionColor", explosionColor);
      visit("warnPulseBase", warnPulseBase);
      visit("warnPulseRange", warnPulseRange);
      visit("coreSparkScale", coreSparkScale);
    }
  };

  /// <summary>
  /// 調整値をファイルから読む（これから出る大蛇から効く）
  /// </summary>
  static void LoadConfig();

  /// <summary>
  /// 調整値の ImGui（保存・読み直しのボタンつき）
  /// </summary>
  static void DrawConfigImGui();


  /// <summary>
  /// 初期化
  /// </summary>
  /// <param name="renderer">箱を描く描画係</param>
  /// <param name="railCamera">進み具合 t とレールの位置を読むカメラ</param>
  /// <param name="player">電撃を当てる自機</param>
  /// <param name="cue">迎撃の印を描く係</param>
  /// <param name="path">頭のワールドの道筋の点（点と点の間は同じ秒数）</param>
  /// <param name="spawnT">出たときのレールの進み具合</param>
  /// <param name="pathSeconds">道筋を走り切る秒数（止まる間は入らない）</param>
  /// <param name="spec">この出番の決まり</param>
  void Initialize(Engine::Object3dRenderer *renderer, const RailCamera *railCamera, Player *player,
                  InterceptCue *cue, const std::vector<Engine::Vector3> &path, float spawnT,
                  float pathSeconds, const SerpentSpec &spec);

  /// <summary>
  /// 部品の決まり（番号の順）
  /// </summary>
  const std::vector<PartSpec> &GetPartSpecs() const { return partSpecs_; }

  /// <summary>
  /// 動かす（世界の時間が進むフレームだけ呼ぶ）
  /// </summary>
  void Update();

  /// <summary>
  /// 箱の行列だけを作り直す（世界が止まっているフレーム）
  /// </summary>
  void UpdateTransform();

  void Draw();

  /// <summary>
  /// 前の呼び出しから起きた出来事を取り出す
  /// </summary>
  std::vector<Event> TakeEvents();

  const Engine::Vector3 &GetHeadPosition() const { return segmentPositions_[0]; }

  /// <summary>
  /// 光る節の核の真ん中（ワールド）。光る節がなければ頭の位置
  /// </summary>
  Engine::Vector3 GetCoreCenter() const;
  bool IsFinal() const { return spec_.isFinal; }
  // 予告（電撃を壁に走らせる、撃てない出番）
  bool IsPreview() const { return spec_.wallZap; }

  /// <summary>
  /// 壁の穴へ潜り終えた・爆発し終えた
  /// </summary>
  bool IsFinished() const;

  // IEnemyPartOwner
  int GetPartCount() const override { return static_cast<int>(partSpecs_.size()); }
  EnemyPart::Spec GetPartSpec(int index) const override;
  void SetPart(int index, EnemyPart *part) override;
  const Engine::Matrix4x4 &GetPartFrame(int index) const override;
  Engine::Vector3 GetPartRotation(int index) const override;
  bool CanPartFire() const override { return false; }
  void OnPartDestroyed(int index) override;
  bool IsPartActive(int index) const override;

private:
  // 状態（MechSerpent.cpp で定義する。大蛇の入れ子のクラスなので、大蛇の private な関数を呼べる）
  class State;         // 基底
  class ApproachState; // 止まる所まで這う
  class ChargeState;   // 止まって溜める
  class ResultState;   // 溜めが止まった・電撃を撃った直後の間
  class LeaveState;    // 道筋の残りを這って壁の穴へ潜る
  class DyingState;    // 最後の見せ場で倒された:揺れて電気をまとい、尾から頭へ爆発する
  class FinishedState; // 終わり

  /// <summary>
  /// 状態を next に入れ替え、状態の時間を 0 に戻して、入ったときの準備をさせる
  /// </summary>
  void ChangeState(std::unique_ptr<State> next);

  /// <summary>
  /// 道筋の点の番号 u の位置（Catmull-Rom）
  /// </summary>
  Engine::Vector3 PathPoint(float u) const;

  /// <summary>
  /// 道筋の初めからの長さ（m）の所の、道筋の点の番号
  /// </summary>
  float IndexAtLength(float length) const;

  /// <summary>
  /// 道筋の初めからの秒数の所の、頭の道筋の上の長さ（m）。道筋の終わりを過ぎたら、終わりの速さのまま奥へ進んだとして数える
  /// </summary>
  float HeadLength(float seconds) const;

  /// <summary>
  /// レールが進んだ分だけ道筋を進む。止まる所に着いたら true
  /// </summary>
  bool UpdateApproach();

  /// <summary>
  /// 溜める。溜め終えて電撃を撃ったら true
  /// </summary>
  bool UpdateCharge();

  /// <summary>
  /// 道筋の残りを速く進む。尾まで壁の中に入ったら true
  /// </summary>
  bool UpdateLeave();

  /// <summary>
  /// 倒されたあと、尾から頭へ爆発させる。爆発し終えたら true
  /// </summary>
  bool UpdateDying();

  void UpdateWarn();

  void StartCharge();
  void FireZap();
  void StartDying();

  /// <summary>
  /// 溜めを止められて、体を揺らし始める
  /// </summary>
  void StartFlinch();

  /// <summary>
  /// 去り始める（最後の見せ場の出番なら、終わったと知らせる）
  /// </summary>
  void BeginLeave();

  /// <summary>
  /// 頭の長さから節の位置と前の向きを決める
  /// </summary>
  void PlaceSegments();

  /// <summary>
  /// 節の位置から、各節の向き（行列とオイラー角）を作り、箱を置く
  /// </summary>
  void BuildSegments();

  /// <summary>
  /// 溜める前に、光る節の核をゆっくり脈打たせる
  /// </summary>
  void UpdateIdleGlow();

  /// <summary>
  /// 光る節の色と大きさを、溜まり具合と迎撃の合図の拍に合わせ、迎撃の印に位置を渡す
  /// </summary>
  void UpdateChargeGlow();

  /// <summary>
  /// 部品 index の核のワールドの位置
  /// </summary>
  Engine::Vector3 CorePosition(int index) const;

  /// <summary>
  /// 残っている部品と迎撃の印を静かに消す（撃破に数えない）
  /// </summary>
  void VanishParts();

  static constexpr float kFrameTime_ = Engine::kFixedDeltaTime;       // 1 フレームの秒数
  static constexpr float kPathTPerSecond_ = 0.2f;          // 道筋の秒をレールの t に直す値（RailCamera のふだんの速さ。1 秒に進む区間の数）
  static constexpr int kArcSamplesPerPoint_ = 8;           // 道筋の長さの表を作るときの、点 1 つあたりの区切りの数
  static constexpr float kHeadingStep_ = 0.01f;            // 頭の向きを決める、道筋の上の前後の点の間（点の番号）

  static Config config_; // すべての大蛇で共有する調整値

  std::vector<Engine::Vector3> path_;
  std::vector<float> arcIndex_;  // 長さの表の、道筋の点の番号
  std::vector<float> arcLength_; // 長さの表の、道筋の初めからの長さ（m）
  float pathSeconds_ = 1.0f;
  const RailCamera *railCamera_ = nullptr;
  Player *player_ = nullptr;
  InterceptCue *cue_ = nullptr;
  float headSeconds_ = 0.0f;   // 頭が道筋の初めから進んだ秒数（止まる間は進まない）
  float lastRailT_ = 0.0f;
  std::unique_ptr<State> state_; // 今の状態
  float stateTimer_ = 0.0f;    // 今の状態になってからの秒数
  bool hasAppeared_ = false;
  std::vector<Event> events_;

  SerpentSpec spec_;
  std::vector<PartSpec> partSpecs_;
  std::vector<EnemyPart *> parts_;
  std::vector<int> cueIds_;    // 部品ごとの迎撃の印の番号（0 なら印なし）
  float chargeFlashTimer_ = 0.0f;    // 溜め始めの白い光の残りの秒数
  int aliveCores_ = 0;

  std::array<Engine::Vector3, kSegmentCount> segmentPositions_{};
  std::array<Engine::Vector3, kSegmentCount> segmentForwards_{};
  std::array<Engine::Matrix4x4, kSegmentCount> segmentFrames_{};
  std::array<Engine::Vector3, kSegmentCount> segmentRotations_{};
  int explodedCount_ = 0;      // 倒された後に爆発し終えた節の数（尾から数える）

  float flinchTimer_ = 0.0f;   // 体が揺れる残りの秒数
  float flinchClock_ = 0.0f;   // 揺れの波の時刻（秒）
  float sparkTimer_ = 0.0f;
  float warnShakeTimer_ = 0.0f;
  float warnClock_ = 0.0f;     // 前触れの明滅の時刻（秒）
  float idleClock_ = 0.0f;     // 溜める前の核が脈打つ時刻（秒）

  std::array<std::unique_ptr<Engine::Object3d>, kSegmentCount> segments_;
  std::unique_ptr<Engine::Object3d> warnLamp_;
};
