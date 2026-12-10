#include "TitleScene.h"
#include "Core/GameTime.h"
#include "Actor/DragonModel.h"
#include "Camera/GameCamera.h"
#include "Debug/DebugCamera.h"
#include "Effect/EffectManager.h"
#include "Framework/ConfigValue.h"
#include "Framework/GameManager.h"
#include "Framework/MenuInput.h"
#include "Framework/UIManager.h"
#include "Math/MathUtil.h"
#include "Model/ModelManager.h"
#include "Object3d/Object3d.h"
#include "Render/SkyBox/SkyBox.h"
#include "Renderer/Object3dRenderer.h"
#include "Renderer/PostProcess.h"
#include "Renderer/TrailRenderer.h"
#include "Scene/SceneManager.h"
#include "Texture/TextureManager.h"
#include <array>
#include <cmath>

// ImGuiを使用するためのインクルード
#ifdef USE_IMGUI
#include "Debug/ImGuiManager.h"
#endif

namespace {
// タイトルの調整値のファイル
const char *const kTitleConfigPath = "resources/config/TitleConfig.json";

// ライト・ポストプロセス・基本カメラ定数
const Engine::Vector3 kDefaultLightHorizontal = {0.55f, 0.0f, 0.65f};         // デフォルトのライト水平方向
const Engine::Vector3 kDefaultLightDirection = {0.55f, -0.45f, 0.65f};        // 初期ディレクショナルライト方向
const Engine::Vector3 kFrontTrackingLightHorizontal = {-0.45f, 0.0f, -0.72f}; // カット2(前方並走)のライト水平方向
constexpr float kLightAzimuthLerpFactor = 0.10f;                      // ライト方位角の補間係数

constexpr float kInitialDofFocusDistance = 5.5f;  // 初期DoFフォーカス距離
constexpr float kNormalDofFocusRange = 8.0f;      // 通常時DoFフォーカス範囲
constexpr float kBloomThreshold = 0.92f;          // ブルームしきい値
constexpr float kBloomSigma = 3.0f;               // ブルームぼかし標準偏差

const Engine::Vector3 kDragonScale = {1.7f, 1.7f, 1.7f};      // ドラゴンの表示スケール
const Engine::Vector3 kInitialCamPos = {0.0f, 0.9f, -5.5f};   // 初期カメラ位置
const Engine::Vector3 kInitialCamRot = {0.08f, 0.0f, 0.0f};   // 初期カメラ回転
constexpr float kDefaultCamFovY = 0.70f;              // 基本カメラFOV(rad)

// 雲海定数
const Engine::Vector3 kCloudPlaneScale = {6000.0f, 3000.0f, 1.0f};      // 雲海プレーンのスケール
const Engine::Vector3 kCloudPlaneRotation = {-Engine::kHalfPi, 0.0f, 0.0f};     // 雲海プレーンの回転
const Engine::Vector4 kCloudPlaneColor = {0.88f, 0.93f, 0.98f, 1.0f};   // 雲海の基本色
constexpr float kCloudPlaneShininess = 4000.0f;                 // 雲海の鏡面反射指数
constexpr float kCloudScrollLoopLength = 3000.0f;               // 雲海スクロールのループ長
constexpr float kNearCloudPosY = -15.0f;                        // 手前の雲海Y座標
constexpr float kNearCloudBasePosZ = 1500.0f;                   // 手前の雲海基準Z座標
constexpr float kFarCloudPosY = -17.0f;                         // 奥の雲海Y座標
constexpr float kFarCloudBasePosZ = 4500.0f;                    // 奥の雲海基準Z座標
constexpr float kBaseCloudScrollSpeed = 3.0f;                   // 通常時の雲海スクロール速度

// 風ストリーク定数
constexpr float kWindStreakSpawnHalfWidth = 4.5f;   // 風ストリーク生成X範囲（±）
constexpr float kWindStreakSpawnMinY = -1.2f;       // 風ストリーク生成Y下限
constexpr float kWindStreakInitMinZ = -4.0f;        // 風ストリーク初期Z下限
constexpr float kWindStreakInitMaxZ = 22.0f;        // 風ストリーク初期Z上限
constexpr float kWindStreakMinLength = 7.0f;        // 風ストリーク最小長さ
constexpr float kWindStreakMaxLength = 13.0f;       // 風ストリーク最大長さ
constexpr float kWindStreakMinSpeed = 26.0f;        // 風ストリーク最小速度
constexpr float kWindStreakMaxSpeed = 40.0f;        // 風ストリーク最大速度
constexpr float kWindStreakMinAlpha = 0.60f;        // 風ストリーク最小不透明度
constexpr float kWindStreakMaxAlpha = 0.95f;        // 風ストリーク最大不透明度
constexpr float kWindStreakMinWidth = 0.025f;       // 風ストリーク最小太さ
constexpr float kWindStreakMaxWidth = 0.040f;       // 風ストリーク最大太さ
constexpr float kWindLaunchBoostAccel = 140.0f;     // 発進加速中の風速加算
constexpr float kWindLaunchBoostExtra = 180.0f;     // 発進最大後の風速加算
constexpr float kWindLaunchLenAccel = 4.5f;         // 発進加速中の風長さ倍率加算
constexpr float kWindLaunchLenExtra = 6.0f;         // 発進最大後の風長さ倍率加算
constexpr float kWindRespawnBackMargin = 6.0f;      // 後方消滅判定マージン
constexpr float kWindRespawnFrontBaseZ = 16.0f;     // 再配置前方基準Z
constexpr float kWindRespawnFrontJitterZ = 12.0f;   // 再配置前方ランダム幅Z
const Engine::Vector3 kWindColorRgb = {0.85f, 0.95f, 1.20f}; // 風ストリーク色
constexpr float kWindTailColorScale = 0.1f;         // 風ストリーク末尾の輝度減衰率
constexpr float kWindHeadWidthScale = 0.40f;        // 風ストリーク先端の太さ倍率

// UI・演出定数
constexpr float kMinLookAtDistXZ = 0.001f;          // 注視角計算時の最小水平距離
constexpr float kTitleStartSeVolume = 8.0f;         // 決定SEの再生音量倍率
constexpr float kTitleFadeOutDuration = 0.30f;      // 発進時のタイトルフェードアウト秒数
constexpr float kEaseOutExpoExponent = -10.0f;      // EaseOutExpoの指数係数
constexpr float kTitleBaseScale = 1.8f;             // タイトルロゴの基本スケール
constexpr float kTitleIntroScaleStart = 1.12f;      // タイトルロゴ出現開始時の倍率
constexpr float kTitleIntroScaleDelta = 0.12f;      // タイトルロゴ出現時の縮小幅
constexpr float kTitleIntroSlideOffsetY = -18.0f;   // タイトルロゴ出現時のYスライド量
constexpr float kTitleAlphaSpeedMult = 2.2f;        // タイトルロゴ不透明度の立ち上がり倍率
constexpr float kStartPopScaleAmp = 0.18f;          // スタートテキスト決定時ポップ振幅
constexpr float kStartFlashDuration = 0.04f;        // スタートテキスト決定直後のフラッシュ秒数
const Engine::Vector3 kStartFlashColor = {1.25f, 1.25f, 1.25f}; // 決定直後の高輝度フラッシュ色
constexpr float kStartBreathMinAlpha = 0.55f;       // 呼吸アニメーション最小不透明度
constexpr float kStartBreathAlphaRange = 0.45f;     // 呼吸アニメーション不透明度振幅
constexpr float kStartBreathSpeed = 3.0f;           // 呼吸アニメーション角速度
constexpr float kStartShadowMaxAlpha = 0.92f;       // スタートテキスト影の最大不透明度

// 発進シーケンス定数
constexpr float kLaunchAccelDist = 260.0f;          // 発進加速中の前進距離係数
constexpr float kLaunchExtraSpeed = 300.0f;         // 発進最大後の前進速度
constexpr float kStartWindSeDelay = 0.35f;          // 発進風切りSE再生遅延秒数
constexpr float kStartWindSeVolume = 2.5f;          // 発進風切りSE再生音量倍率
constexpr float kLaunchPoseBlendRatio = 0.40f;      // 前傾姿勢補間が完了する進行度
constexpr float kLaunchCloudScrollAccel = 120.0f;   // 発進加速中の雲海スクロール加算
constexpr float kLaunchCloudScrollExtra = 150.0f;   // 発進最大後の雲海スクロール加算
constexpr float kLaunchDofFocusDistance = 5.0f;     // 発進時のDoFフォーカス距離
constexpr float kLaunchDofFocusRange = 15.0f;       // 発進時のDoFフォーカス範囲
constexpr float kRadialBlurStartProgress = 0.20f;   // ラジアルブラー開始進行度
constexpr float kRadialBlurProgressSpan = 0.80f;    // ラジアルブラー進行幅
constexpr float kRadialBlurMaxWidth = 0.060f;       // ラジアルブラー最大幅
constexpr float kRadialBlurInnerRadius = 0.06f;     // ラジアルブラー内半径
constexpr int kRadialBlurSamples = 8;               // ラジアルブラーサンプル数
constexpr float kLaunchTransitionStartTime = 0.85f; // シーン遷移フェード開始時刻(秒)
constexpr float kLaunchFadeDuration = 0.45f;        // シーン遷移白フェード秒数

// 待機飛行・軌道定数
constexpr float kMinSmoothTime = 0.0001f;           // SmoothDamp最小平滑時間
constexpr float kExpApproxQuad = 0.48f;             // SmoothDamp指数近似2次係数
constexpr float kExpApproxCubic = 0.235f;           // SmoothDamp指数近似3次係数
constexpr float kNoiseRampTime = 1.5f;              // 揺らぎの立ち上がり時間(秒)
constexpr float kWeaveBaseFreq = 0.7f;              // 蛇行の基本角周波数
constexpr float kAmpModPhaseOffset = 0.8f;          // 振幅変調の初期位相オフセット
constexpr float kWeaveAmplitudeX = 2.2f;            // 蛇行X方向基本振幅
constexpr float kWeaveAmplitudeY = 0.65f;           // 蛇行Y方向基本振幅
constexpr float kDragonCruiseBaseZ = 3.0f;          // 登場完了後のドラゴン基準Z位置
constexpr float kWeaveAmplitudeZ = 0.8f;            // 蛇行Z方向揺れ幅
constexpr float kNoiseAmpX1 = 0.10f;                // X揺らぎ1の振幅
constexpr float kNoiseFreqX1 = 1.7f;                // X揺らぎ1の角周波数
constexpr float kNoisePhaseX1 = 0.3f;               // X揺らぎ1の位相
constexpr float kNoiseAmpX2 = 0.06f;                // X揺らぎ2の振幅
constexpr float kNoiseFreqX2 = 2.9f;                // X揺らぎ2の角周波数
constexpr float kNoisePhaseX2 = 1.1f;               // X揺らぎ2の位相
constexpr float kNoiseAmpY1 = 0.06f;                // Y揺らぎ1の振幅
constexpr float kNoiseFreqY1 = 2.3f;                // Y揺らぎ1の角周波数
constexpr float kNoisePhaseY1 = 0.7f;               // Y揺らぎ1の位相
constexpr float kNoiseAmpY2 = 0.04f;                // Y揺らぎ2の振幅
constexpr float kNoiseFreqY2 = 3.7f;                // Y揺らぎ2の角周波数
constexpr float kWeaveRollMax = 0.35f;              // 蛇行バンク角の最大係数
constexpr float kNoiseRollAmp = 0.03f;              // ロール揺らぎの振幅
constexpr float kNoiseRollFreq = 1.3f;              // ロール揺らぎの角周波数
constexpr float kClimbPitchGain = 0.18f;            // 上昇速度に対するピッチ係数
constexpr float kBaseCruisePitch = 0.03f;           // 巡航時の基準ピッチ角
constexpr float kNoisePitchAmp = 0.015f;            // ピッチ揺らぎの振幅
constexpr float kNoisePitchFreq = 1.9f;             // ピッチ揺らぎの角周波数
constexpr float kTurnYawGain = 0.40f;               // 旋回ヨー角係数

// 追従・カットカメラ定数
constexpr float kSmootherStepCoeff5 = 6.0f;         // SmootherStep 5次項係数
constexpr float kSmootherStepCoeff4 = 15.0f;        // SmootherStep 4次項係数
constexpr float kSmootherStepCoeff3 = 10.0f;        // SmootherStep 3次項係数
constexpr float kOpeningEaseOutPower = 1.6f;        // オープニング終盤イーズアウトべき乗
constexpr float kRearWideDriftAmpX = 0.40f;         // カット1のXドリフト振幅
constexpr float kRearWideDriftFreqY = 0.35f;        // カット1のYドリフト角周波数
constexpr float kOpeningUnderCamY = -2.8f;          // オープニング見上げ時のカメラY
constexpr float kRearWideCamY = 0.9f;               // カット1のカメラ基準Y
constexpr float kRearWideCamZ = -5.5f;              // カット1のカメラ基準Z
constexpr float kRearWideLookFollowX = 0.25f;       // カット1の注視点X追従割合
constexpr float kRearWideLookOffsetY = 0.25f;       // カット1の注視点Yオフセット
constexpr float kRearWideLookOffsetZ = 1.2f;        // カット1の注視点Zオフセット
const Engine::Vector3 kOpeningUpLookOffset = {0.0f, 5.0f, 0.5f};    // オープニング見上げ注視点オフセット
const Engine::Vector3 kOpeningTrackLookOffset = {0.0f, 0.2f, 0.0f}; // 見上げ追従時の注視点オフセット
constexpr float kOpeningFovBoost = 0.35f;           // オープニング見上げ時のFOV増加量

const Engine::Vector3 kFrontTrackingCamOffset = {1.9f, 0.25f, 3.8f}; // カット2カメラ基準オフセット
constexpr float kFrontTrackingDriftFreqX = 0.45f;   // カット2のXドリフト角周波数
constexpr float kFrontTrackingDriftAmpX = 0.2f;     // カット2のXドリフト振幅
constexpr float kFrontTrackingDriftFreqY = 0.35f;   // カット2のYドリフト角周波数
constexpr float kFrontTrackingDriftAmpY = 0.15f;    // カット2のYドリフト振幅
constexpr float kFrontTrackingDriftSpeedZ = 0.05f;  // カット2のZドリフト速度
constexpr float kFrontTrackingCamFovY = 0.65f;      // カット2カメラFOV(rad)

const Engine::Vector3 kLowAngleCamOffset = {0.9f, -1.9f, -3.6f};   // カット3カメラ基準オフセット
constexpr float kLowAngleDriftFreqX = 0.30f;        // カット3のXドリフト角周波数
constexpr float kLowAngleDriftAmpX = 0.20f;         // カット3のXドリフト振幅
constexpr float kLowAngleDriftSpeedY = 0.05f;       // カット3のYドリフト速度
constexpr float kLowAngleDriftSpeedZ = 0.06f;       // カット3のZドリフト速度
const Engine::Vector3 kLowAngleLookOffset = {0.0f, 0.3f, 0.0f};    // カット3注視点オフセット
constexpr float kLowAngleCamFovY = 0.75f;           // カット3カメラFOV(rad)

const Engine::Vector3 kDistantOverlookCamOffset = {-4.5f, 4.0f, -11.0f}; // カット4カメラ基準オフセット
constexpr float kDistantDriftFreqX = 0.22f;         // カット4のXドリフト角周波数
constexpr float kDistantDriftAmpX = 0.6f;           // カット4のXドリフト振幅
constexpr float kDistantDriftFreqY = 0.18f;         // カット4のYドリフト角周波数
constexpr float kDistantDriftAmpY = 0.3f;           // カット4のYドリフト振幅
constexpr float kDistantDriftSpeedZ = 0.08f;        // カット4のZドリフト速度
const Engine::Vector3 kDistantLookOffset = {0.2f, -0.3f, 1.5f};    // カット4注視点オフセット

const Engine::Vector3 kWingtipCamOffset = {2.2f, 0.65f, -2.0f};    // カット5カメラ基準オフセット
constexpr float kWingtipDriftFreqX = 0.35f;         // カット5のXドリフト角周波数
constexpr float kWingtipDriftAmpX = 0.10f;          // カット5のXドリフト振幅
constexpr float kWingtipDriftFreqY = 0.28f;         // カット5のYドリフト角周波数
constexpr float kWingtipDriftAmpY = 0.08f;          // カット5のYドリフト振幅
constexpr float kWingtipDriftSpeedZ = 0.05f;        // カット5のZドリフト速度
const Engine::Vector3 kWingtipLookOffset = {0.0f, 0.60f, 0.8f};    // カット5注視点オフセット
constexpr float kWingtipBankSync = 0.35f;           // カット5のバンク同調割合
constexpr float kWingtipCamFovY = 0.75f;            // カット5カメラFOV(rad)

// カット別発進カメラ定数
constexpr float kLaunchPitchAngle = 0.14f;          // 発進時の標準前傾ピッチ角(rad)
constexpr float kLaunchRearRiseY = 0.15f;           // カット1発進の上昇量
const Engine::Vector3 kLaunchRearReadyOffset = {0.0f, 0.85f, -5.5f}; // カット1発進の基準オフセット
constexpr float kLaunchRearLagZ = 3.5f;             // カット1発進のカメラ遅れ距離
const Engine::Vector3 kLaunchRearCamRot = {0.06f, 0.0f, 0.0f}; // カット1発進の目標カメラ回転
constexpr float kLaunchRearFovY = 0.88f;            // カット1発進の目標FOV(rad)

constexpr float kLaunchFrontFlybyAccel = 110.0f;    // カット2発進の加速距離係数
constexpr float kLaunchFrontFlybyExtra = 150.0f;    // カット2発進の延長速度
constexpr float kLaunchFrontRiseY = 0.20f;          // カット2発進のドラゴン上昇量
constexpr float kLaunchFrontCamRiseY = 0.10f;       // カット2発進のカメラ上昇量
const Engine::Vector3 kLaunchFrontLookOffset = {0.0f, 0.2f, 0.0f}; // カット2発進の注視点オフセット
constexpr float kLaunchFrontFovY = 0.80f;           // カット2発進の目標FOV(rad)

constexpr float kLaunchLowFlyupAccel = 240.0f;      // カット3発進の加速距離係数
constexpr float kLaunchLowFlyupExtra = 280.0f;      // カット3発進の延長速度
constexpr float kLaunchLowRiseY = 0.40f;            // カット3発進の上昇量
constexpr float kLaunchLowClimbAccelY = 12.0f;      // カット3発進の急上昇量
constexpr float kLaunchLowPitchAngle = 0.25f;       // カット3発進の前傾ピッチ角(rad)
constexpr float kLaunchLowCamSinkY = 0.8f;          // カット3発進のカメラ沈み込み量
constexpr float kLaunchLowCamFollowZRatio = 0.25f;  // カット3発進のカメラZ追従割合
constexpr float kLaunchLowFovY = 0.95f;             // カット3発進の目標FOV(rad)

constexpr float kLaunchDistantFlyawayAccel = 280.0f; // カット4発進の加速距離係数
constexpr float kLaunchDistantFlyawayExtra = 320.0f; // カット4発進の延長速度
constexpr float kLaunchDistantRiseY = 0.10f;        // カット4発進のドラゴン上昇量
constexpr float kLaunchDistantCamRiseY = 0.20f;     // カット4発進のカメラ上昇量
constexpr float kLaunchDistantCamExtraZ = 10.0f;    // カット4発進の延長カメラZ速度
constexpr float kLaunchDistantFovY = 0.75f;         // カット4発進の目標FOV(rad)

constexpr float kLaunchWingtipRiseY = 0.15f;        // カット5発進のドラゴン上昇量
constexpr float kLaunchWingtipRollRetention = 0.4f; // カット5発進のバンク残存率
constexpr float kLaunchWingtipLagX = 0.85f;         // カット5発進のカメラ横方向遅れ
constexpr float kLaunchWingtipLagY = -0.3f;         // カット5発進のカメラ縦方向遅れ
constexpr float kLaunchWingtipLagZ = -7.5f;         // カット5発進のカメラ前後遅れ
const Engine::Vector3 kLaunchWingtipLookOffset = {0.0f, 0.15f, 4.0f}; // カット5発進の注視点オフセット
constexpr float kLaunchWingtipCamRollSync = 0.75f;  // カット5発進のカメラロール同調率
constexpr float kLaunchWingtipFovY = 0.98f;         // カット5発進の目標FOV(rad)

// 翼端トレイル定数
constexpr int kMaxTrailSubSteps = 24;               // 発進時トレイル補間の最大分割数
constexpr size_t kMaxLaunchTrailHistory = 256;      // 発進時トレイル履歴の上限数
constexpr float kLaunchTrailMaxBackDist = 28.0f;    // 発進時トレイルの後方保持距離
constexpr float kLaunchTrailWidthBoost = 0.25f;     // 発進時のトレイル太さ増加率
constexpr float kLaunchTrailAlphaBoost = 0.20f;     // 発進時のトレイル不透明度増加率
constexpr float kTrailTaperRatio = 0.85f;           // トレイル末尾への先細り率
constexpr float kTrailRootWidthScale = 0.35f;       // トレイル付け根の太さ倍率
const Engine::Vector3 kTrailColorRgb = {0.85f, 0.95f, 1.15f}; // 翼端トレイルの基本色

// 空・フォグ定数
constexpr float kSkyFogNearDist = 700.0f;           // 雲海フォグ開始距離
constexpr float kSkyFogFarDist = 8000.0f;           // 雲海フォグ終了距離
} // namespace

