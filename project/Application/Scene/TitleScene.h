#pragma once
#include "Core/GameTime.h"
#include "Actor/DragonWingAnimator.h"
#include "Audio/SoundManager.h"
#include "Core/EngineBase.h"
#include "Math/MathUtil.h"
#include "Math/Transform.h"
#include "Scene/BaseScene.h"
#include <deque>
#include <vector>

namespace Engine { class Object3d; }
class DragonModel;
namespace Engine {
class DebugCamera;
}
namespace Engine { class GameCamera; }
namespace Engine { class Skybox; }

class TitleScene : public Engine::BaseScene {

private: // メンバ変数(ゲーム用)
  /// <summary>
  /// タイトルの調整値（resources/config/TitleConfig.json）
  /// </summary>
  struct Config {
    float wingStrength = 0.6f; // 通常飛行の羽ばたきの強さ
    float wingFrequency = 1.4f; // 通常飛行の1秒あたりの羽ばたき回数
    float wingClimbGain = 0.25f; // 上向きの速さに掛けて強さに足す量
    float wingTurnGain = 1.5f; // 体の傾き（ラジアン）に掛けて左右差にする量
    float wingHover = 0.15f; // 通常飛行の羽ばたきの姿勢の割合（0: 滑空 〜 1: 体を起こす）
    float wingClimbHover = 0.3f; // 上向きの速さに掛けて羽ばたきの姿勢の割合に足す量
    float launchWingStrength = 1.0f; // 発進中の羽ばたきの強さ
    float launchWingFrequency = 2.4f; // 発進中の1秒あたりの羽ばたき回数
    float launchWingFold = 0.5f; // 発進の加速が最大のときの畳み具合
    float openingDuration = 3.0f; // オープニングのカメラ演出秒数（終了時にカット1へ完全一致）
    float logoLeadTime = 0.7f; // オープニング終了の何秒前からタイトルUIを出し始めるか
    float titleIntroDuration = 0.95f; // タイトルロゴがズドンと決まるまでの時間(秒)
    float startTextFadeDuration = 0.60f; // PRESS ENTER テキストが出現完了するまでの時間(秒)
    float rearWideDriftY = 0.18f; // カット1のカメラYドリフト振幅（オープニング終端の初期値と共通）
    float weaveStartTime = 1.6f; // 蛇行（8の字）が育ち始める時刻(秒)。それまでは真っ直ぐ頭上通過
    float weaveRampTime = 2.4f; // 蛇行が完全に育ち切るまでの時間(秒)
    float tempoPeriod = 17.0f; // 蛇行の速さが緩急する周期(秒)
    float tempoVariation = 0.15f; // 蛇行の速さの変化幅（0.15で±15%）
    float ampPeriod = 14.0f; // 蛇行の振幅が大小する周期(秒)
    float ampVariation = 0.35f; // 蛇行の振幅の変化幅（0.35で±35%）
    float eventFirstTime = 10.0f; // 最初の見せ場の時刻(秒)
    float eventInterval = 22.0f; // 見せ場の間隔(秒)
    float eventDuration = 5.0f; // 見せ場1回の長さ(秒)
    float eventRise = 0.8f; // 見せ場で上がる高さ
    float eventBank = 0.5f; // 見せ場のバンク角(rad)
    float entryStartZ = -9.0f; // 自機の開始Z（後方の画面外）
    float entryDuration = 1.8f; // 開始Zから定位置へ減速しながら入る時間(秒)
    float camTiltStartTime = 0.5f; // カメラが引き（傾き）を始める時刻(秒)。通過の少し前
    float camFollowStartTime = 0.7f; // 自機の頭上通過の時刻。ここからカメラのZ追従を始める
    float camFollowBlendTime = 0.9f; // カメラのZ追従が効き切るまでの時間(秒)
    float lookTrackStartTime = 0.5f; // 注視点が自機へ寄り始める時刻(秒)
    float lookTrackBlendTime = 0.6f; // 注視点の寄せが効き切るまでの時間(秒)
    float lookTrackMax = 0.6f; // 注視点を自機へ寄せる最大割合(0〜1)
    float camPosSmoothOpening = 0.12f; // オープニング中のカメラの位置の遅れ（小さいほど自機に早く追いつく）
    float camLookSmoothOpening = 0.10f; // オープニング中の注視点の遅れ
    float camPosSmoothCruise = 0.30f; // オープニング後のカメラの位置の遅れ
    float camLookSmoothCruise = 0.35f; // オープニング後の注視点の遅れ
    float camSmoothRampTime = 1.5f; // オープニング終了後、遅れが大きくなり切るまでの時間(秒)
    float cutDuration = 7.0f; // 各カットの持続秒数
    float trailWidth = 0.06f; // 翼端の軌跡の太さ
    float trailAlpha = 0.75f; // 翼端の軌跡の不透明度
    float trailWindShift = 0.25f; // 翼端の軌跡が後ろへ流れる量（長さ）
    bool enableTrail = true; // 翼端の軌跡を出すか
    bool enableWind = true; // 風の筋を出すか
    float windSpeedMult = 1.0f; // 風の筋の速さの倍率
    float windAlpha = 0.70f; // 風の筋の不透明度
    float windLengthMult = 1.0f; // 風の筋の長さの倍率
    float startDuration = 1.3f; // 決定してから発進の加速が最大になるまでの秒数
    float fadeDuration = 0.8f; // ループで暗転・明転する秒数
    float titleCenterX = 640.0f; // タイトルロゴの中心の X（px）
    float titleCenterY = 145.0f; // 空の濃い青の帯に収まる位置
    Engine::Vector3 shadowColor = {0.01f, 0.03f, 0.08f}; // タイトルロゴの影の色
    float popDuration = 0.20f; // 決定したときに PRESS ENTER が大きくなって戻る秒数
    float frameShiftRight = 0.15f; // 大きいほどドラゴンが画面左へ寄る（0で中央）
    float frameShiftUp = 0.4f; // 大きいほどドラゴンが画面下へ寄る
    float lightY = -0.45f; // 固定の仰角成分
    float lightHorizontal = 0.85f; // 水平成分の長さ
    float stepDist = 0.25f; // 翼端の軌跡の点を補う間隔（m）
    float skyCycleDuration = 120.0f; // 1周(昼→午後→夕焼け→昼)の秒数

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("wingStrength", wingStrength);
      visit("wingFrequency", wingFrequency);
      visit("wingClimbGain", wingClimbGain);
      visit("wingTurnGain", wingTurnGain);
      visit("wingHover", wingHover);
      visit("wingClimbHover", wingClimbHover);
      visit("launchWingStrength", launchWingStrength);
      visit("launchWingFrequency", launchWingFrequency);
      visit("launchWingFold", launchWingFold);
      visit("openingDuration", openingDuration);
      visit("logoLeadTime", logoLeadTime);
      visit("titleIntroDuration", titleIntroDuration);
      visit("startTextFadeDuration", startTextFadeDuration);
      visit("rearWideDriftY", rearWideDriftY);
      visit("weaveStartTime", weaveStartTime);
      visit("weaveRampTime", weaveRampTime);
      visit("tempoPeriod", tempoPeriod);
      visit("tempoVariation", tempoVariation);
      visit("ampPeriod", ampPeriod);
      visit("ampVariation", ampVariation);
      visit("eventFirstTime", eventFirstTime);
      visit("eventInterval", eventInterval);
      visit("eventDuration", eventDuration);
      visit("eventRise", eventRise);
      visit("eventBank", eventBank);
      visit("entryStartZ", entryStartZ);
      visit("entryDuration", entryDuration);
      visit("camTiltStartTime", camTiltStartTime);
      visit("camFollowStartTime", camFollowStartTime);
      visit("camFollowBlendTime", camFollowBlendTime);
      visit("lookTrackStartTime", lookTrackStartTime);
      visit("lookTrackBlendTime", lookTrackBlendTime);
      visit("lookTrackMax", lookTrackMax);
      visit("camPosSmoothOpening", camPosSmoothOpening);
      visit("camLookSmoothOpening", camLookSmoothOpening);
      visit("camPosSmoothCruise", camPosSmoothCruise);
      visit("camLookSmoothCruise", camLookSmoothCruise);
      visit("camSmoothRampTime", camSmoothRampTime);
      visit("cutDuration", cutDuration);
      visit("trailWidth", trailWidth);
      visit("trailAlpha", trailAlpha);
      visit("trailWindShift", trailWindShift);
      visit("enableTrail", enableTrail);
      visit("enableWind", enableWind);
      visit("windSpeedMult", windSpeedMult);
      visit("windAlpha", windAlpha);
      visit("windLengthMult", windLengthMult);
      visit("startDuration", startDuration);
      visit("fadeDuration", fadeDuration);
      visit("titleCenterX", titleCenterX);
      visit("titleCenterY", titleCenterY);
      visit("shadowColor", shadowColor);
      visit("popDuration", popDuration);
      visit("frameShiftRight", frameShiftRight);
      visit("frameShiftUp", frameShiftUp);
      visit("lightY", lightY);
      visit("lightHorizontal", lightHorizontal);
      visit("stepDist", stepDist);
      visit("skyCycleDuration", skyCycleDuration);
    }
  };

  Config config_; // タイトルの調整値

  // スカイボックス
  std::unique_ptr<Engine::Skybox> skybox_ = nullptr;

  // 3Dオブジェクト
  std::unique_ptr<DragonModel> dragonModel_ = nullptr;
  Engine::Object3d *dragonObject_ = nullptr; // dragonModel_ の Object3d（位置・向き・大きさの設定用）
  std::unique_ptr<Engine::Object3d> cloudsObject_ = nullptr;
  std::unique_ptr<Engine::Object3d> cloudsObjectFar_ = nullptr;

  // ドラゴン配置・モーション用パラメータ
  Engine::Transform dragonTransform_{};
  Engine::Vector3 baseDragonPos_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 baseDragonRot_ = {0.0f, 0.0f, 0.0f};
  float motionTimer_ = 0.0f;

  // 羽ばたき
  DragonWingAnimator::State dragonWingState_; // 毎フレーム決めてドラゴンへ渡す状態
  const float kWingDeltaTime_ = Engine::kFixedDeltaTime; // 羽ばたきを進める1フレームの時間（秒）
  float openingTimer_ = 0.0f; // 起動時オープニング演出用タイマー

  // 連続飛行の調整用パラメータ

  // 自機の動きに変化をつけるパラメータ（単調に見せないため）

  // 自機の登場（後方の画面外 → 頭上通過）とカメラの予備動作
  // カメラの追従の遅れ(秒)。大きいほど慣性が強い。

  // カット1/オープニング共通の慣性カメラ状態
  Engine::Vector3 camSmoothPos_{};
  Engine::Vector3 camSmoothLook_{};
  Engine::Vector3 camSmoothPosVel_{};
  Engine::Vector3 camSmoothLookVel_{};
  bool camSmoothValid_ = false;
  float uiIntroTimer_ = 0.0f;  // タイトルUIの登場演出用タイマー
  bool isBgmStarted_ = false;  // タイトルBGM再生開始フラグ
  float loopFadeAlpha_ = 0.0f; // 放置120秒ループ時の暗転フェード用アルファ
  bool isStartWindPlayed_ = false; // 発進風切りSE再生済みフラグ

  // 雲海スクロール
  float cloudsScrollZ_ = 0.0f;

  // 時間帯（昼→午後→夕焼け を循環）
  float skyTimer_ = 0.0f;
  // ImGuiからの露出・ブルーム強度の微調整（UpdateSkyが毎フレーム値を計算するためオフセットで指定）
  float exposureOffset_ = 0.0f;
  float bloomIntensityOffset_ = 0.0f;

  // シネマティックカメラ管理（カットは TitleScene.cpp で定義する。入れ子のクラスなので、private な関数を呼べる）
  class CameraCut;          // 基底
  class RearWideCut;        // カット1: 後方ワイド追従
  class FrontTrackingCut;   // カット2: 斜め前方並走
  class LowAngleCut;        // カット3: 下からのあおり
  class DistantOverlookCut; // カット4: 遠景の俯瞰（ロングショット）
  class WingtipCloseUpCut;  // カット5: 翼端トレイルクローズアップ

  // ふだんのカメラが使う、ドラゴンの飛び方の値
  struct CruiseContext {
    float time;     // 起動からの連続時計（秒）
    float weaveEnv; // 蛇行の育ち具合（0〜1）
    float flightZ;  // ドラゴンの前後の位置（基準の位置から）
  };

  // 発進の進み具合
  struct LaunchMotion {
    float progress;   // 発進の進み（0〜1）
    float accelCurve; // 加速カーブ（進みの 3 乗）
    float accelDist;  // ドラゴンが前へ進んだ距離
    float extraTime;  // 発進の時間を過ぎてからの秒数
    float smoothPose; // 前傾姿勢への補間（0〜1）
  };

  std::unique_ptr<CameraCut> cut_; // 今のカット
  float cutTimer_ = 0.0f;
  bool isManualCut_ = false;        // デバッグ手動固定フラグ
  Engine::Vector3 currentLightDir_{0.55f, -0.45f, 0.65f}; // カット別ライト向きの現在値

  // 翼端トレイル履歴
  std::deque<Engine::Vector3> rightTrailHistory_;
  std::deque<Engine::Vector3> leftTrailHistory_;
  const size_t kMaxTrailHistory_ = 60;

  // 気流・風ストリークパーティクル
  struct WindStreak {
    Engine::Vector3 pos;
    float baseLength;
    float speed;
    float alpha;
    float width;
  };
  std::vector<WindStreak> windStreaks_;
  const size_t kMaxWindStreaks_ = 36;

  // ゲームスタート発進演出
  bool isStarting_ = false;
  float startTimer_ = 0.0f;
  Engine::Vector3 startCamPos_{};
  Engine::Vector3 startCamRot_{};
  float startCamFov_ = 0.70f;
  Engine::Vector3 startDragonPos_{};
  Engine::Vector3 startDragonRot_{};
  bool hasTransitioned_ = false;

