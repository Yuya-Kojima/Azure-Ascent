#pragma once
#include "Core/GameTime.h"
#include "Actor/DragonWingAnimator.h"
#include "Audio/SoundManager.h"
#include "Core/EngineBase.h"
#include "Math/MathUtil.h"
#include "Scene/BaseScene.h"
#include "Score/ScoreConfig.h"
#include <vector>

namespace Engine { class Sprite; }
namespace Engine { class Object3d; }
class DragonModel;
namespace Engine { class SpriteRenderer; }
namespace Engine { class Object3dRenderer; }
namespace Engine {
class DebugCamera;
}
namespace Engine { class InputKeyState; }
namespace Engine { class Skybox; }
namespace Engine { class ICamera; }
class StageSelectReturn;
class StageSelectReturnSky;
class StageBriefing;

class StageSelectScene : public Engine::BaseScene {

public:  // メンバ関数
  StageSelectScene();
  ~StageSelectScene() override;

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
  /// エディタ用UI描画（拠点の配置調整）
  /// </summary>
  void DrawEditorUI() override;

private: // メンバ関数
  /// <summary>
  /// 空・ライト・フォグを設定する
  /// </summary>
  void UpdateSky(const Engine::ICamera *activeCamera);

  /// <summary>
  /// 拠点のオブジェクト（地面・ドラゴン）に配置を反映する
  /// </summary>
  void ApplyBaseLayout();

  /// <summary>
  /// 出撃演出を始める
  /// </summary>
  /// <param name="isRetry">ゲームオーバーから戻ったときの再出撃か（カメラを引いてから出撃演出につなぐ）</param>
  void StartLaunch(bool isRetry);

  /// <summary>
  /// 出撃演出の更新（S1 かがむ → S2 飛び立ち → S3 雲のフェード）
  /// </summary>
  void UpdateLaunch();