//===========================
// カメラカット
//===========================

/// <summary>
/// カメラカットの基底クラス。ふだんと発進のカメラ、ライトの向き、次のカットを決める
/// </summary>
class TitleScene::CameraCut {
public:
  explicit CameraCut(TitleScene &scene) : scene_(scene) {}
  virtual ~CameraCut() = default;

  /// <summary>
  /// 持続時間が過ぎたときに切り替える、次のカット
  /// </summary>
  virtual std::unique_ptr<CameraCut> CreateNext() const = 0;

  /// <summary>
  /// ふだん（オープニングの後）のカメラの目標の位置・回転を決める
  /// </summary>
  virtual void UpdateCruise(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) = 0;

  /// <summary>
  /// 発進のカメラの目標の位置・回転と、ドラゴンの動きを決める
  /// </summary>
  virtual void UpdateLaunch(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) = 0;

  /// <summary>
  /// ライトの水平方向の向き
  /// </summary>
  virtual Engine::Vector3 GetLightHorizontal() const { return kDefaultLightHorizontal; }

  /// <summary>
  /// 並び順の番号（ImGui のカットの選択に使う）
  /// </summary>
  virtual int GetIndex() const = 0;

protected:
  TitleScene &GetScene() const { return scene_; }

private:
  TitleScene &scene_;
};

/// <summary>
/// カット1: 後方ワイド追従。オープニングと同じ追従カメラで、ばねで慣性をつけて追う
/// </summary>
class TitleScene::RearWideCut : public TitleScene::CameraCut {
public:
  using CameraCut::CameraCut;
  std::unique_ptr<CameraCut> CreateNext() const override;
  void UpdateCruise(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().UpdateFollowCamera(context, outTargetCamPos, outTargetCamRot);
  }
  void UpdateLaunch(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().LaunchFromRearWide(motion, outTargetCamPos, outTargetCamRot);
  }
  int GetIndex() const override { return 0; }
};

/// <summary>
/// カット2: 斜め前方並走。ライトを前から当てて顔・胸元の逆光を防ぐ
/// </summary>
class TitleScene::FrontTrackingCut : public TitleScene::CameraCut {
public:
  using CameraCut::CameraCut;
  std::unique_ptr<CameraCut> CreateNext() const override;
  void UpdateCruise(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().UpdateFrontTrackingCamera(outTargetCamPos, outTargetCamRot);
  }
  void UpdateLaunch(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().LaunchFromFrontTracking(motion, outTargetCamPos, outTargetCamRot);
  }
  Engine::Vector3 GetLightHorizontal() const override { return kFrontTrackingLightHorizontal; }
  int GetIndex() const override { return 1; }
};