public:  // メンバ関数
  TitleScene();
  ~TitleScene() override;

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(Engine::EngineBase *engine) override;

  /// <summary>
  /// 終了
  /// </summary>
  void Finalize() override;

  /// <summary>
  /// 更新
  /// </summary>
  void Update() override;

  /// <summary>
  /// 描画
  /// </summary>
  void Draw() override;

  /// <summary>
  /// 2Dオブジェクト描画
  /// </summary>
  void Draw2D() override;

  /// <summary>
  /// 3Dオブジェクト描画
  /// </summary>
  void Draw3D() override;

  /// <summary>
  /// エディタUI描画
  /// </summary>
  void DrawEditorUI() override;

private: // メンバ変数(システム用)
         // カメラ
  std::unique_ptr<Engine::GameCamera> camera_ = nullptr;

  // デバッグカメラ
  std::unique_ptr<Engine::DebugCamera> debugCamera_ = nullptr;

  // デバッグカメラ使用
  bool useDebugCamera_ = false;

private:
  /*ポインタ参照
  ------------------*/
  // エンジン
  Engine::EngineBase *engine_ = nullptr;

private: // 更新サブ処理（パイプライン用プライベート関数）
  /// <summary>
  /// 注視回転角（ピッチ・ヨー）の計算ヘルパー
  /// </summary>
  static Engine::Vector3 CalcLookAtRot(const Engine::Vector3 &eye, const Engine::Vector3 &target);

  /// <summary>
  /// 雲海を手前へ speed だけ流し、端まで来たら奥へ戻して、近い雲と遠い雲を置き直す
  /// </summary>
  void ScrollClouds(float speed);

  /// <summary>
  /// 入力・UIの更新（呼吸アニメーション・フェード）
  /// </summary>
  void UpdateUI();

  /// <summary>
  /// 発進演出の更新（カメラ・ドラゴンの加速、ポストプロセス連動）
  /// </summary>
  void UpdateLaunchSequence(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot, float &outLaunchAccelCurve);

  /// <summary>
  /// 通常鑑賞モードの更新（待機飛行モーション、雲海スクロール、カット巡回）
  /// </summary>
  void UpdateIdleMotion(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);

  /// <summary>
  /// カメラカット連動ライティングの更新
  /// </summary>
  void UpdateLighting();

  /// <summary>
  /// カットを next に入れ替え、カットの時間・翼端トレイル・追従カメラを始め直す
  /// </summary>
  void ChangeCut(std::unique_ptr<CameraCut> next);

  /// <summary>
  /// 並び順の番号のカットを作る（ImGui のカットの選択に使う）
  /// </summary>
  std::unique_ptr<CameraCut> CreateCut(int index);

  // カット1（とオープニング）の追従カメラ。ばね・ダンパーで慣性をつけて追う
  void UpdateFollowCamera(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  // カット2〜5 のふだんのカメラ
  void UpdateFrontTrackingCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void UpdateLowAngleCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void UpdateDistantOverlookCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void UpdateWingtipCloseUpCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  // カットごとの発進（カメラとドラゴンの動き）
  void LaunchFromRearWide(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void LaunchFromFrontTracking(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void LaunchFromLowAngle(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void LaunchFromDistantOverlook(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);
  void LaunchFromWingtipCloseUp(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot);

  /// <summary>
  /// カメラの更新とアクティブカメラの確定
  /// </summary>
  const Engine::ICamera *UpdateActiveCamera(const Engine::Vector3 &targetCamPos, const Engine::Vector3 &targetCamRot);

  /// <summary>
  /// 3Dオブジェクト（ドラゴン・雲海）の更新とDoF調整
  /// </summary>
  void Update3DObjects(const Engine::ICamera *activeCamera);

  /// <summary>
  /// 翼端トレイルの更新と描画登録
  /// </summary>
  void UpdateWingTrails(const Engine::ICamera *activeCamera, float launchAccelCurve);

  /// <summary>
  /// 気流・風ストリークの更新と描画登録
  /// </summary>
  void UpdateWindStreaks(const Engine::ICamera *activeCamera);

  /// <summary>
  /// 時間帯（空・太陽・フォグ・ライト色・雲海色）の更新
  /// </summary>
  void UpdateSky(const Engine::ICamera *activeCamera);
};
