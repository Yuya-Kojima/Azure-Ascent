#include "StageSelectScene.h"
#include "Core/GameTime.h"
#include "Actor/DragonModel.h"
#include "Camera/GameCamera.h"
#include "Debug/DebugCamera.h"
#include "Framework/ConfigValue.h"
#include "Framework/GameManager.h"
#include "Framework/MenuInput.h"
#include "Framework/UIManager.h"
#include "Input/InputKeyState.h"
#include "Model/ModelManager.h"
#include "Object3d/Object3d.h"
#include "Render/SkyBox/SkyBox.h"
#include "Renderer/Object3dRenderer.h"
#include "Renderer/PostProcess.h"
#include "Renderer/SpriteRenderer.h"
#include "Scene/SceneManager.h"
#include "Scene/DarkCloudTransition.h"
#include "Scene/StageLighting.h"
#include "Scene/StageBriefing.h"
#include "Scene/StageSelectReturn.h"
#include "Scene/StageSelectReturnSky.h"
#include "Scene/UiPlate.h"
#include "Texture/TextureManager.h"
#include <array>

#ifdef USE_IMGUI
#include "Debug/ImGuiManager.h"
#endif

namespace {
// 拠点の調整値のファイル
const char *const kStageSelectConfigPath = "resources/config/StageSelectConfig.json";

// いつもの昼の空
const Engine::Vector3 kDayZenithColor = {0.04f, 0.24f, 0.74f}; // 昼の空の天頂の色
const Engine::Vector3 kDayHorizonColor = {0.36f, 0.62f, 0.96f}; // 昼の空の地平線の色
constexpr float kDaySunIntensity = 0.70f; // 昼の空の太陽の強さ
constexpr float kDayCloudAmount = 0.6f; // 昼の空の雲量
// ライト
const Engine::Vector3 kDayLightDirection = {0.55f, -0.45f, 0.65f}; // ライトの向き（正規化前）
constexpr float kDayLightIntensity = 1.05f; // 昼の空のときのライトの強さ
// フォグ
constexpr float kFogNearDist = 40.0f; // フォグがかかり始める距離
constexpr float kFogFarDist = 300.0f; // フォグで完全に溶ける距離
// 跳ねた瞬間のカメラの揺れ
constexpr float kLeapShakeFreqX = 53.0f; // 横の揺れの角周波数（ラジアン/秒）
constexpr float kLeapShakeFreqY = 71.0f; // 縦の揺れの角周波数（ラジアン/秒）
constexpr float kLeapShakePhaseY = 1.3f; // 縦の揺れの位相のずれ（ラジアン）
} // namespace

StageSelectScene::StageSelectScene() = default;
StageSelectScene::~StageSelectScene() = default;