/// <summary>
/// カット3: 下からのあおり
/// </summary>
class TitleScene::LowAngleCut : public TitleScene::CameraCut {
public:
  using CameraCut::CameraCut;
  std::unique_ptr<CameraCut> CreateNext() const override;
  void UpdateCruise(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().UpdateLowAngleCamera(outTargetCamPos, outTargetCamRot);
  }
  void UpdateLaunch(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().LaunchFromLowAngle(motion, outTargetCamPos, outTargetCamRot);
  }
  int GetIndex() const override { return 2; }
};

/// <summary>
/// カット4: 遠景の俯瞰（ロングショット）
/// </summary>
class TitleScene::DistantOverlookCut : public TitleScene::CameraCut {
public:
  using CameraCut::CameraCut;
  std::unique_ptr<CameraCut> CreateNext() const override;
  void UpdateCruise(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().UpdateDistantOverlookCamera(outTargetCamPos, outTargetCamRot);
  }
  void UpdateLaunch(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().LaunchFromDistantOverlook(motion, outTargetCamPos, outTargetCamRot);
  }
  int GetIndex() const override { return 3; }
};

/// <summary>
/// カット5: 翼端トレイルクローズアップ
/// </summary>
class TitleScene::WingtipCloseUpCut : public TitleScene::CameraCut {
public:
  using CameraCut::CameraCut;
  std::unique_ptr<CameraCut> CreateNext() const override;
  void UpdateCruise(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().UpdateWingtipCloseUpCamera(outTargetCamPos, outTargetCamRot);
  }
  void UpdateLaunch(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) override {
    GetScene().LaunchFromWingtipCloseUp(motion, outTargetCamPos, outTargetCamRot);
  }
  int GetIndex() const override { return 4; }
};

// 後方ワイド → 前方並走 → あおり → 俯瞰 → 翼端 → 後方ワイド の順に巡る
std::unique_ptr<TitleScene::CameraCut> TitleScene::RearWideCut::CreateNext() const {
  return std::make_unique<FrontTrackingCut>(GetScene());
}
std::unique_ptr<TitleScene::CameraCut> TitleScene::FrontTrackingCut::CreateNext() const {
  return std::make_unique<LowAngleCut>(GetScene());
}
std::unique_ptr<TitleScene::CameraCut> TitleScene::LowAngleCut::CreateNext() const {
  return std::make_unique<DistantOverlookCut>(GetScene());
}
std::unique_ptr<TitleScene::CameraCut> TitleScene::DistantOverlookCut::CreateNext() const {
  return std::make_unique<WingtipCloseUpCut>(GetScene());
}
std::unique_ptr<TitleScene::CameraCut> TitleScene::WingtipCloseUpCut::CreateNext() const {
  return std::make_unique<RearWideCut>(GetScene());
}

std::unique_ptr<TitleScene::CameraCut> TitleScene::CreateCut(int index) {
  switch (index) {
  case 1:
    return std::make_unique<FrontTrackingCut>(*this);
  case 2:
    return std::make_unique<LowAngleCut>(*this);
  case 3:
    return std::make_unique<DistantOverlookCut>(*this);
  case 4:
    return std::make_unique<WingtipCloseUpCut>(*this);
  default:
    return std::make_unique<RearWideCut>(*this);
  }
}

void TitleScene::ChangeCut(std::unique_ptr<CameraCut> next) {
  cut_ = std::move(next);
  cutTimer_ = 0.0f;
  rightTrailHistory_.clear();
  leftTrailHistory_.clear();
  camSmoothValid_ = false; // 追従カメラは、次に使うときに今の目標へ瞬時に合わせる
}

TitleScene::TitleScene() : cut_(std::make_unique<RearWideCut>(*this)) {}
TitleScene::~TitleScene() = default;

void TitleScene::Initialize(Engine::EngineBase *engine) {

  // 基底クラスの初期化（PostProcessの生成など）
  Engine::BaseScene::Initialize(engine);

  // 参照をコピー
  engine_ = engine;

  // 調整値の読み込み
  LoadConfigFile(kTitleConfigPath, config_);

  //===========================
  // テクスチャファイルの読み込み
  //===========================
  Engine::TextureManager::GetInstance()->LoadTexture("resources/gradationLine.png");

  //===========================
  // オーディオファイルの読み込み
  //===========================
  static constexpr std::array<Engine::SoundManager::SoundAsset, 3> kSounds = {{
      {"title_start", "resources/Sounds/start.mp3"},
      {"start_wind", "resources/Sounds/start_wind.mp3"},
      {"title_bgm", "resources/Sounds/title_bgm.mp3"},
  }};
  Engine::SoundManager::GetInstance()->Load(kSounds);

  //===========================
  // スプライト関係の初期化
  //===========================

  // ディレクショナルライト設定
  if (auto *dl = engine_->GetObject3dRenderer()->GetDirectionalLightData()) {
    dl->direction = Engine::Normalize(kDefaultLightDirection); // 斜光で雲海の凹凸を強調（色・強度は UpdateSky が毎フレーム設定）
  }

  // ポストプロセス設定
  if (postProcess_) {
    // 被写界深度 (DoF): ドラゴンにフォーカス
    postProcess_->SetPostEffectType(Engine::PostEffectType::DepthOfField);
    postProcess_->SetDofFocusDistance(kInitialDofFocusDistance);
    postProcess_->SetDofFocusRange(kNormalDofFocusRange);

    // ブルーム設定
    postProcess_->SetUseBloom(true);
    postProcess_->SetBloomThreshold(kBloomThreshold);
    postProcess_->SetBloomSigma(kBloomSigma);

    // ビネット無効化
    postProcess_->SetUseVignette(false);

    // トーンマッピング設定（露出・ブルーム強度は UpdateSky が毎フレーム設定）
    postProcess_->SetToneMappingType(0);
  }

  // フォグは UpdateSky が毎フレーム設定する

  //===========================
  // SkyBoxの初期化
  //===========================
  // 地面が写り込む既存テクスチャの代わりに、全面青空の手続き空を使用
  skybox_ = Engine::Skybox::CreateProceduralSky(engine_->GetSkyboxRenderer());

  //===========================
  // 3Dオブジェクト関係の初期化
  //===========================
  Engine::ModelManager::GetInstance()->LoadModel("sea_of_clouds.obj");

  // 自機ドラゴン（羽ばたくボーン付きモデル。見た目は DragonModel で設定）
  dragonModel_ = std::make_unique<DragonModel>();
  dragonModel_->Initialize(engine_->GetObject3dRenderer(),
                           engine_->GetSrvManager());
  dragonObject_ = dragonModel_->GetObject3d();
  dragonWingState_ = {config_.wingStrength, config_.wingFrequency, 0.0f, 0.0f, 1.0f,
                      config_.wingHover};
  dragonModel_->SetWingStateImmediate(dragonWingState_);
  baseDragonPos_ = {0.0f, 0.0f, 0.0f};
  baseDragonRot_ = {0.0f, 0.0f, 0.0f};
  dragonTransform_.scale = kDragonScale;
  dragonTransform_.rotate = baseDragonRot_;
  dragonTransform_.translate = baseDragonPos_;
  dragonObject_->SetScale(dragonTransform_.scale);
  dragonObject_->SetRotation(dragonTransform_.rotate);
  dragonObject_->SetTranslation(dragonTransform_.translate);

  const Engine::Vector3 kNearCloudPos = {0.0f, kNearCloudPosY, kNearCloudBasePosZ};
  const Engine::Vector3 kFarCloudPos = {0.0f, kFarCloudPosY, kFarCloudBasePosZ};

  // 雲海オブジェクト（手前・奥の2枚構成でループスクロール）
  cloudsObject_ = std::make_unique<Engine::Object3d>();
  cloudsObject_->Initialize(engine_->GetObject3dRenderer());
  cloudsObject_->SetModel("sea_of_clouds.obj");
  cloudsObject_->SetScale(kCloudPlaneScale);
  cloudsObject_->SetRotation(kCloudPlaneRotation);
  cloudsObject_->SetTranslation(kNearCloudPos);
  cloudsObject_->SetColor(kCloudPlaneColor);
  // 鏡面反射は視点・ライト方向でカット毎に白飛びするため、実質無効化
  cloudsObject_->SetShininess(kCloudPlaneShininess);

  cloudsObjectFar_ = std::make_unique<Engine::Object3d>();
  cloudsObjectFar_->Initialize(engine_->GetObject3dRenderer());
  cloudsObjectFar_->SetModel("sea_of_clouds.obj");
  cloudsObjectFar_->SetScale(kCloudPlaneScale);
  cloudsObjectFar_->SetRotation(kCloudPlaneRotation);
  cloudsObjectFar_->SetTranslation(kFarCloudPos);
  cloudsObjectFar_->SetColor(kCloudPlaneColor);
  cloudsObjectFar_->SetShininess(kCloudPlaneShininess);

  // カメラの生成と初期化
  camera_ = std::make_unique<Engine::GameCamera>();
  camera_->SetRotate(kInitialCamRot);
  camera_->SetTranslate(kInitialCamPos);
  camera_->SetFovY(kDefaultCamFovY);

  // デバッグカメラ
  debugCamera_ = std::make_unique<Engine::DebugCamera>();
  debugCamera_->Initialize(kInitialCamPos);

  // デフォルトカメラのセット
  engine_->GetObject3dRenderer()->SetDefaultCamera(camera_.get());

  //===========================
  // パーティクル関係の初期化
  //===========================
  windStreaks_.clear();
  windStreaks_.reserve(kMaxWindStreaks_);
  for (size_t i = 0; i < kMaxWindStreaks_; ++i) {
    WindStreak streak{};
    // ドラゴンとカメラの視界内（幅±4.5m、高さ±1.5m、奥行き-4m〜22m）に集中配置
    float rx = Engine::RandomFloat(-kWindStreakSpawnHalfWidth, kWindStreakSpawnHalfWidth);
    float ry = Engine::RandomFloat(kWindStreakSpawnMinY, 2.0f);
    float rz = Engine::RandomFloat(kWindStreakInitMinZ, kWindStreakInitMaxZ);
    streak.pos = {rx, ry, rz};
    streak.baseLength = Engine::RandomFloat(kWindStreakMinLength, kWindStreakMaxLength);  // 7m〜13mの流線
    streak.speed = Engine::RandomFloat(kWindStreakMinSpeed, kWindStreakMaxSpeed);     // 秒速26〜40mの疾走感
    streak.alpha = Engine::RandomFloat(kWindStreakMinAlpha, kWindStreakMaxAlpha);
    streak.width = Engine::RandomFloat(kWindStreakMinWidth, kWindStreakMaxWidth);   // 2.5〜4.0cmのクッキリ見える風筋
    windStreaks_.push_back(streak);
  }

  // UIの読み込み
  Engine::UIManager::GetInstance()->Load("resources/UI/TitleUI.json");

  // 初回起動時（EXE起動）のみオープニング演出を再生、セレクトから戻った2回目以降はスキップ
  static bool sIsFirstTitleInit = true;
  if (sIsFirstTitleInit) {
    sIsFirstTitleInit = false;
    openingTimer_ = 0.0f;
    uiIntroTimer_ = 0.0f;
    isBgmStarted_ = false;
  } else {
    openingTimer_ = config_.openingDuration;
    uiIntroTimer_ = config_.titleIntroDuration + config_.startTextFadeDuration;
    isBgmStarted_ = true;
    Engine::SoundManager::GetInstance()->PlayBGM("title_bgm");
  }
}

void TitleScene::Finalize() {
  if (postProcess_) {
    postProcess_->SetUseRadialBlur(false);
  }
}