  /// <summary>
  /// ゲームオーバーから戻ったときの演出の更新（選んだものに合わせて、出撃するか拠点のメニューへ戻す）
  /// </summary>
  void UpdateReturn();

private: // メンバ変数(システム用)
  /// <summary>
  /// 拠点の調整値（resources/config/StageSelectConfig.json）
  /// </summary>
  struct Config {
    Engine::Vector3 groundPos = {0.0f, 0.5f, 60.0f}; // 地面の位置（平らな所の高さはドラゴンの足の裏 dragonPos.y にそろえる）
    Engine::Vector3 groundScale = {30.0f, 4.0f, 30.0f}; // 地面の大きさ
    Engine::Vector3 dragonPos = {2.0f, 0.5f, 2.0f}; // 待機するドラゴンの位置（メニューの文字と重ならないよう画面の右寄り）
    Engine::Vector3 dragonRot = {0.0f, -0.5f, 0.0f}; // 待機するドラゴンの向き（ラジアン）
    float dragonScale = 1.7f; // ドラゴンの大きさ
    DragonWingAnimator::State idleWing = {0.1f, 0.5f, 0.4f, 0.0f, 0.0f}; // 羽ばたき：待機（地上の立ち姿勢）
    DragonWingAnimator::State crouchWing = {0.0f, 0.5f, 0.8f, 0.0f, 0.0f}; // 羽ばたき：かがむ
    DragonWingAnimator::State leapWing = {1.0f, 2.6f, 0.0f, 0.0f, 1.0f, 1.0f}; // 羽ばたき：飛び立ち（飛行姿勢）
    Engine::Vector3 cameraPos = {0.0f, 1.2f, -6.0f}; // 地上からやや見上げるカメラの位置
    Engine::Vector3 cameraRot = {-0.07f, 0.0f, 0.0f}; // カメラの向き（ラジアン）
    Engine::Vector3 gloomZenithColor = {0.05f, 0.07f, 0.14f}; // 暗い空（ゲームオーバーから戻ったとき）の天頂の色
    Engine::Vector3 gloomHorizonColor = {0.22f, 0.24f, 0.32f}; // 暗い空の地平線の色
    float gloomSunIntensity = 0.15f; // 暗い空の太陽の強さ
    float gloomCloudAmount = 0.85f; // 暗い空の雲量
    float gloomLightIntensity = 0.55f; // 暗い空のときのライトの強さ
    float menuFadeSec = 0.2f; // メニューが消えるまでの時間（秒）
    float crouchSec = 0.45f; // 沈み込む時間（秒）
    float crouchHoldSec = 0.15f; // かがんだまま止まる時間（秒）
    float crouchDepth = 0.0f; // 沈む深さ（脚を曲げるのは伏せの姿勢で行う）
    float crouchLie = 0.4f; // かがんだときに伏せの姿勢を混ぜる割合（脚を曲げる）
    float crouchGesture = 1.0f; // かがんだときの溜め（頭を下げ、翼をすぼめる）の強さ
    float crouchReleaseSec = 0.15f; // 飛び立ってから、かがんだ姿勢が抜けきるまでの時間（秒）
    float retryPullBack = 4.0f; // 再出撃のとき、肩越しのカメラを水平に後ろへ引く距離
    float retryRaise = 0.6f; // 再出撃のとき、肩越しのカメラを上げる高さ
    float crouchPitch = 0.25f; // かがんだときに機首を下げる角度（ラジアン）
    float dollyDistance = 0.5f; // かがむ間にカメラがドラゴンへ寄る距離
    float flightSec = 1.2f; // 飛び立ってから雲のフェードを始めるまでの時間（秒）
    float leapSpeed = 20.0f; // 跳ねた瞬間の上昇速度（単位/秒）
    float cruiseSpeed = 8.0f; // 跳ねた勢いが落ちたあとの上昇速度（単位/秒）
    float leapDecaySec = 0.12f; // 跳ねた勢いが落ちる速さ（指数関数の時定数、秒）
    float forwardRatio = 0.15f; // 上昇量に対する、向いている方向への前進量の割合
    float flightPitch = -0.9f; // 上昇中の機首の角度（ラジアン。負で上を向く）
    float pitchUpSec = 0.25f; // 機首を上げきるまでの時間（秒）
    float craneFollow = 0.7f; // ドラゴンの移動量のうち、カメラがついて行く割合
    float cameraTurnSec = 0.25f; // カメラがドラゴンへ向ききるまでの時間（秒）
    float lookBelowDragon = 0.6f; // カメラの注視点をドラゴンより下げる量
    float leapShake = 0.08f; // 跳ねた瞬間のカメラの揺れの大きさ
    float leapShakeSec = 0.25f; // 揺れが収まるまでの時間（秒）
    float cloudFadeSec = 0.6f; // 雲が覆う時間と晴れる時間（秒）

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
      visit("groundPos", groundPos);
      visit("groundScale", groundScale);
      visit("dragonPos", dragonPos);
      visit("dragonRot", dragonRot);
      visit("dragonScale", dragonScale);
      visitWing("idleWing.", idleWing);
      visitWing("crouchWing.", crouchWing);
      visitWing("leapWing.", leapWing);
      visit("cameraPos", cameraPos);
      visit("cameraRot", cameraRot);
      visit("gloomZenithColor", gloomZenithColor);
      visit("gloomHorizonColor", gloomHorizonColor);
      visit("gloomSunIntensity", gloomSunIntensity);
      visit("gloomCloudAmount", gloomCloudAmount);
      visit("gloomLightIntensity", gloomLightIntensity);
      visit("menuFadeSec", menuFadeSec);
      visit("crouchSec", crouchSec);
      visit("crouchHoldSec", crouchHoldSec);
      visit("crouchDepth", crouchDepth);
      visit("crouchLie", crouchLie);
      visit("crouchGesture", crouchGesture);
      visit("crouchReleaseSec", crouchReleaseSec);
      visit("retryPullBack", retryPullBack);
      visit("retryRaise", retryRaise);
      visit("crouchPitch", crouchPitch);
      visit("dollyDistance", dollyDistance);
      visit("flightSec", flightSec);
      visit("leapSpeed", leapSpeed);
      visit("cruiseSpeed", cruiseSpeed);
      visit("leapDecaySec", leapDecaySec);
      visit("forwardRatio", forwardRatio);
      visit("flightPitch", flightPitch);
      visit("pitchUpSec", pitchUpSec);
      visit("craneFollow", craneFollow);
      visit("cameraTurnSec", cameraTurnSec);
      visit("lookBelowDragon", lookBelowDragon);
      visit("leapShake", leapShake);
      visit("leapShakeSec", leapShakeSec);
      visit("cloudFadeSec", cloudFadeSec);
    }
  };

  Config config_; // 拠点の調整値

  // カメラ
  std::unique_ptr<Engine::GameCamera> camera_ = nullptr;

  // デバッグカメラ
  std::unique_ptr<Engine::DebugCamera> debugCamera_ = nullptr;

  // デバッグカメラ使用
  bool useDebugCamera_ = false;