void StageSelectScene::Initialize(Engine::EngineBase *engine) {

  // 基底クラスの初期化（PostProcessの生成など）
  Engine::BaseScene::Initialize(engine);

  // 参照をコピー
  engine_ = engine;

  // 調整値の読み込み
  LoadConfigFile(kStageSelectConfigPath, config_);

  // カメラの生成と初期化
  camera_ = std::make_unique<Engine::GameCamera>();

  // デバッグカメラ
  debugCamera_ = std::make_unique<Engine::DebugCamera>();
  debugCamera_->Initialize(config_.cameraPos);

  //===========================
  // 拠点（地上から空を見上げる）
  //===========================
  // 空：タイトルと同じ手続き生成の空
  skybox_ = Engine::Skybox::CreateProceduralSky(engine_->GetSkyboxRenderer());

  Engine::ModelManager::GetInstance()->LoadModel("terrain.obj");

  // 地面
  groundObject_ = std::make_unique<Engine::Object3d>();
  groundObject_->Initialize(engine_->GetObject3dRenderer());
  groundObject_->SetModel("terrain.obj");
  // 地面を大きく引き伸ばすと草のテクスチャがぼやけるので、繰り返し貼って細かさを保つ
  const float kGroundTextureRepeat = 40.0f;
  groundObject_->SetUVTransform(
      Engine::MakeScaleMatrix({kGroundTextureRepeat, kGroundTextureRepeat, 1.0f}));

  // ドラゴン（羽ばたくボーン付きモデル。見た目は DragonModel で設定）
  dragonModel_ = std::make_unique<DragonModel>();
  dragonModel_->Initialize(engine_->GetObject3dRenderer(),
                           engine_->GetSrvManager());
  dragonObject_ = dragonModel_->GetObject3d();
  dragonModel_->SetWingStateImmediate(config_.idleWing);

  ApplyBaseLayout();

  // デフォルトカメラのセット
  engine_->GetObject3dRenderer()->SetDefaultCamera(camera_.get());

  // UIのクリアとこのシーン用のUIの準備
  Engine::UIManager::GetInstance()->Load("resources/UI/StageSelectUI.json");

  // オーディオ読み込み
  static constexpr std::array<Engine::SoundManager::SoundAsset, 2> kSounds = {{
      {"ui_decide", "resources/Sounds/ui_decide.wav"},
      {"title_bgm", "resources/Sounds/title_bgm.mp3"},
  }};
  Engine::SoundManager::GetInstance()->Load(kSounds);

  // 出撃前の確認画面
  scoreConfig_.Load();
  StageBriefing::LoadConfig();
  UiPlate::LoadConfig();
  briefing_ = std::make_unique<StageBriefing>();
  briefing_->Initialize(engine_->GetSpriteRenderer());

  // ゲームオーバーから戻ったときは、倒れたドラゴンが起き上がる演出から始め、BGM は UI が出てから流す
  returnSequence_ = std::make_unique<StageSelectReturn>();
  returnSequence_->Initialize(engine_->GetSpriteRenderer());
  returnSky_ = std::make_unique<StageSelectReturnSky>();
  returnSky_->Initialize(engine_->GetCloudSeaRenderer());
  baseExposure_ = postProcess_->GetExposure();
  GameManager *gameManager = GameManager::GetInstance();
  if (gameManager->IsReturningFromGameOver()) {
    gameManager->ClearGameOverReturn();
    gloom_ = 1.0f;
    isBgmPending_ = true;
    returnSequence_->Start(config_.dragonPos, config_.dragonRot, config_.cameraPos, config_.cameraRot,
                           gameManager->GetGameOverProgress());
    Engine::UIManager::GetInstance()->SetGlobalAlpha(0.0f);
  } else {
    Engine::SoundManager::GetInstance()->PlayBGM("title_bgm");
  }
}

void StageSelectScene::Finalize() {
  // ゲームオーバーから戻ったときに入れた環境光と縁の光を、次のシーンへ残さない
  StageLighting::ResetSharedLight(engine_->GetObject3dRenderer());
}