Engine::Vector3 TitleScene::CalcLookAtRot(const Engine::Vector3 &eye, const Engine::Vector3 &target) {
  Engine::Vector3 dir = target - eye;
  float distXZ = std::sqrt(dir.x * dir.x + dir.z * dir.z);
  float pitch = -std::atan2(dir.y, (std::max)(distXZ, kMinLookAtDistXZ));
  float yaw = std::atan2(dir.x, dir.z);
  return {pitch, yaw, 0.0f};
}

void TitleScene::UpdateUI() {
  // 空の1サイクル（120秒 = 昼〜夕〜夜）放置された場合、滑らかに暗転してオープニング演出へループ復帰
  if (!isStarting_) {
    if (skyTimer_ >= config_.skyCycleDuration - config_.fadeDuration && skyTimer_ < config_.skyCycleDuration) {
      // 119.2秒〜120.0秒：暗転フェードアウト
      loopFadeAlpha_ = (skyTimer_ - (config_.skyCycleDuration - config_.fadeDuration)) / config_.fadeDuration;
    } else if (openingTimer_ < config_.fadeDuration && loopFadeAlpha_ > 0.0f) {
      // オープニング冒頭 0.0〜0.8秒：明転フェードイン
      loopFadeAlpha_ = (std::max)(0.0f, 1.0f - openingTimer_ / config_.fadeDuration);
    } else {
      loopFadeAlpha_ = 0.0f;
    }

    if (skyTimer_ >= config_.skyCycleDuration) {
      skyTimer_ = 0.0f;
      openingTimer_ = 0.0f;
      uiIntroTimer_ = 0.0f;
      isBgmStarted_ = false;
      cut_ = std::make_unique<RearWideCut>(*this); // カット1から見せ直す
      loopFadeAlpha_ = 1.0f;
    }
  } else {
    loopFadeAlpha_ = 0.0f;
  }

  // タイトルUIの登場演出タイマー更新
  if (openingTimer_ >= config_.openingDuration - config_.logoLeadTime) {
    uiIntroTimer_ += Engine::kFixedDeltaTime;
    if (!isBgmStarted_) {
      isBgmStarted_ = true;
      Engine::SoundManager::GetInstance()->PlayBGM("title_bgm");
    }
  }

  // タイトルロゴと PRESS SPACE の表示が出きったか判定
  const bool isStartTextReady = (uiIntroTimer_ >= config_.titleIntroDuration + config_.startTextFadeDuration);

  // ステージセレクトシーンへ移行（発進演出トリガー）
  if (GameManager::GetInstance()->IsGlobalPlayMode()) {
    if (!isStarting_ && isStartTextReady && MenuInput::IsDecideTriggered(engine_->GetInputManager())) {
      isStarting_ = true;
      startTimer_ = 0.0f;
      if (camera_) {
        startCamPos_ = camera_->GetTranslate();
        startCamRot_ = camera_->GetRotate();
        // 発進直前の実際のFOVを引き継ぎ、決定押下時のFOV跳ねを防ぐ
        startCamFov_ = camera_->GetFovY();
      }
      startDragonPos_ = dragonTransform_.translate;
      startDragonRot_ = dragonTransform_.rotate;
      hasTransitioned_ = false;
      isStartWindPlayed_ = false;
      // 重厚で迫力のある決定SE (start.mp3) を再生
      Engine::SoundManager::GetInstance()->PlaySE("title_start", kTitleStartSeVolume);
    }
  }

  // スプライト・UIの更新
  Engine::Input *input = GameManager::GetInstance()->IsGlobalPlayMode()
                     ? engine_->GetInputManager()
                     : nullptr;
  Engine::UIManager::GetInstance()->Update(input);

  // 発進演出中・放置ループ暗転中はUIをフェードアウト
  float uiFadeAlpha = (1.0f - loopFadeAlpha_);
  float titleFadeAlpha = uiFadeAlpha;
  if (isStarting_) {
    titleFadeAlpha *= (std::max)(0.0f, 1.0f - startTimer_ / kTitleFadeOutDuration);
  }

  float introT = (std::clamp)(uiIntroTimer_ / config_.titleIntroDuration, 0.0f, 1.0f);
  // EaseOutExpo によるロゴ出現イージング計算
  float easeExpo = (introT >= 1.0f) ? 1.0f : (1.0f - std::pow(2.0f, kEaseOutExpoExponent * introT));
  float titleScale = kTitleBaseScale * (kTitleIntroScaleStart - kTitleIntroScaleDelta * easeExpo);
  float titleSlideY = kTitleIntroSlideOffsetY * (1.0f - easeExpo);
  float titleAlpha = (std::clamp)(introT * kTitleAlphaSpeedMult, 0.0f, 1.0f) * titleFadeAlpha;


  // タイトル各レイヤー（影・本体）
  struct TitleLayer {
    const char *name;
    float offsetX;
    float offsetY;
    Engine::Vector4 color;
  };
  const TitleLayer kLayers[] = {
      // 四方の濃紺シャドウ（全方位アウトライン：左上・右上・左下・右下）
      {"TitleTextShadow_TL", -3.5f, -3.5f, {0.01f, 0.03f, 0.08f, 0.95f}},
      {"TitleTextShadow_TR",  3.5f, -3.5f, {0.01f, 0.03f, 0.08f, 0.95f}},
      {"TitleTextShadow_BL", -3.5f,  3.5f, {0.01f, 0.03f, 0.08f, 0.95f}},
      {"TitleTextShadow_BR",  3.5f,  3.5f, {0.01f, 0.03f, 0.08f, 0.95f}},
      // メイン文字: 鮮やかに輝く純白
      {"TitleText",           0.0f,  0.0f, {1.0f, 1.0f, 1.0f, 1.0f}},
  };
  for (const auto &layer : kLayers) {
    if (auto *node = Engine::UIManager::GetInstance()->GetNodeByName(layer.name)) {
      node->position = {config_.titleCenterX + layer.offsetX,
                        config_.titleCenterY + layer.offsetY + titleSlideY};
      node->scale = {titleScale, titleScale};
      node->color = {layer.color.x, layer.color.y, layer.color.z,
                     layer.color.w * titleAlpha};
    }
  }

  // スタートテキスト（PRESS SPACE）

  float startAlpha = 0.0f;
  float startScale = 1.0f;
  Engine::Vector3 textColor = {1.0f, 1.0f, 1.0f};

  if (isStarting_) {
    // 決定時のスケールポップ＆フラッシュアニメーション (0.20秒)
    if (startTimer_ < config_.popDuration) {
      float t = startTimer_ / config_.popDuration; // 0.0 ~ 1.0
      // スケールポップ (1.0 -> 1.18 -> 1.0)
      startScale = 1.0f + kStartPopScaleAmp * std::sin(t * Engine::kPi);

      // 最初の0.04秒間はフラッシュ、以降はEaseOutで残像フェードアウト
      float fade = (1.0f - t) * (1.0f - t);
      startAlpha = (startTimer_ < kStartFlashDuration) ? 1.0f : fade;
      startAlpha *= (1.0f - loopFadeAlpha_);

      // 押下直後の高輝度カラー設定
      if (startTimer_ < kStartFlashDuration) {
        textColor = kStartFlashColor;
      }
    } else {
      startAlpha = 0.0f;
    }
  } else {
    float startAppear = (std::clamp)((uiIntroTimer_ - config_.titleIntroDuration) / config_.startTextFadeDuration, 0.0f, 1.0f);
    float breathAlpha = kStartBreathMinAlpha + kStartBreathAlphaRange * (0.5f + 0.5f * std::sin(motionTimer_ * kStartBreathSpeed));
    startAlpha = breathAlpha * startAppear * uiFadeAlpha;
    startScale = 1.0f;
  }

  const char *kStartShadows[] = {
      "StartTextShadow_TL", "StartTextShadow_TR",
      "StartTextShadow_BL", "StartTextShadow_BR"};
  for (const auto *shadowName : kStartShadows) {
    if (auto *node = Engine::UIManager::GetInstance()->GetNodeByName(shadowName)) {
      node->scale = {startScale, startScale};
      node->color = Engine::Vector4(config_.shadowColor.x, config_.shadowColor.y, config_.shadowColor.z, kStartShadowMaxAlpha * startAlpha);
    }
  }
  if (auto *node = Engine::UIManager::GetInstance()->GetNodeByName("StartText")) {
    node->scale = {startScale, startScale};
    node->color = Engine::Vector4(textColor.x, textColor.y, textColor.z, startAlpha);
  }
}

void TitleScene::UpdateLaunchSequence(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot, float &outLaunchAccelCurve) {
  startTimer_ += Engine::kFixedDeltaTime;
  float progress = (std::clamp)(startTimer_ / config_.startDuration, 0.0f, 1.0f);

  // 加速カーブ（3乗イージング）
  float accelCurve = progress * progress * progress;
  outLaunchAccelCurve = accelCurve;

  // 羽ばたき：強く速く打ち、加速するほど翼を後ろへ畳む。体は起こさず前へ突っ込む
  dragonWingState_ = {config_.launchWingStrength, config_.launchWingFrequency,
                      config_.launchWingFold * accelCurve, 0.0f, 1.0f, 0.0f};
  // ホワイトアウト完了まで最高速の前進を維持
  float extraTime = (std::max)(0.0f, startTimer_ - config_.startDuration);
  float accelDist = accelCurve * kLaunchAccelDist + extraTime * kLaunchExtraSpeed;

  // 自機が前傾姿勢から急加速へ移行する絶妙なタイミング(0.35s)で飛翔風切りSEを再生
  if (startTimer_ >= kStartWindSeDelay && !isStartWindPlayed_) {
    isStartWindPlayed_ = true;
    Engine::SoundManager::GetInstance()->PlaySE("start_wind", kStartWindSeVolume);
  }

  // 前傾姿勢への補間（SmoothStep）
  float smoothPose = Engine::EaseSmoothStep(progress / kLaunchPoseBlendRatio);

  // 雲海スクロール加速
  float scrollAccel = accelCurve * kLaunchCloudScrollAccel + extraTime * kLaunchCloudScrollExtra;
  ScrollClouds(kBaseCloudScrollSpeed + scrollAccel);

  // 今のカットが、発進のカメラとドラゴンの動きを決める
  cut_->UpdateLaunch({progress, accelCurve, accelDist, extraTime, smoothPose}, outTargetCamPos, outTargetCamRot);

  // DoF
  if (postProcess_) {
    postProcess_->SetDofFocusDistance(kLaunchDofFocusDistance);
    postProcess_->SetDofFocusRange(kLaunchDofFocusRange);
  }

  // ラジアルブラー制御（加速に応じて強度調整）
  if (postProcess_) {
    if (progress >= kRadialBlurStartProgress) {
      postProcess_->SetUseRadialBlur(true);
      float blurProgress = (progress - kRadialBlurStartProgress) / kRadialBlurProgressSpan;
      float blurWidth = blurProgress * blurProgress * kRadialBlurMaxWidth;
      postProcess_->SetRadialBlurCenter(0.5f, 0.5f);
      postProcess_->SetRadialBlurWidth(blurWidth);
      postProcess_->SetRadialBlurInnerRadius(kRadialBlurInnerRadius);
      postProcess_->SetRadialBlurOuterRadius(1.0f);
      postProcess_->SetRadialBlurSamples(kRadialBlurSamples);
    }
  }

  // 加速ピーク（1.30s）に合わせて0.85s時点で白フェードアウトを開始
  if (startTimer_ >= kLaunchTransitionStartTime && !hasTransitioned_) {
    hasTransitioned_ = true;
    Engine::SceneManager::GetInstance()->SetNextTransitionFade(
        kLaunchFadeDuration, Engine::Fade::FadeType::Solid, Engine::Vector4{1.0f, 1.0f, 1.0f, 1.0f});
    Engine::SceneManager::GetInstance()->ChangeScene("STAGE_SELECT");
  }
}