private: // メンバ変数(拠点)
  // 空（手続き生成の空。頭上の雲もここで描く）
  std::unique_ptr<Engine::Skybox> skybox_ = nullptr;
  // 雲を流すための経過時間（秒）
  float skyTimer_ = 0.0f;

  // 地面
  std::unique_ptr<Engine::Object3d> groundObject_ = nullptr;

  // 拠点で待機するドラゴン（メニューの文字と重ならないよう画面の右寄りに置く）
  std::unique_ptr<DragonModel> dragonModel_ = nullptr;
  Engine::Object3d *dragonObject_ = nullptr; // dragonModel_ の Object3d（位置・向き・大きさの設定用）

  // 羽ばたき（強さ, 1秒あたりの回数, 畳み具合, 左右差, 姿勢, 羽ばたきの姿勢の割合）。地上では立ち姿勢、飛び立つと飛行姿勢
  static constexpr float kWingDeltaTime_ = Engine::kFixedDeltaTime; // 羽ばたきを進める1フレームの時間（秒）


private: // メンバ変数(出撃前の確認画面)
  std::unique_ptr<StageBriefing> briefing_;
  // 次のランクの基準
  ScoreConfig scoreConfig_;

  /// <summary>
  /// 確認画面の更新（「出撃」なら飛び立ち、「戻る」ならいつものメニューへ）
  /// </summary>
  void UpdateBriefing();

private: // メンバ変数(ゲームオーバーから戻ったとき)
  std::unique_ptr<StageSelectReturn> returnSequence_;
  // 戻ったときの雲の天井と光
  std::unique_ptr<StageSelectReturnSky> returnSky_;
  // いつもの拠点の露出（戻ったときの露出から戻す先）
  float baseExposure_ = 0.0f;
  // 空の暗さ（0: いつもの昼の空 〜 1: ゲームオーバーから戻ったときの暗い空）
  float gloom_ = 0.0f;
  // 雲の天井の雷の時刻（戻ったときの演出の間は演出の時刻、終わったあとはそこから進める。秒）
  float lightningTime_ = 0.0f;
  // 戻ったときの演出で、UI が出るまで BGM を待っているか
  bool isBgmPending_ = false;

private: // メンバ変数(出撃演出)
  // 出撃演出を始めたときのカメラの位置・向き（ここからかがみ、飛び立ちを追う）
  Engine::Vector3 launchCameraPos_{};
  Engine::Vector3 launchCameraRot_{};
  // 再出撃を選んだ瞬間のカメラの位置・向き（ここから出撃演出のカメラへ寄せる）
  Engine::Vector3 retryCameraPos_{};
  Engine::Vector3 retryCameraRot_{};
  bool isRetryLaunch_ = false;
  // 出撃演出の姿勢（かがむ）
  DragonWingAnimator::Gesture launchGesture_;
  bool isLaunching_ = false;
  // 出撃を押してからの経過時間（秒）
  float launchTimer_ = 0.0f;
  // 雲のフェードでシーン切り替えを要求したか
  bool hasRequestedSceneChange_ = false;

  // S1 かがむ

  // 再出撃のとき、肩越しのカメラを引く

  // S2 飛び立ち

  // S3 雲のフェード

private:
  /*ポインタ参照
  ------------------*/
  // エンジン
  Engine::EngineBase *engine_ = nullptr;
};