void StageSelectScene::Update() {

  // Sound更新
  Engine::SoundManager::GetInstance()->Update();

  // スプライト（UI）の更新。出撃演出中・確認画面・ゲームオーバーから戻ったときの演出中はメニューを操作させない
  Engine::Input *input = GameManager::GetInstance()->IsGlobalPlayMode() &&
                         !isLaunching_ && !returnSequence_->IsActive() &&
                         !briefing_->IsActive()
                     ? engine_->GetInputManager()
                     : nullptr;
  Engine::UIManager::GetInstance()->Update(input);

  // デバッグカメラ切り替え
  if (engine_->GetInputManager()->IsTriggerKey(DIK_P)) {
    if (useDebugCamera_) {
      useDebugCamera_ = false;
    } else {
      useDebugCamera_ = true;
    }
  }

  // ゲームオーバーから戻ったときの演出と UI
  if (returnSequence_->IsActive()) {
    UpdateReturn();
  }

  // 出撃前の確認画面
  if (briefing_->IsActive()) {
    UpdateBriefing();
  }

  // 決定の処理
  if (GameManager::GetInstance()->IsGlobalPlayMode() && !isLaunching_ &&
      !returnSequence_->IsActive() && !briefing_->IsActive()) {
    if (MenuInput::IsDecideTriggered(engine_->GetInputManager())) {
      Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
      std::string selectedName = Engine::UIManager::GetInstance()->GetFocusedNodeName();

      // 雲を突き抜ける遷移
      // 雲の量の増え方はノイズの分布で緩急が付くので、イージングは Linear にする
      const float kCloudTransitionSec = 1.0f;
      const Engine::Vector4 kCloudColor = {1.0f, 1.0f, 1.0f, 1.0f};

      // ステージを選ぶと、確認画面を出す（出撃を選ぶと、ドラゴンが飛び立つ演出のあとで雲のフェードに入る）
      if (selectedName == "Stage1Text") {
        GameManager::GetInstance()->SetCurrentLevel("level_editor.json");
        briefing_->Start(GameManager::GetInstance()->GetCurrentLevel(),
                         scoreConfig_);
        Engine::UIManager::GetInstance()->SetGlobalAlpha(0.0f);
      } else if (selectedName == "BackText") {
        // タイトルも雲の上にあるので、出撃と同じく雲を突き抜けて上昇する
        Engine::SceneManager::GetInstance()->SetNextTransitionFade(
            kCloudTransitionSec, Engine::Fade::FadeType::Cloud, kCloudColor,
            Engine::Fade::EasingType::Linear);
        Engine::SceneManager::GetInstance()->ChangeScene("TITLE");
      }
    }
  }

  //=======================
  // 拠点の配置と出撃演出
  //=======================
  ApplyBaseLayout();
  if (isLaunching_) {
    UpdateLaunch();
  } else if (returnSequence_->IsDrivingDragon()) {
    dragonObject_->SetTranslation(returnSequence_->GetDragonPosition());
    dragonObject_->SetRotation(returnSequence_->GetDragonRotation());
    camera_->SetTranslate(returnSequence_->GetCameraPosition());
    camera_->SetRotate(returnSequence_->GetCameraRotation());
  }

  //=======================
  // カメラの更新
  //=======================
  const Engine::ICamera *activeCamera = nullptr;

  if (useDebugCamera_) {
    debugCamera_->Update(*engine_->GetInputManager());
    activeCamera = debugCamera_->GetCamera();
  } else {
    camera_->Update();
    activeCamera = camera_.get();
  }

  // アクティブカメラを描画で使用する
  engine_->GetObject3dRenderer()->SetDefaultCamera(activeCamera);

  //=======================
  // 拠点の更新
  //=======================
  UpdateSky(activeCamera);
  groundObject_->Update();

  // 羽ばたき：待機 → かがむ → 飛び立ち。戻ったときの演出の間は演出が決める
  if (!isLaunching_ && returnSequence_->IsDrivingDragon()) {
    dragonModel_->SetWingState(returnSequence_->GetWingState());
  } else if (!isLaunching_) {
    dragonModel_->SetWingState(config_.idleWing);
  } else if (launchTimer_ < config_.crouchSec + config_.crouchHoldSec) {
    dragonModel_->SetWingState(config_.crouchWing);
  } else {
    dragonModel_->SetWingState(config_.leapWing);
  }
  // 姿勢：出撃演出のかがみ。再出撃の直後は、伏せて見上げる姿勢が抜けきるまで重ねる
  DragonWingAnimator::Gesture gesture =
      isLaunching_ ? launchGesture_ : DragonWingAnimator::Gesture{};
  if (returnSequence_->IsActive()) {
    const DragonWingAnimator::Gesture &returnGesture =
        returnSequence_->GetGesture();
    gesture.lie = (std::max)(gesture.lie, returnGesture.lie);
    gesture.lieChest = returnGesture.lieChest;
    gesture.lookUp = returnGesture.lookUp;
  }
  dragonModel_->GetWingAnimator().SetGesture(gesture);
  // 竜の力の光：ゲームオーバーから戻ったときは演出が決める（拠点に残ったあとも、最後の光のまま）
  if (gloom_ > 0.0f) {
    dragonModel_->SetGlow(returnSequence_->GetGlow());
  }
  dragonModel_->Update(kWingDeltaTime_);
}