namespace {
// 臨界減衰ばね（Unity の SmoothDamp 相当）。目標へ慣性つきで滑らかに追従する。
Engine::Vector3 SmoothDamp(const Engine::Vector3 &current, const Engine::Vector3 &target, Engine::Vector3 &velocity,
                   float smoothTime, float dt) {
  smoothTime = (std::max)(kMinSmoothTime, smoothTime);
  const float omega = 2.0f / smoothTime;
  const float x = omega * dt;
  const float e = 1.0f / (1.0f + x + kExpApproxQuad * x * x + kExpApproxCubic * x * x * x);
  Engine::Vector3 change = current - target;
  Engine::Vector3 temp = (velocity + change * omega) * dt;
  velocity = (velocity - temp * omega) * e;
  return target + (change + temp) * e;
}
} // namespace

void TitleScene::ScrollClouds(float speed) {
  cloudsScrollZ_ -= speed;
  if (cloudsScrollZ_ <= -kCloudScrollLoopLength) {
    cloudsScrollZ_ += kCloudScrollLoopLength;
  }
  if (cloudsObject_) {
    cloudsObject_->SetTranslation({0.0f, kNearCloudPosY, kNearCloudBasePosZ + cloudsScrollZ_});
  }
  if (cloudsObjectFar_) {
    cloudsObjectFar_->SetTranslation({0.0f, kFarCloudPosY, kFarCloudBasePosZ + cloudsScrollZ_});
  }
}

void TitleScene::UpdateIdleMotion(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // 起動時オープニング演出のタイマー
  openingTimer_ += Engine::kFixedDeltaTime;

  // 雲海スクロール
  ScrollClouds(kBaseCloudScrollSpeed);

  const float dt = Engine::kFixedDeltaTime;
  const float t = openingTimer_; // 起動からの連続時計（オープニングとカット1で共通）
  const bool isOpening = (t < config_.openingDuration);

  // motionTimer_ はオープニング終了後の経過時間（UI呼吸などで使用）
  if (!isOpening) {
    motionTimer_ += dt;
  }

  //===========================
  // ドラゴン: 起動の瞬間から1本の連続した軌道を飛ぶ（「位置につく」瞬間を作らない）
  //===========================
  // 頭上通過 → ゆっくり蛇行が育つ → 8の字、を同じ式で滑らかにつなぐ
  const float weaveEnv = Engine::EaseSmoothStep((t - config_.weaveStartTime) / config_.weaveRampTime);
  const float noiseEnv = Engine::EaseSmoothStep(t / kNoiseRampTime);
  const float tau = (std::max)(0.0f, t - config_.weaveStartTime);

  // テンポの緩急: 蛇行の速さ(位相の進み)を周期的にゆっくり変える（一定の繰り返しに見せない）
  const float tempoW = Engine::kTwoPi / config_.tempoPeriod;
  const float tempoPhase = tau + (config_.tempoVariation / tempoW) * std::sin(tempoW * tau);
  const float tempoRate = 1.0f + config_.tempoVariation * std::cos(tempoW * tau); // d(tempoPhase)/dt
  const float ft = tempoPhase * kWeaveBaseFreq;

  // 振幅の波: 大きく振る時間と落ち着く時間を作る（育ち始めは weaveEnv で連続）
  const float ampMod = 1.0f + config_.ampVariation * std::sin(Engine::kTwoPi * tau / config_.ampPeriod + kAmpModPhaseOffset) * weaveEnv;

  float flightX = std::sin(ft) * kWeaveAmplitudeX * ampMod * weaveEnv;
  float flightY = -std::sin(ft * 2.0f) * kWeaveAmplitudeY * weaveEnv;

  // 見せ場: 一定間隔で、ゆるく高度を上げながらバンクして戻る（Z方向は動かさずカメラ追従に影響させない）
  float eventY = 0.0f;
  float eventVy = 0.0f;
  float eventRoll = 0.0f;
  if (t >= config_.eventFirstTime) {
    const float u = std::fmod(t - config_.eventFirstTime, config_.eventInterval);
    if (u < config_.eventDuration) {
      const float ph = Engine::kPi * u / config_.eventDuration;
      const float bump = std::sin(ph) * std::sin(ph);
      eventY = config_.eventRise * bump;
      eventVy = config_.eventRise * (Engine::kPi / config_.eventDuration) * std::sin(2.0f * ph);
      eventRoll = config_.eventBank * std::sin(2.0f * ph) * bump;
    }
  }
  flightY += eventY;
  // 後方の画面外から減速しながら入り、頭上を通過して定位置(3.0)へ向かう
  const float entryP = (std::min)(t / config_.entryDuration, 1.0f);
  const float entryEase = 1.0f - (1.0f - entryP) * (1.0f - entryP) * (1.0f - entryP);
  float flightZ = config_.entryStartZ + (kDragonCruiseBaseZ - config_.entryStartZ) * entryEase + (1.0f - std::cos(ft)) * kWeaveAmplitudeZ * weaveEnv;

  // 揺らぎ: 周期の異なるsinを重ねて、規則的な繰り返しに見せない
  flightX += (kNoiseAmpX1 * std::sin(kNoiseFreqX1 * t + kNoisePhaseX1) + kNoiseAmpX2 * std::sin(kNoiseFreqX2 * t + kNoisePhaseX2)) * noiseEnv;
  flightY += (kNoiseAmpY1 * std::sin(kNoiseFreqY1 * t + kNoisePhaseY1) + kNoiseAmpY2 * std::sin(kNoiseFreqY2 * t)) * noiseEnv;

  // 速度ベクトルから目標の旋回・傾きを計算（蛇行の成長に合わせて姿勢も育つ）
  float vx = std::cos(ft) * kWeaveAmplitudeX * ampMod * kWeaveBaseFreq * tempoRate * weaveEnv;
  float vy = -2.0f * std::cos(ft * 2.0f) * kWeaveAmplitudeY * kWeaveBaseFreq * tempoRate * weaveEnv + eventVy;

  float roll = -std::sin(ft) * kWeaveRollMax * weaveEnv + eventRoll + kNoiseRollAmp * std::sin(kNoiseRollFreq * t + 0.5f) * noiseEnv;
  float pitch = -vy * kClimbPitchGain + kBaseCruisePitch + kNoisePitchAmp * std::sin(kNoisePitchFreq * t) * noiseEnv;
  float yaw = std::atan2(vx, 2.0f) * kTurnYawGain;

  dragonTransform_.translate = baseDragonPos_ + Engine::Vector3{flightX, flightY, flightZ};
  dragonTransform_.rotate = baseDragonRot_ + Engine::Vector3{pitch, yaw, roll};

  // 羽ばたき：上昇中は強く、傾いた向きと逆の翼を強く打つ（体が右へ傾く roll < 0 で左の翼を強く）
  dragonWingState_.strength =
      (std::clamp)(config_.wingStrength + vy * config_.wingClimbGain, 0.0f, 1.0f);
  dragonWingState_.frequency = config_.wingFrequency;
  dragonWingState_.fold = 0.0f;
  dragonWingState_.asymmetry = (std::clamp)(-roll * config_.wingTurnGain, -1.0f, 1.0f);
  dragonWingState_.hover =
      (std::clamp)(config_.wingHover + vy * config_.wingClimbHover, 0.0f, 1.0f);

  // カメラアングルの自動切り替え（オープニング終了後のみ）。次のカットは今のカットが決める
  if (!isOpening && !isManualCut_) {
    cutTimer_ += dt;
    if (cutTimer_ >= config_.cutDuration) {
      ChangeCut(cut_->CreateNext());
    }
  }

  // オープニングはカット1と同じ追従カメラ、そのあとは今のカットのカメラ
  const CruiseContext context{t, weaveEnv, flightZ};
  if (isOpening) {
    UpdateFollowCamera(context, outTargetCamPos, outTargetCamRot);
  } else {
    cut_->UpdateCruise(context, outTargetCamPos, outTargetCamRot);
  }
}

//===========================
// カメラカットの中身
//===========================

void TitleScene::UpdateFollowCamera(const CruiseContext &context, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  const float dt = Engine::kFixedDeltaTime;
  const float t = context.time;
  const float weaveEnv = context.weaveEnv;
  const float flightZ = context.flightZ;

  // 引きの進行: f=1 でドラゴン真下から見上げ、f=0 でカット1の定位置
  // 開始はSmootherStep、終盤はイーズアウトに寄せて、終端の平坦な尾を短くする
  float opProgress = (std::clamp)((t - config_.camTiltStartTime) / (config_.openingDuration - config_.camTiltStartTime), 0.0f, 1.0f);
  float sSmoother = opProgress * opProgress * opProgress * (opProgress * (opProgress * kSmootherStepCoeff5 - kSmootherStepCoeff4) + kSmootherStepCoeff3);
  float sOut = 1.0f - std::pow(1.0f - opProgress, kOpeningEaseOutPower);
  float f = 1.0f - ((1.0f - opProgress) * sSmoother + opProgress * sOut);

  // 自機が頭上を通過してからカメラのZ追従を始める（それまではカメラは動かない）
  const float followW = Engine::EaseSmoothStep((t - config_.camFollowStartTime) / config_.camFollowBlendTime);

  // カット1のドリフト（時間の連続関数なので、オープニング終了時に継ぎ目が出ない）
  Engine::Vector3 drift = {std::sin(t * 0.5f) * kRearWideDriftAmpX * weaveEnv,
                   std::cos((t - config_.openingDuration) * kRearWideDriftFreqY) * config_.rearWideDriftY, 0.0f};

  // カメラの基準位置: Zのみ自機に追従（X/Yの蛇行には追従せず、画面内で自機が動く）
  Engine::Vector3 anchor = baseDragonPos_ + Engine::Vector3{0.0f, 0.0f, flightZ * followW};

  Engine::Vector3 desiredPos = anchor + Engine::Vector3{
      drift.x * (1.0f - f),
      kOpeningUnderCamY * f + (kRearWideCamY + drift.y) * (1.0f - f),
      -0.5f * f + kRearWideCamZ * (1.0f - f)};

  Engine::Vector3 closeLook = anchor + Engine::Vector3{(dragonTransform_.translate.x - baseDragonPos_.x) * kRearWideLookFollowX, kRearWideLookOffsetY, kRearWideLookOffsetZ};
  Engine::Vector3 upLook = anchor + kOpeningUpLookOffset;
  // 通過後に自機が画面下へ出ないよう、見上げの注視点を自機へ寄せていく
  const float trackW = config_.lookTrackMax * Engine::EaseSmoothStep((t - config_.lookTrackStartTime) / config_.lookTrackBlendTime);
  upLook = Engine::Lerp(upLook, dragonTransform_.translate + kOpeningTrackLookOffset, trackW);
  Engine::Vector3 desiredLook = Engine::Lerp(closeLook, upLook, f);

  // ばね・ダンパーで追従（自機やカメラ目標の急な動きに少し遅れて追い、慣性を出す）
  if (!camSmoothValid_) {
    camSmoothPos_ = desiredPos;
    camSmoothLook_ = desiredLook;
    camSmoothPosVel_ = {0.0f, 0.0f, 0.0f};
    camSmoothLookVel_ = {0.0f, 0.0f, 0.0f};
    camSmoothValid_ = true;
  } else {
    const float settle = Engine::EaseSmoothStep((t - config_.openingDuration) / config_.camSmoothRampTime);
    const float posSmooth = Engine::Lerp(config_.camPosSmoothOpening, config_.camPosSmoothCruise, settle);
    const float lookSmooth = Engine::Lerp(config_.camLookSmoothOpening, config_.camLookSmoothCruise, settle);
    camSmoothPos_ = SmoothDamp(camSmoothPos_, desiredPos, camSmoothPosVel_, posSmooth, dt);
    camSmoothLook_ = SmoothDamp(camSmoothLook_, desiredLook, camSmoothLookVel_, lookSmooth, dt);
  }

  outTargetCamPos = camSmoothPos_;
  outTargetCamRot = CalcLookAtRot(camSmoothPos_, camSmoothLook_);
  if (camera_) {
    camera_->SetFovY(kDefaultCamFovY + kOpeningFovBoost * f);
  }
}

void TitleScene::UpdateFrontTrackingCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット2: 斜め前方並走
  Engine::Vector3 drift = {std::cos(cutTimer_ * kFrontTrackingDriftFreqX) * kFrontTrackingDriftAmpX,
                   std::sin(cutTimer_ * kFrontTrackingDriftFreqY) * kFrontTrackingDriftAmpY,
                   -cutTimer_ * kFrontTrackingDriftSpeedZ};
  outTargetCamPos = dragonTransform_.translate + kFrontTrackingCamOffset + drift;
  // 注視点をドラゴンの画面右・上へずらし、ドラゴンを画面の左下寄りに配置する
  Engine::Vector3 toDragon = Engine::Normalize(dragonTransform_.translate - outTargetCamPos);
  Engine::Vector3 camRight = Engine::Normalize(Engine::Cross(Engine::Vector3{0.0f, 1.0f, 0.0f}, toDragon));
  Engine::Vector3 lookTarget = dragonTransform_.translate + camRight * config_.frameShiftRight +
                       Engine::Vector3{0.0f, config_.frameShiftUp, 0.0f};
  outTargetCamRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  if (camera_) {
    camera_->SetFovY(kFrontTrackingCamFovY);
  }
}

void TitleScene::UpdateLowAngleCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット3: 下からのあおり。ドラゴンの後方下から見上げ、ゆっくり浮上・接近する
  Engine::Vector3 drift = {std::sin(cutTimer_ * kLowAngleDriftFreqX) * kLowAngleDriftAmpX,
                   cutTimer_ * kLowAngleDriftSpeedY, cutTimer_ * kLowAngleDriftSpeedZ};
  outTargetCamPos = dragonTransform_.translate + kLowAngleCamOffset + drift;
  Engine::Vector3 lookTarget = dragonTransform_.translate + kLowAngleLookOffset;
  outTargetCamRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  if (camera_) {
    camera_->SetFovY(kLowAngleCamFovY);
  }
}

void TitleScene::UpdateDistantOverlookCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット4: 遠景の俯瞰（ロングショット）。高空斜め後方から、広大な雲海と空、小さなドラゴンを見下ろす
  Engine::Vector3 drift = {std::sin(cutTimer_ * kDistantDriftFreqX) * kDistantDriftAmpX,
                   std::cos(cutTimer_ * kDistantDriftFreqY) * kDistantDriftAmpY,
                   cutTimer_ * kDistantDriftSpeedZ};
  outTargetCamPos = dragonTransform_.translate + kDistantOverlookCamOffset + drift;
  Engine::Vector3 lookTarget = dragonTransform_.translate + kDistantLookOffset;
  outTargetCamRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  if (camera_) {
    camera_->SetFovY(kDefaultCamFovY);
  }
}

void TitleScene::UpdateWingtipCloseUpCamera(Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット5: 翼端トレイルクローズアップ。右翼の先端に超近接し、光るトレイルと羽ばたきの迫力を捉える
  // 注視点を上にずらしてドラゴンを画面下寄りに収め、タイトルUIとの被りを防ぐ
  Engine::Vector3 drift = {std::sin(cutTimer_ * kWingtipDriftFreqX) * kWingtipDriftAmpX,
                   std::cos(cutTimer_ * kWingtipDriftFreqY) * kWingtipDriftAmpY,
                   cutTimer_ * kWingtipDriftSpeedZ};
  outTargetCamPos = dragonTransform_.translate + kWingtipCamOffset + drift;
  Engine::Vector3 lookTarget = dragonTransform_.translate + kWingtipLookOffset;
  outTargetCamRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  outTargetCamRot.z = dragonTransform_.rotate.z * kWingtipBankSync; // バンクに同調
  if (camera_) {
    camera_->SetFovY(kWingtipCamFovY);
  }
}

void TitleScene::LaunchFromRearWide(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット1（後方）：背後追従しながら前傾姿勢で加速
  dragonTransform_.translate = startDragonPos_ + Engine::Vector3{0.0f, kLaunchRearRiseY * motion.progress, motion.accelDist};
  dragonTransform_.rotate = Engine::Lerp(startDragonRot_, Engine::Vector3{kLaunchPitchAngle, 0.0f, 0.0f}, motion.smoothPose);

  // 通常時の見やすい距離（約 -5.5m）を基準に、発進前傾姿勢に合わせてオフセットを調整
  Engine::Vector3 initialOffset = startCamPos_ - startDragonPos_;
  Engine::Vector3 currentOffset = Engine::Lerp(initialOffset, kLaunchRearReadyOffset, motion.smoothPose);

  // 加速によるカメラの引き離され演出（ドラゴンの急加速にカメラが一瞬遅れて追従することで飛び出し感を表現）
  float lagDistance = motion.accelCurve * kLaunchRearLagZ; // 最大で約3.5m後方に引き離される
  currentOffset.z -= lagDistance;

  outTargetCamPos = dragonTransform_.translate + currentOffset;
  outTargetCamRot = Engine::Lerp(startCamRot_, kLaunchRearCamRot, motion.smoothPose);

  if (camera_) {
    camera_->SetFovY(Engine::Lerp(startCamFov_, kLaunchRearFovY, motion.accelCurve));
  }
}

void TitleScene::LaunchFromFrontTracking(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット2（正面）：カメラ位置を保持し、ドラゴンの前進通過を注視追尾
  float flybyDist = motion.accelCurve * kLaunchFrontFlybyAccel + motion.extraTime * kLaunchFrontFlybyExtra;

  dragonTransform_.translate = startDragonPos_ + Engine::Vector3{0.0f, kLaunchFrontRiseY * motion.progress, flybyDist};
  dragonTransform_.rotate = Engine::Lerp(startDragonRot_, Engine::Vector3{kLaunchPitchAngle, 0.0f, 0.0f}, motion.smoothPose);

  // カメラは初期位置でドラゴンの通過を注視
  outTargetCamPos = startCamPos_ + Engine::Vector3{0.0f, kLaunchFrontCamRiseY * motion.progress, 0.0f};
  Engine::Vector3 lookTarget = dragonTransform_.translate + kLaunchFrontLookOffset;
  Engine::Vector3 desiredRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  outTargetCamRot = Engine::Lerp(startCamRot_, desiredRot, motion.smoothPose);

  if (camera_) {
    camera_->SetFovY(Engine::Lerp(startCamFov_, kLaunchFrontFovY, motion.accelCurve));
  }
}

void TitleScene::LaunchFromLowAngle(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット3（ローアングル）：下からの煽り構図。カメラのZ追従を抑え、ドラゴンが画面斜め上・前方へ一気に突き抜けて飛び去る
  float flyupDist = motion.accelCurve * kLaunchLowFlyupAccel + motion.extraTime * kLaunchLowFlyupExtra;
  dragonTransform_.translate = startDragonPos_ + Engine::Vector3{0.0f, kLaunchLowRiseY * motion.progress + motion.accelCurve * kLaunchLowClimbAccelY, flyupDist};
  dragonTransform_.rotate = Engine::Lerp(startDragonRot_, Engine::Vector3{kLaunchLowPitchAngle, 0.0f, 0.0f}, motion.smoothPose);

  Engine::Vector3 initialOffset = startCamPos_ - startDragonPos_;
  // カメラのZ移動はドラゴンの約25%に抑え、急加速Gで下へ沈みつつ飛び去るドラゴンを仰ぎ見る
  Engine::Vector3 camProgressOffset = Engine::Vector3{initialOffset.x, initialOffset.y - kLaunchLowCamSinkY * motion.accelCurve, initialOffset.z + flyupDist * kLaunchLowCamFollowZRatio - 2.0f * motion.accelCurve};
  outTargetCamPos = startDragonPos_ + camProgressOffset;

  Engine::Vector3 lookTarget = dragonTransform_.translate + Engine::Vector3{0.0f, 1.0f, 0.0f};
  Engine::Vector3 desiredRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  outTargetCamRot = Engine::Lerp(startCamRot_, desiredRot, motion.smoothPose);

  if (camera_) {
    camera_->SetFovY(Engine::Lerp(startCamFov_, kLaunchLowFovY, motion.accelCurve));
  }
}

void TitleScene::LaunchFromDistantOverlook(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット4（遠景見下ろし）：広大な引きアングル。カメラ位置を固定気味にし、自機が遥か彼方（画面奥）へ飛び去る
  float flyawayDist = motion.accelCurve * kLaunchDistantFlyawayAccel + motion.extraTime * kLaunchDistantFlyawayExtra;
  dragonTransform_.translate = startDragonPos_ + Engine::Vector3{0.0f, kLaunchDistantRiseY * motion.progress, flyawayDist};
  dragonTransform_.rotate = Engine::Lerp(startDragonRot_, Engine::Vector3{kLaunchPitchAngle, 0.0f, 0.0f}, motion.smoothPose);

  // カメラ位置は少しだけ上空をゆっくり並行移動
  outTargetCamPos = startCamPos_ + Engine::Vector3{0.0f, kLaunchDistantCamRiseY * motion.progress, motion.extraTime * kLaunchDistantCamExtraZ};
  Engine::Vector3 lookTarget = dragonTransform_.translate + Engine::Vector3{0.0f, 0.0f, 0.0f};
  Engine::Vector3 desiredRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  outTargetCamRot = Engine::Lerp(startCamRot_, desiredRot, motion.smoothPose);

  if (camera_) {
    camera_->SetFovY(Engine::Lerp(startCamFov_, kLaunchDistantFovY, motion.accelCurve));
  }
}

void TitleScene::LaunchFromWingtipCloseUp(const LaunchMotion &motion, Engine::Vector3 &outTargetCamPos, Engine::Vector3 &outTargetCamRot) {
  // カット5（翼端クローズアップ）：超至近距離。強烈な加速Gでカメラが一瞬大きく後方＆外側に置き去りにされる圧倒的臨場感
  dragonTransform_.translate = startDragonPos_ + Engine::Vector3{0.0f, kLaunchWingtipRiseY * motion.progress, motion.accelDist};
  Engine::Vector3 targetRot = Engine::Vector3{kLaunchPitchAngle, 0.0f, startDragonRot_.z * kLaunchWingtipRollRetention};
  dragonTransform_.rotate = Engine::Lerp(startDragonRot_, targetRot, motion.smoothPose);

  Engine::Vector3 wingOffset = startCamPos_ - startDragonPos_;
  float sideSign = (wingOffset.x >= 0.0f) ? 1.0f : -1.0f;
  Engine::Vector3 gLag = Engine::Vector3{sideSign * kLaunchWingtipLagX * motion.accelCurve, kLaunchWingtipLagY * motion.accelCurve, kLaunchWingtipLagZ * motion.accelCurve};

  outTargetCamPos = dragonTransform_.translate + wingOffset + gLag;
  Engine::Vector3 lookTarget = dragonTransform_.translate + kLaunchWingtipLookOffset;
  Engine::Vector3 desiredRot = CalcLookAtRot(outTargetCamPos, lookTarget);
  desiredRot.z = Engine::Lerp(startCamRot_.z, dragonTransform_.rotate.z * kLaunchWingtipCamRollSync, motion.smoothPose);
  outTargetCamRot = Engine::Lerp(startCamRot_, desiredRot, motion.smoothPose);

  if (camera_) {
    camera_->SetFovY(Engine::Lerp(startCamFov_, kLaunchWingtipFovY, motion.accelCurve));
  }
}

void TitleScene::UpdateLighting() {
  // シネマティックカメラカットに連動したライトの向き制御
  // 雲海(上向きの面)への当たり方がカットで変わると色味・明るさが変わるため、
  // 仰角(Y成分)は固定し、水平方向の向き(方位角)だけをカットに合わせて変える。
  const Engine::Vector3 targetHorizontal = cut_->GetLightHorizontal();
  float targetAz = std::atan2(targetHorizontal.x, targetHorizontal.z);
  float currentAz = std::atan2(currentLightDir_.x, currentLightDir_.z);

  // 最短経路で方位角を補間（カット切替時に滑らかに回す）
  float diff = targetAz - currentAz;
  while (diff > Engine::kPi) diff -= 2.0f * Engine::kPi;
  while (diff < -Engine::kPi) diff += 2.0f * Engine::kPi;
  float az = currentAz + diff * kLightAzimuthLerpFactor;

  currentLightDir_ = Engine::Normalize(Engine::Vector3{std::sin(az) * config_.lightHorizontal, config_.lightY,
                                       std::cos(az) * config_.lightHorizontal});

  if (auto *dl = engine_->GetObject3dRenderer()->GetDirectionalLightData()) {
    dl->direction = currentLightDir_;
  }
}