void StageSelectScene::UpdateBriefing() {
  Engine::Input *input = GameManager::GetInstance()->IsGlobalPlayMode()
                     ? engine_->GetInputManager()
                     : nullptr;
  briefing_->Update(input);
  switch (briefing_->ConsumeChoice()) {
  case StageBriefing::Choice::Sortie:
    Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
    StartLaunch(false);
    break;
  case StageBriefing::Choice::Back:
    Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
    break;
  case StageBriefing::Choice::None:
    break;
  }
  // 戻ると決めて板が消えきったら、いつものメニューを出す
  if (!briefing_->IsActive() && !isLaunching_) {
    Engine::UIManager::GetInstance()->SetGlobalAlpha(1.0f);
  }
}

void StageSelectScene::UpdateReturn() {
  Engine::Input *input = GameManager::GetInstance()->IsGlobalPlayMode() && !isLaunching_
                     ? engine_->GetInputManager()
                     : nullptr;
  returnSequence_->Update(input);

  if (isBgmPending_ && returnSequence_->IsMenuShown()) {
    Engine::SoundManager::GetInstance()->PlayBGM("title_bgm");
    isBgmPending_ = false;
  }

  switch (returnSequence_->ConsumeChoice()) {
  case StageSelectReturn::Choice::Retry:
    // 同じステージへ、いつもの出撃演出で飛び立つ
    Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
    StartLaunch(true);
    break;
  case StageSelectReturn::Choice::Stay:
    Engine::SoundManager::GetInstance()->PlaySE("ui_decide");
    break;
  case StageSelectReturn::Choice::None:
    break;
  }

  // 拠点に残ると決めてカメラが戻りきったら、いつものメニューを出す
  if (!returnSequence_->IsActive() && !isLaunching_) {
    Engine::UIManager::GetInstance()->SetGlobalAlpha(1.0f);
  }
}

void StageSelectScene::UpdateSky(const Engine::ICamera *activeCamera) {
  // タイトルの「昼」と同じ空。頭上に雲がかかるよう雲量はタイトルより多め
  // gloom_ の分だけ、ゲームオーバーから戻ったときの暗い空へ寄せる
  const Engine::Vector3 kZenith =
      Engine::Lerp(kDayZenithColor, config_.gloomZenithColor, gloom_);
  const Engine::Vector3 kHorizon =
      Engine::Lerp(kDayHorizonColor, config_.gloomHorizonColor, gloom_);
  const Engine::Vector3 kSunDir = {-0.35f, 0.62f, 0.70f};
  const Engine::Vector3 kSunColor = {1.00f, 0.97f, 0.90f};
  const float kSunIntensity = Engine::Lerp(kDaySunIntensity, config_.gloomSunIntensity, gloom_);
  const float kCloudAmount = Engine::Lerp(kDayCloudAmount, config_.gloomCloudAmount, gloom_);
  const float kSkyTimeStep = Engine::kFixedDeltaTime;

  skyTimer_ += kSkyTimeStep;
  skybox_->SetCamera(activeCamera);
  skybox_->SetSkyColors(kZenith, kHorizon);
  skybox_->SetSun(Engine::Normalize(kSunDir), kSunColor, kSunIntensity, kCloudAmount);
  skybox_->SetSkyTime(skyTimer_);
  skybox_->Update();

  // ライト：ライトとフォグは全シーン共通の設定なので、このシーンの値で毎フレーム上書きする
  if (auto *dl = engine_->GetObject3dRenderer()->GetDirectionalLightData()) {
    dl->direction = Engine::Normalize(kDayLightDirection);
    dl->color = {1.0f, 1.0f, 1.0f, 1.0f};
    dl->intensity = Engine::Lerp(kDayLightIntensity, config_.gloomLightIntensity, gloom_);
  }

  // フォグ：地面の端を地平線の色に溶かして、空との境目を消す
  Engine::FogData fog;
  fog.color = Engine::Vector4(kHorizon.x, kHorizon.y, kHorizon.z, 1.0f);
  fog.nearDist = kFogNearDist;
  fog.farDist = kFogFarDist;
  fog.enabled = 1.0f;
  engine_->GetObject3dRenderer()->SetFog(fog);

  //===========================
  // ゲームオーバーから戻ったとき：雲の天井と、カメラ側から照らす光
  //===========================
  returnSky_->ApplyMaterials(groundObject_.get(), dragonObject_, gloom_);
  if (gloom_ > 0.0f) {
    if (returnSequence_->IsActive()) {
      lightningTime_ = returnSequence_->GetTime();
    } else {
      lightningTime_ += kSkyTimeStep;
    }
    returnSky_->Update(activeCamera, kSkyTimeStep, lightningTime_, config_.dragonPos,
                       config_.dragonRot.y);
    returnSky_->ApplyLighting(engine_->GetObject3dRenderer(), fog,
                              postProcess_.get(), baseExposure_,
                              config_.dragonRot.y, gloom_);
  } else {
    postProcess_->SetExposure(baseExposure_);
    postProcess_->SetUseBloom(false);
  }
}

void StageSelectScene::ApplyBaseLayout() {
  camera_->SetTranslate(config_.cameraPos);
  camera_->SetRotate(config_.cameraRot);

  groundObject_->SetTranslation(config_.groundPos);
  groundObject_->SetScale(config_.groundScale);

  dragonObject_->SetTranslation(config_.dragonPos);
  dragonObject_->SetRotation(config_.dragonRot);
  dragonObject_->SetScale({config_.dragonScale, config_.dragonScale, config_.dragonScale});
}

void StageSelectScene::StartLaunch(bool isRetry) {
  // 今映しているカメラから出撃演出を始める
  launchCameraPos_ = camera_->GetTranslate();
  launchCameraRot_ = camera_->GetRotate();
  // 再出撃のときは、ドラゴンに近い肩越しのカメラを、向きはそのまま水平に後ろへ引き、上げた所から始める
  isRetryLaunch_ = isRetry;
  retryCameraPos_ = launchCameraPos_;
  retryCameraRot_ = launchCameraRot_;
  if (isRetry) {
    const Engine::Vector3 viewForward = {std::sin(launchCameraRot_.y), 0.0f,
                                 std::cos(launchCameraRot_.y)};
    launchCameraPos_ += viewForward * -config_.retryPullBack +
                        Engine::Vector3{0.0f, config_.retryRaise, 0.0f};
  }
  launchGesture_ = {};
  isLaunching_ = true;
  launchTimer_ = 0.0f;
  hasRequestedSceneChange_ = false;
}