const Engine::ICamera *TitleScene::UpdateActiveCamera(const Engine::Vector3 &targetCamPos, const Engine::Vector3 &targetCamRot) {
#ifdef _DEBUG
  // デバッグカメラ切り替え (Pキー: Debugビルドのみ有効)
  if (engine_->GetInputManager()->IsTriggerKey(DIK_P)) {
    useDebugCamera_ = !useDebugCamera_;
  }
#else
  useDebugCamera_ = false;
#endif

  // カメラへ目標位置・回転を反映
  if (camera_ && !useDebugCamera_) {
    camera_->SetTranslate(targetCamPos);
    camera_->SetRotate(targetCamRot);
  }

  // カメラの更新
  const Engine::ICamera *activeCamera = nullptr;
#ifdef _DEBUG
  if (useDebugCamera_) {
    debugCamera_->Update(*engine_->GetInputManager());
    activeCamera = debugCamera_->GetCamera();
  } else {
    camera_->Update();
    activeCamera = camera_.get();
  }
#else
  camera_->Update();
  activeCamera = camera_.get();
#endif

  // アクティブカメラを描画システムへセット
  engine_->GetObject3dRenderer()->SetDefaultCamera(activeCamera);

  return activeCamera;
}

void TitleScene::Update3DObjects(const Engine::ICamera *activeCamera) {
  // 最新のカメラWVP行列を適用するためカメラ確定後に実行
  if (dragonModel_) {
    dragonObject_->SetTranslation(dragonTransform_.translate);
    dragonObject_->SetRotation(dragonTransform_.rotate);
    dragonModel_->SetWingState(dragonWingState_);
    dragonModel_->Update(kWingDeltaTime_);
  }

  if (cloudsObject_) {
    cloudsObject_->Update();
  }
  if (cloudsObjectFar_) {
    cloudsObjectFar_->Update();
  }

  // 被写界深度（DoF）のオートフォーカス（通常時）
  if (!isStarting_ && postProcess_ && activeCamera) {
    float distToDragon = Engine::Length(dragonTransform_.translate - activeCamera->GetTranslate());
    postProcess_->SetDofFocusDistance(distToDragon);
    postProcess_->SetDofFocusRange(kNormalDofFocusRange);
  }
}

void TitleScene::UpdateWingTrails(const Engine::ICamera *activeCamera, float launchAccelCurve) {
  if (!dragonModel_ || !activeCamera) {
    return;
  }

  // 翼端の現在位置（羽ばたいている翼の、翼端の骨の先）
  Engine::Vector3 currentRightPos = dragonModel_->GetRightWingTip();
  Engine::Vector3 currentLeftPos = dragonModel_->GetLeftWingTip();

  // 相対風速（通常巡航時はドラゴンの体長に合わせた流速、発進加速の進捗に合わせて空間固定へスムーズに移行）
  float windShift = config_.trailWindShift;
  if (isStarting_) {
    // 溜め期間（姿勢変更中）は自然に後方へ流し続け、加速本格化に合わせて空間固定へ移行
    windShift = config_.trailWindShift * (1.0f - launchAccelCurve);
  }

  // 過去の軌跡ノードを後方（-Z方向）へ移動
  for (auto &pos : rightTrailHistory_) {
    pos.z -= windShift;
  }
  for (auto &pos : leftTrailHistory_) {
    pos.z -= windShift;
  }

  // 翼端ノードの追加（発進加速時は高速移動に合わせてサブステップ補間）
  auto AppendTrailNode = [this](std::deque<Engine::Vector3> &history, const Engine::Vector3 &newPos) {
    if (history.empty()) {
      history.push_front(newPos);
      return;
    }

    if (isStarting_) {
      // 発進加速時：フレーム間の移動量が数メートルに達するため、0.25m刻みで補間ノードを挿入
      Engine::Vector3 prevPos = history.front();
      Engine::Vector3 delta = newPos - prevPos;
      float dist = Engine::Length(delta);
      if (dist > config_.stepDist) {
        int steps = static_cast<int>(std::ceil(dist / config_.stepDist));
        steps = (std::min)(steps, kMaxTrailSubSteps); // 上限クリップ
        for (int s = 1; s <= steps; ++s) {
          float t = static_cast<float>(s) / static_cast<float>(steps);
          history.push_front(prevPos + delta * t);
        }
      } else {
        history.push_front(newPos);
      }
    } else {
      // 通常鑑賞モード：1フレーム1ノード
      history.push_front(newPos);
    }
  };

  AppendTrailNode(rightTrailHistory_, currentRightPos);
  AppendTrailNode(leftTrailHistory_, currentLeftPos);

  size_t maxHistory = isStarting_ ? kMaxLaunchTrailHistory : kMaxTrailHistory_;
  while (rightTrailHistory_.size() > maxHistory) {
    rightTrailHistory_.pop_back();
  }
  while (leftTrailHistory_.size() > maxHistory) {
    leftTrailHistory_.pop_back();
  }

  // 発進加速時：一定以上後方に離れた（尾を引きすぎた）古いノードのみ自然に消去
  if (isStarting_) {
    float minZ = currentRightPos.z - kLaunchTrailMaxBackDist;
    while (!rightTrailHistory_.empty() && rightTrailHistory_.back().z < minZ) {
      rightTrailHistory_.pop_back();
    }
    while (!leftTrailHistory_.empty() && leftTrailHistory_.back().z < minZ) {
      leftTrailHistory_.pop_back();
    }
  }

  // トレイルノード列の構築（2点以上あれば生成）
  auto BuildNodes = [this, launchAccelCurve](const std::deque<Engine::Vector3> &history) {
    std::vector<Engine::TrailRenderer::TrailNode> nodes;
    if (!config_.enableTrail || history.size() < 2) {
      return nodes;
    }

    size_t count = history.size();
    nodes.reserve(count);

    for (size_t i = 0; i < count; ++i) {
      float t = static_cast<float>(i) / static_cast<float>(count - 1); // 0.0(根本) -> 1.0(末尾)

      float currentWidth = config_.trailWidth;
      float currentAlpha = config_.trailAlpha;
      if (isStarting_) {
        // 発進加速の進行度（launchAccelCurve）に合わせて滑らかに強調（決定直後の急変を防止）
        currentWidth *= (1.0f + kLaunchTrailWidthBoost * launchAccelCurve);
        currentAlpha = (std::min)(1.0f, currentAlpha * (1.0f + kLaunchTrailAlphaBoost * launchAccelCurve));
      }

      // 太さ: 翼端の付け根は適度に絞り、中間で最大幅、末尾で0に先細り
      float width = currentWidth * (1.0f - t * kTrailTaperRatio);
      if (i == 0) {
        width *= kTrailRootWidthScale;
      }

      // アルファ: 線形フェードアウト（背景の雲海・青空でもしっかりと視認可能）
      float alpha = (1.0f - t) * currentAlpha;

      // 色: コアが爽やかに光るライトシアン（ブルームと自然に調和）
      Engine::Vector4 color = {kTrailColorRgb.x * alpha, kTrailColorRgb.y * alpha, kTrailColorRgb.z * alpha, alpha};

      nodes.push_back({history[i], width, color});
    }
    return nodes;
  };

  auto rightNodes = BuildNodes(rightTrailHistory_);
  auto leftNodes = BuildNodes(leftTrailHistory_);

  Engine::Vector3 camPos = activeCamera->GetTranslate();
  if (!rightNodes.empty()) {
    Engine::TrailRenderer::GetInstance()->AddTrail(rightNodes, camPos);
  }
  if (!leftNodes.empty()) {
    Engine::TrailRenderer::GetInstance()->AddTrail(leftNodes, camPos);
  }
}

void TitleScene::UpdateWindStreaks(const Engine::ICamera *activeCamera) {
  if (!config_.enableWind || !activeCamera) {
    return;
  }

  Engine::Vector3 camPos = activeCamera->GetTranslate();
  Engine::Vector3 dragonPos = dragonTransform_.translate;
  float dt = Engine::kFixedDeltaTime;

  // 発進演出に合わせた流速と長さのブースト
  float boostSpeed = 0.0f;
  float boostLen = 1.0f;
  if (isStarting_) {
    float progress = (std::clamp)(startTimer_ / config_.startDuration, 0.0f, 1.0f);
    float accelCurve = progress * progress * progress;
    float extraTime = (std::max)(0.0f, startTimer_ - config_.startDuration);
    boostSpeed = accelCurve * kWindLaunchBoostAccel + extraTime * kWindLaunchBoostExtra;
    boostLen = 1.0f + accelCurve * kWindLaunchLenAccel + extraTime * kWindLaunchLenExtra;
  }

  for (auto &streak : windStreaks_) {
    float currentSpeed = (streak.speed + boostSpeed) * config_.windSpeedMult;
    streak.pos.z -= currentSpeed * dt;

    float curLen = streak.baseLength * config_.windLengthMult * boostLen;

    // カメラ・ドラゴンの後方に抜けたら前方空間へ再配置
    float backBound = (std::min)(dragonPos.z, camPos.z) - kWindRespawnBackMargin;
    if (streak.pos.z + curLen < backBound) {
      float rx = Engine::RandomFloat(-kWindStreakSpawnHalfWidth, kWindStreakSpawnHalfWidth);
      float ry = Engine::RandomFloat(kWindStreakSpawnMinY, 2.0f);
      float rz = (std::max)(dragonPos.z, camPos.z) + kWindRespawnFrontBaseZ + Engine::RandomFloat(0.0f, kWindRespawnFrontJitterZ);
      streak.pos = {rx, ry, rz};
    }

    // 2点ノード（先端と末尾）を構築
    Engine::Vector3 head = streak.pos;
    Engine::Vector3 tail = streak.pos + Engine::Vector3{0.0f, 0.0f, curLen};

    float a = streak.alpha * config_.windAlpha;

    // 色: クッキリと光るライトシアン（先端から末尾へフェードアウト）
    Engine::Vector4 headColor = {kWindColorRgb.x * a, kWindColorRgb.y * a, kWindColorRgb.z * a, a};
    Engine::Vector4 tailColor = {kWindColorRgb.x * a * kWindTailColorScale, kWindColorRgb.y * a * kWindTailColorScale, kWindColorRgb.z * a * kWindTailColorScale, 0.0f};

    std::vector<Engine::TrailRenderer::TrailNode> nodes;
    nodes.reserve(2);
    nodes.push_back({head, streak.width * kWindHeadWidthScale, headColor});
    nodes.push_back({tail, streak.width, tailColor});

    Engine::TrailRenderer::GetInstance()->AddTrail(nodes, camPos);
  }
}

namespace {
// 時間帯キーフレーム（UpdateSky 内でのみ使用）
struct SkyKeyframe {
  Engine::Vector3 zenith;       // 天頂色
  Engine::Vector3 horizon;      // 地平線色（フォグ色にも使用）
  Engine::Vector3 sunDir;       // 太陽の方向（空上の位置）
  Engine::Vector3 sunColor;     // 太陽色
  float sunIntensity;   // 太陽の強さ
  Engine::Vector3 lightColor;   // ディレクショナルライト色
  float lightIntensity; // ディレクショナルライト強度
  Engine::Vector3 cloudTint;    // 雲海の色味
  float cloudAmount;    // 空の雲量
  float exposure;       // 露出
  float bloomIntensity; // ブルーム強度
};
} // namespace