void StageSelectScene::UpdateLaunch() {
  const float kFrameSec = Engine::kFixedDeltaTime;
  launchTimer_ += kFrameSec;

  // メニュー：薄くして消す
  float menuFade = (std::min)(launchTimer_ / config_.menuFadeSec, 1.0f);
  // 消えているメニューは出さない
  Engine::UIManager::GetInstance()->SetGlobalAlpha(
      (std::min)(Engine::UIManager::GetInstance()->GetGlobalAlpha(), 1.0f - menuFade));

  //===========================
  // S1 かがむ：沈み込みながら機首を下げ、少し止まってためる
  // カメラはその間にドラゴンへ少し寄る
  //===========================
  float crouchEase = Engine::EaseOutQuad((std::min)(launchTimer_ / config_.crouchSec, 1.0f));
  Engine::Vector3 crouchedPos = config_.dragonPos - Engine::Vector3{0.0f, config_.crouchDepth, 0.0f};
  Engine::Vector3 dragonPos = Engine::Lerp(config_.dragonPos, crouchedPos, crouchEase);
  // 再出撃の直後は、伏せて沈んでいた高さから起き上がる
  if (returnSequence_->IsActive()) {
    dragonPos.y = (std::min)(dragonPos.y,
                             returnSequence_->GetDragonPosition().y);
  }
  // 姿勢：伏せの姿勢を混ぜて脚を曲げ、頭を下げて翼をすぼめる。飛び立つと抜ける
  float crouchTotalSec = config_.crouchSec + config_.crouchHoldSec;
  const float crouchRelease =
      1.0f - Engine::EaseOutQuad(std::clamp(
                 (launchTimer_ - crouchTotalSec) / config_.crouchReleaseSec,
                 0.0f, 1.0f));
  launchGesture_ = {};
  launchGesture_.lie = config_.crouchLie * crouchEase * crouchRelease;
  launchGesture_.crouch = config_.crouchGesture * crouchEase * crouchRelease;
  Engine::Vector3 dragonRot = config_.dragonRot;
  dragonRot.x += config_.crouchPitch * crouchEase;

  float dollyEase =
      Engine::EaseInOutQuad((std::min)(launchTimer_ / crouchTotalSec, 1.0f));
  Engine::Vector3 toDragon = Engine::Normalize(config_.dragonPos - launchCameraPos_);
  Engine::Vector3 cameraPos =
      launchCameraPos_ + toDragon * (config_.dollyDistance * dollyEase);
  Engine::Vector3 cameraRot = launchCameraRot_;

  float flightTime = launchTimer_ - crouchTotalSec;
  if (flightTime > 0.0f) {
    //===========================
    // S2 飛び立ち
    // 上昇量 h(t) = vc*t + (v0 - vc)*τ*(1 - e^(-t/τ))
    // 速度は跳ねた瞬間の v0 から、時定数 τ で一定の速度 vc へなめらかに落ちる
    //===========================
    float height =
        config_.cruiseSpeed * flightTime +
        (config_.leapSpeed - config_.cruiseSpeed) * config_.leapDecaySec *
            (1.0f - std::exp(-flightTime / config_.leapDecaySec));
    Engine::Vector3 heading = {std::sin(config_.dragonRot.y), 0.0f, std::cos(config_.dragonRot.y)};
    dragonPos = crouchedPos + Engine::Vector3{0.0f, height, 0.0f} +
                heading * (height * config_.forwardRatio);

    // 機首：かがんだ角度から上昇の角度へ
    float pitchEase =
        Engine::EaseOutCubic((std::min)(flightTime / config_.pitchUpSec, 1.0f));
    dragonRot.x =
        Engine::Lerp(config_.dragonRot.x + config_.crouchPitch, config_.flightPitch, pitchEase);

    // カメラ：ドラゴンの移動量の一部だけついて行き（クレーン）、ドラゴンより少し下を見る
    cameraPos += (dragonPos - crouchedPos) * config_.craneFollow;
    float turnEase =
        Engine::EaseInOutQuad((std::min)(flightTime / config_.cameraTurnSec, 1.0f));
    Engine::Vector3 lookTarget =
        dragonPos - Engine::Vector3{0.0f, config_.lookBelowDragon * turnEase, 0.0f};
    Engine::Vector3 lookRot = Engine::LookRotation(cameraPos, lookTarget);
    cameraRot.x = Engine::LerpAngle(launchCameraRot_.x, lookRot.x, turnEase);
    cameraRot.y = Engine::LerpAngle(launchCameraRot_.y, lookRot.y, turnEase);

    // 跳ねた瞬間の揺れ：2つの周波数のsinでずらし、残り時間の2乗で弱める
    float shakeRemain =
        1.0f - (std::min)(flightTime / config_.leapShakeSec, 1.0f);
    float shakePower = config_.leapShake * shakeRemain * shakeRemain;
    cameraPos += Engine::Vector3{std::sin(flightTime * kLeapShakeFreqX),
                         std::sin(flightTime * kLeapShakeFreqY + kLeapShakePhaseY), 0.0f} *
                 shakePower;

    //===========================
    // S3 雲のフェード：雲が画面の上から覆う。空が暗いとき（ゲームオーバーから戻ったとき）は暗い雲
    //===========================
    if (!hasRequestedSceneChange_ && flightTime >= config_.flightSec) {
      if (gloom_ > 0.0f) {
        DarkCloudTransition::SetNext(config_.cloudFadeSec, Engine::Fade::FadeType::Cloud);
      } else {
        const Engine::Vector4 kCloudColor = {1.0f, 1.0f, 1.0f, 1.0f};
        Engine::SceneManager::GetInstance()->SetNextTransitionFade(
            config_.cloudFadeSec, Engine::Fade::FadeType::Cloud, kCloudColor,
            Engine::Fade::EasingType::Linear);
      }
      Engine::SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
      hasRequestedSceneChange_ = true;
    }
  }

  // 再出撃のときは、選んだ瞬間のカメラから、かがみ終わるまでに出撃演出のカメラへ寄せる
  if (isRetryLaunch_) {
    const float retryBlend = Engine::EaseInOutCubic(
        (std::min)(launchTimer_ / crouchTotalSec, 1.0f));
    cameraPos = Engine::Lerp(retryCameraPos_, cameraPos, retryBlend);
    cameraRot = {Engine::LerpAngle(retryCameraRot_.x, cameraRot.x, retryBlend),
                 Engine::LerpAngle(retryCameraRot_.y, cameraRot.y, retryBlend),
                 Engine::LerpAngle(retryCameraRot_.z, cameraRot.z, retryBlend)};
  }

  dragonObject_->SetTranslation(dragonPos);
  dragonObject_->SetRotation(dragonRot);
  camera_->SetTranslate(cameraPos);
  camera_->SetRotate(cameraRot);
}

void StageSelectScene::Draw() { Draw3D(); }

void StageSelectScene::Draw3D() {
  engine_->Begin3D();

  // 空
  engine_->GetSkyboxRenderer()->Begin();
  skybox_->Draw();

  // 通常の3Dオブジェクト
  engine_->GetObject3dRenderer()->Begin();
  groundObject_->Draw();
  dragonModel_->Draw();

  // ゲームオーバーから戻ったときの雲の天井と稲妻（不透明な物のあと。深度を読んで物の手前まで重ねる）
  if (gloom_ > 0.0f) {
    returnSky_->Draw();
    engine_->GetObject3dRenderer()->Begin();
  }
}

void StageSelectScene::Draw2D() {
  // ここから下で2DオブジェクトのDrawを呼ぶ
  Engine::UIManager::GetInstance()->Draw();
  briefing_->Draw();
  returnSequence_->Draw();
}

void StageSelectScene::DrawEditorUI() {
#ifdef USE_IMGUI
  ImGui::Begin("Stage Select Base");
  ImGui::DragFloat3("Camera Pos", &config_.cameraPos.x, 0.05f);
  ImGui::DragFloat3("Camera Rot", &config_.cameraRot.x, 0.005f);
  ImGui::DragFloat3("Dragon Pos", &config_.dragonPos.x, 0.05f);
  ImGui::DragFloat3("Dragon Rot", &config_.dragonRot.x, 0.01f);
  ImGui::DragFloat("Dragon Scale", &config_.dragonScale, 0.01f);
  ImGui::DragFloat4("Idle Wing", &config_.idleWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("Crouch Wing", &config_.crouchWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::DragFloat4("Leap Wing", &config_.leapWing.strength, 0.01f, -1.0f, 4.0f);
  ImGui::SliderFloat("Leap Wing Pose", &config_.leapWing.pose, 0.0f, 1.0f);
  ImGui::SliderFloat("Leap Wing Hover", &config_.leapWing.hover, 0.0f, 1.0f);
  ImGui::DragFloat3("Ground Pos", &config_.groundPos.x, 0.1f);
  ImGui::DragFloat3("Ground Scale", &config_.groundScale.x, 0.1f);

  ImGui::SeparatorText("Launch");
  if (ImGui::Button("Reset Launch")) {
    isLaunching_ = false;
    Engine::UIManager::GetInstance()->SetGlobalAlpha(1.0f);
  }
  ImGui::Text("Time %.2f", launchTimer_);
  ImGui::DragFloat("Menu Fade Sec", &config_.menuFadeSec, 0.01f, 0.01f, 2.0f);
  ImGui::DragFloat("Crouch Sec", &config_.crouchSec, 0.01f, 0.01f, 2.0f);
  ImGui::DragFloat("Crouch Hold Sec", &config_.crouchHoldSec, 0.01f, 0.0f, 2.0f);
  ImGui::DragFloat("Crouch Depth", &config_.crouchDepth, 0.01f);
  ImGui::SliderFloat("Crouch Lie", &config_.crouchLie, 0.0f, 1.0f);
  ImGui::SliderFloat("Crouch Gesture", &config_.crouchGesture, 0.0f, 1.0f);
  ImGui::DragFloat("Crouch Release Sec", &config_.crouchReleaseSec, 0.01f, 0.01f, 1.0f);
  ImGui::DragFloat("Retry Pull Back", &config_.retryPullBack, 0.05f, 0.0f, 20.0f);
  ImGui::DragFloat("Retry Raise", &config_.retryRaise, 0.05f, -2.0f, 5.0f);
  ImGui::DragFloat("Crouch Pitch", &config_.crouchPitch, 0.01f);
  ImGui::DragFloat("Dolly Distance", &config_.dollyDistance, 0.05f);
  ImGui::DragFloat("Flight Sec", &config_.flightSec, 0.05f, 0.1f, 5.0f);
  ImGui::DragFloat("Leap Speed", &config_.leapSpeed, 0.1f);
  ImGui::DragFloat("Cruise Speed", &config_.cruiseSpeed, 0.1f);
  ImGui::DragFloat("Leap Decay Sec", &config_.leapDecaySec, 0.01f, 0.01f, 1.0f);
  ImGui::DragFloat("Forward Ratio", &config_.forwardRatio, 0.01f);
  ImGui::SliderFloat("Flight Pitch", &config_.flightPitch, -1.5f, 0.0f);
  ImGui::DragFloat("Pitch Up Sec", &config_.pitchUpSec, 0.01f, 0.01f, 2.0f);
  ImGui::SliderFloat("Crane Follow", &config_.craneFollow, 0.0f, 1.0f);
  ImGui::DragFloat("Camera Turn Sec", &config_.cameraTurnSec, 0.01f, 0.01f, 2.0f);
  ImGui::DragFloat("Look Below Dragon", &config_.lookBelowDragon, 0.05f);
  ImGui::DragFloat("Leap Shake", &config_.leapShake, 0.01f);
  ImGui::DragFloat("Leap Shake Sec", &config_.leapShakeSec, 0.01f, 0.01f, 2.0f);
  ImGui::DragFloat("Cloud Fade Sec", &config_.cloudFadeSec, 0.05f, 0.1f, 3.0f);

  ImGui::SeparatorText("Game Over Return");
  if (ImGui::Button("Replay Return") && !isLaunching_) {
    const float kPreviewProgress = 0.62f;
    gloom_ = 1.0f;
    returnSequence_->Start(config_.dragonPos, config_.dragonRot, config_.cameraPos, config_.cameraRot,
                           kPreviewProgress);
    Engine::UIManager::GetInstance()->SetGlobalAlpha(0.0f);
  }
  ImGui::SliderFloat("Gloom", &gloom_, 0.0f, 1.0f);
  ImGui::ColorEdit3("Gloom Zenith", &config_.gloomZenithColor.x);
  ImGui::ColorEdit3("Gloom Horizon", &config_.gloomHorizonColor.x);
  ImGui::DragFloat("Gloom Sun Intensity", &config_.gloomSunIntensity, 0.01f, 0.0f,
                   2.0f);
  ImGui::DragFloat("Gloom Cloud Amount", &config_.gloomCloudAmount, 0.01f, 0.0f,
                   1.0f);
  ImGui::DragFloat("Gloom Light Intensity", &config_.gloomLightIntensity, 0.01f,
                   0.0f, 2.0f);
  returnSequence_->DrawImGui();
  if (ImGui::CollapsingHeader("Return Sky And Light")) {
    returnSky_->DrawImGui();
  }
  if (ImGui::CollapsingHeader("Dragon Wing Config")) {
    dragonModel_->GetWingAnimator().DrawImGui();
  }
  if (ImGui::CollapsingHeader("Stage Select Config")) {
    DrawConfigImGui(kStageSelectConfigPath, config_);
  }
  if (ImGui::CollapsingHeader("Briefing Config")) {
    StageBriefing::DrawConfigImGui();
  }
  ImGui::End();
#endif
}