void TitleScene::UpdateSky(const Engine::ICamera *activeCamera) {
  // 時間帯キーフレーム: 昼 → 午後 → 夕焼け → (昼へ)
  static const SkyKeyframe kKeys[3] = {
      // 昼: 空は鮮やかな青、雲海は白寄り（雲海が最も明るい）
      {{0.04f, 0.24f, 0.74f}, {0.36f, 0.62f, 0.96f}, {-0.35f, 0.62f, 0.70f},
       {1.00f, 0.97f, 0.90f}, 0.70f, {1.00f, 1.00f, 1.00f}, 1.05f,
       {1.50f, 1.54f, 1.60f}, 0.40f, 1.00f, 0.40f},
      // 午後: 少し温かみを帯びる
      {{0.08f, 0.26f, 0.68f}, {0.58f, 0.68f, 0.88f}, {-0.45f, 0.30f, 0.85f},
       {1.00f, 0.88f, 0.65f}, 0.80f, {1.00f, 0.97f, 0.92f}, 1.05f,
       {1.50f, 1.50f, 1.52f}, 0.45f, 1.00f, 0.38f},
      // 夕焼け: 橙は残しつつ明るさを抑え、天頂は紫がかった濃紺
      {{0.10f, 0.13f, 0.38f}, {0.78f, 0.40f, 0.26f}, {-0.55f, 0.15f, 0.80f},
       {1.00f, 0.55f, 0.25f}, 0.55f, {1.00f, 0.72f, 0.50f}, 0.95f,
       {1.45f, 1.10f, 0.95f}, 0.55f, 0.88f, 0.25f},
  };

  skyTimer_ += Engine::kFixedDeltaTime;
  constexpr int kSkyKeyCount = static_cast<int>(std::size(kKeys));
  float phase = std::fmod(skyTimer_ / config_.skyCycleDuration, 1.0f) * static_cast<float>(kSkyKeyCount);
  int i0 = static_cast<int>(phase) % kSkyKeyCount;
  int i1 = (i0 + 1) % kSkyKeyCount;
  float f = phase - std::floor(phase);
  f = Engine::EaseSmoothStep(f);
  const SkyKeyframe &a = kKeys[i0];
  const SkyKeyframe &b = kKeys[i1];

  Engine::Vector3 zenith = Engine::Lerp(a.zenith, b.zenith, f);
  Engine::Vector3 horizon = Engine::Lerp(a.horizon, b.horizon, f);
  Engine::Vector3 sunDir = Engine::Normalize(Engine::Lerp(a.sunDir, b.sunDir, f));
  Engine::Vector3 sunColor = Engine::Lerp(a.sunColor, b.sunColor, f);
  float sunIntensity = Engine::Lerp(a.sunIntensity, b.sunIntensity, f);
  Engine::Vector3 lightColor = Engine::Lerp(a.lightColor, b.lightColor, f);
  float lightIntensity = Engine::Lerp(a.lightIntensity, b.lightIntensity, f);
  Engine::Vector3 cloudTint = Engine::Lerp(a.cloudTint, b.cloudTint, f);
  float cloudAmount = Engine::Lerp(a.cloudAmount, b.cloudAmount, f);
  float exposure = Engine::Lerp(a.exposure, b.exposure, f);
  float bloomIntensity = Engine::Lerp(a.bloomIntensity, b.bloomIntensity, f);

  // スカイボックス（手続き空）
  if (skybox_) {
    skybox_->SetCamera(activeCamera);
    skybox_->SetSkyColors(zenith, horizon);
    skybox_->SetSun(sunDir, sunColor, sunIntensity, cloudAmount);
    skybox_->SetSkyTime(skyTimer_);
    skybox_->Update();
  }

  // フォグ: 遠景の雲が空の濃い青に沈まないよう、地平線色を白寄りにして弱めにかける
  // 空の地平線色と同一にして、雲海の端と空の境目を消す
  Engine::Vector3 fogColor = horizon;
  Engine::FogData fog;
  fog.color = Engine::Vector4(fogColor.x, fogColor.y, fogColor.z, 1.0f);
  fog.nearDist = kSkyFogNearDist;
  fog.farDist = kSkyFogFarDist;
  fog.enabled = 1.0f;
  engine_->GetObject3dRenderer()->SetFog(fog);

  // 露出・ブルームを時間帯に連動（夕焼けの白飛びを抑える）
  // ImGuiからの微調整オフセット（毎フレーム上書きされるため直接値ではなくオフセットで指定）
  exposure += exposureOffset_;
  bloomIntensity += bloomIntensityOffset_;
  if (postProcess_ && !isStarting_) {
    postProcess_->SetExposure(exposure * (1.0f - loopFadeAlpha_));
    postProcess_->SetBloomIntensity(bloomIntensity * (1.0f - loopFadeAlpha_));
  }

  // ライト色（向きは UpdateLighting がカットに合わせて制御）
  if (auto *dl = engine_->GetObject3dRenderer()->GetDirectionalLightData()) {
    dl->color = {lightColor.x, lightColor.y, lightColor.z, 1.0f};
    dl->intensity = lightIntensity;
  }

  // 雲海の色味
  Engine::Vector4 cloudColor = {cloudTint.x, cloudTint.y, cloudTint.z, 1.0f};
  if (cloudsObject_) {
    cloudsObject_->SetColor(cloudColor);
  }
  if (cloudsObjectFar_) {
    cloudsObjectFar_->SetColor(cloudColor);
  }
}

void TitleScene::Update() {
  // Sound更新
  Engine::SoundManager::GetInstance()->Update();

  // 入力・UIの更新
  UpdateUI();

  // 演出計算（カメラ目標位置・回転、加速カーブ）
  Engine::Vector3 targetCamPos = kInitialCamPos;
  Engine::Vector3 targetCamRot = kInitialCamRot;
  float launchAccelCurve = 0.0f;

  if (isStarting_) {
    UpdateLaunchSequence(targetCamPos, targetCamRot, launchAccelCurve);
  } else {
    UpdateIdleMotion(targetCamPos, targetCamRot);
  }

  // カメラカット連動ライティングの更新
  UpdateLighting();

  // カメラ更新とアクティブカメラの確定
  const Engine::ICamera *activeCamera = UpdateActiveCamera(targetCamPos, targetCamRot);

  // 時間帯（空・フォグ・ライト色・雲海色）の更新
  UpdateSky(activeCamera);

  // 3Dオブジェクトの更新
  Update3DObjects(activeCamera);

  // エフェクトの更新
  UpdateWingTrails(activeCamera, launchAccelCurve);
  UpdateWindStreaks(activeCamera);
}

void TitleScene::Draw() { Draw3D(); }

void TitleScene::Draw3D() {
  engine_->Begin3D();

  // Skybox描画
  if (skybox_) {
    engine_->GetSkyboxRenderer()->Begin();
    skybox_->Draw();

    // 通常3Dオブジェクトレンダラーへ復帰
    engine_->GetObject3dRenderer()->Begin();
  }

  // 雲海描画
  if (cloudsObject_) {
    cloudsObject_->Draw();
  }
  if (cloudsObjectFar_) {
    cloudsObjectFar_->Draw();
  }

  // 自機描画
  if (dragonModel_) {
    dragonModel_->Draw();
  }

  // 翼端リボントレイル描画
  if (camera_) {
    auto srvHandle = Engine::TextureManager::GetInstance()->GetSrvHandleGPU("resources/gradationLine.png");
    Engine::TrailRenderer::GetInstance()->Render(camera_->GetViewProjectionMatrix(), srvHandle);
  }
}

void TitleScene::Draw2D() {
  // ここから下で2DオブジェクトのDrawを呼ぶ
  Engine::UIManager::GetInstance()->Draw();
}

void TitleScene::DrawEditorUI() {
#ifdef USE_IMGUI
  ImGui::Begin("Title Scene Settings");
  if (ImGui::CollapsingHeader("Dragon Transform",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::DragFloat3("Base Pos", &baseDragonPos_.x, 0.1f);
    ImGui::DragFloat3("Base Rot", &baseDragonRot_.x, 0.01f);
  }
  if (camera_ &&
      ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
    Engine::Vector3 camPos = camera_->GetTranslate();
    Engine::Vector3 camRot = camera_->GetRotate();
    if (ImGui::DragFloat3("Cam Pos", &camPos.x, 0.1f)) {
      camera_->SetTranslate(camPos);
    }
    if (ImGui::DragFloat3("Cam Rot", &camRot.x, 0.01f)) {
      camera_->SetRotate(camRot);
    }
  }
  if (postProcess_ &&
      ImGui::CollapsingHeader("PostProcess / DoF", ImGuiTreeNodeFlags_DefaultOpen)) {
    float dofDist = postProcess_->GetDofFocusDistance();
    float dofRange = postProcess_->GetDofFocusRange();
    if (ImGui::DragFloat("DoF Focus Distance", &dofDist, 0.1f, 0.0f, 50.0f)) {
      postProcess_->SetDofFocusDistance(dofDist);
    }
    if (ImGui::DragFloat("DoF Focus Range", &dofRange, 0.1f, 0.0f, 20.0f)) {
      postProcess_->SetDofFocusRange(dofRange);
    }
    float bloomThresh = postProcess_->GetBloomThreshold();
    if (ImGui::DragFloat("Bloom Threshold", &bloomThresh, 0.02f, 0.0f, 2.0f)) {
      postProcess_->SetBloomThreshold(bloomThresh);
    }
    // 露出・ブルーム強度は UpdateSky が毎フレーム時間帯から計算するため、オフセットで調整する
    ImGui::DragFloat("Exposure Offset", &exposureOffset_, 0.05f, -2.0f, 2.0f);
    ImGui::DragFloat("Bloom Intensity Offset", &bloomIntensityOffset_, 0.02f, -1.0f, 2.0f);
  }
  if (ImGui::CollapsingHeader("Cinematic Camera Cuts", ImGuiTreeNodeFlags_DefaultOpen)) {
    const char *cutNames[] = {
        "Cut 1: Rear Wide (後方ワイド)",
        "Cut 2: Front Tracking (前方並走)",
        "Cut 3: Low Angle (下からあおり)",
        "Cut 4: Distant Overlook (遠景俯瞰)",
        "Cut 5: Wingtip Close-up (翼端トレイル)",
    };
    int cutIndex = cut_->GetIndex();
    if (ImGui::Combo("Active Cut", &cutIndex, cutNames, IM_ARRAYSIZE(cutNames))) {
      ChangeCut(CreateCut(cutIndex));
    }
    ImGui::Checkbox("Manual Cut (Pause Auto Switch)", &isManualCut_);
    float progress = cutTimer_ / config_.cutDuration;
    ImGui::ProgressBar(progress, ImVec2(-1, 0), "Cut Progress");
  }
  if (ImGui::CollapsingHeader("Wingtip Trail Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::Checkbox("Enable Trail", &config_.enableTrail);
    ImGui::SliderFloat("Trail Width", &config_.trailWidth, 0.01f, 0.50f, "%.3f");
    ImGui::SliderFloat("Trail Alpha", &config_.trailAlpha, 0.05f, 1.0f, "%.2f");
    ImGui::SliderFloat("Trail Speed (Length)", &config_.trailWindShift, 0.05f, 1.00f, "%.2f");
  }
  if (ImGui::CollapsingHeader("Wind Stream Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::Checkbox("Enable Wind Stream", &config_.enableWind);
    ImGui::SliderFloat("Wind Speed Mult", &config_.windSpeedMult, 0.1f, 3.0f, "%.2f");
    ImGui::SliderFloat("Wind Length Mult", &config_.windLengthMult, 0.2f, 3.0f, "%.2f");
    ImGui::SliderFloat("Wind Alpha", &config_.windAlpha, 0.05f, 1.0f, "%.2f");
  }
  if (ImGui::CollapsingHeader("Dragon Wing Config")) {
    dragonModel_->GetWingAnimator().DrawImGui();
  }
  if (ImGui::CollapsingHeader("Title Config")) {
    DrawConfigImGui(kTitleConfigPath, config_);
  }
  ImGui::End();
#endif
}