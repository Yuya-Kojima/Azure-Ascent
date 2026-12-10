#include "DebugScene.h"
#include "Core/GameTime.h"
#include "Core/WindowSystem.h"
#include "Actor/Enemy.h"
#include "Actor/Player.h"
#include "Camera/GameCamera.h"
#include "Camera/RailCamera.h"
#include "Collision/CollisionManager.h"
#include "Debug/ImGuiManager.h"
#include "Debug/Logger.h"
#include "Framework/ActorManager.h"
#include "Input/Input.h"
#include "Model/Model.h"
#include "Model/ModelManager.h"
#include "Particle/Particle.h"
#include "Particle/ParticleManager.h"
#include "Render/Light/LightManager.h"
#include "Render/Primitive/Sphere.h"
#include "Renderer/Object3dRenderer.h"
#include "Renderer/PostProcess.h"
#include "Renderer/SpriteRenderer.h"
#include "Scene/SceneManager.h"
#include "Texture/TextureManager.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <numbers>
#include <imgui.h>

namespace {
// ディゾルブの模様の画像（resources/ の中の名前）。ImGui の選択肢もこの並び
constexpr std::array<const char *, 2> kNoiseTextures = {"noise0.png", "noise1.png"};
// 最初に読み込むモデル
constexpr std::array<const char *, 3> kPreloadModels = {"terrain.obj", "suzanne.obj",
                                                         "AnimatedCube.gltf"};

// スプライト
constexpr Engine::Vector4 kWaveTextColor = {0.02f, 0.05f, 0.3f, 1.0f}; // 波打ち文字の色（シェーダーが暗い文字として扱う暗い青）
constexpr float kSpriteSpacingX = 200.0f;                       // 並べるスプライトの横の間隔（px）
constexpr Engine::Vector2 kSpriteSize = {150.0f, 150.0f};               // 並べるスプライトの大きさ（px）
constexpr Engine::Vector2 kSingleSpritePosition = {100.0f, 100.0f};     // 1 枚だけのスプライトの位置（px）
constexpr Engine::Vector2 kWaveTextScale = {1.5f, 1.5f};                // 波打ち文字の拡大率

// 波打ちエフェクト
constexpr int kUIEffectWave = 1;        // UIEffect.PS.hlsl の effectType（1 = 波打ち）
constexpr float kWaveLoopSec = 2.0f;    // 波の時間を 0 に戻す間隔（秒）
constexpr float kWaveSplitY = 0.2f;     // 波打たせる範囲の境目（UV の Y）
constexpr float kWaveAmplitude = 0.05f; // 揺れ幅（UV）
constexpr float kWaveFrequency = 20.0f; // 波の細かさ
constexpr float kWaveSpeed = 1.0f;      // 波の流れる速さ

// カメラ
constexpr Engine::Vector3 kCameraRotate = {0.3f, 0.0f, 0.0f};    // 最初のカメラの向き（ラジアン）
constexpr Engine::Vector3 kCameraPosition = {0.0f, 4.0f, -10.0f}; // 最初のカメラの位置
// レールカメラが通る点
constexpr std::array<Engine::Vector3, 6> kRailWaypoints = {{{0.0f, 4.0f, -10.0f},
                                                    {0.0f, 4.0f, 10.0f},
                                                    {15.0f, 4.0f, 20.0f},
                                                    {0.0f, 10.0f, 40.0f},
                                                    {-15.0f, 4.0f, 60.0f},
                                                    {0.0f, 4.0f, 80.0f}}};
constexpr float kRailSpeed = 0.5f; // 1 秒間に進むセグメントの数

// 3D オブジェクト
constexpr Engine::Vector4 kPlayerColor = {0.0f, 0.5f, 1.0f, 1.0f}; // 自機の色（青）
constexpr int kTargetCount = 5;                              // テスト用の的の数
constexpr float kTargetStartX = -10.0f;                      // 左端の的の X
constexpr float kTargetSpacingX = 5.0f;                      // 的の横の間隔
constexpr float kTargetBaseY = 4.0f;                         // 的の高さ
constexpr float kTargetStepY = 2.0f;                         // 奇数番目の的を上げる高さ
constexpr float kTargetZ = 35.0f;                            // 的の奥行き
constexpr Engine::Vector4 kTargetColor = {1.0f, 1.0f, 0.0f, 1.0f};   // 的の色（黄）
constexpr Engine::Vector3 kAnimatedCubePosition = {-3.0f, 1.0f, 0.0f}; // アニメーションする箱の位置
constexpr uint32_t kJointSphereDivide = 16;                  // 関節の印の球の分割数
constexpr float kJointSphereRadius = 0.02f;                  // 関節の印の球の半径
constexpr Engine::Vector4 kTipMarkerColor = {1.0f, 0.2f, 0.2f, 1.0f}; // 翼端の印の色
constexpr Engine::Vector4 kJointColor = {1.0f, 0.0f, 0.0f, 1.0f};     // 関節の印の色（赤）
constexpr float kSkyboxScale = 100.0f;                        // 天球の大きさ

// 粒のエミッターの設定（ParticleEmitter のコンストラクタの引数）
struct EmitterSettings {
  Engine::Vector3 center;    // 出す範囲の中心
  Engine::Vector3 halfSize;  // 出す範囲の半分の大きさ
  int count;         // 一度に出す数
  float frequency;   // 出す間隔（秒）
  Engine::Vector3 baseVel;   // 基本の速度
  Engine::Vector3 velRandom; // 速度のばらつき
  float lifeMin;     // 寿命の最小（秒）
  float lifeMax;     // 寿命の最大（秒）
};
std::unique_ptr<Engine::ParticleEmitter> MakeEmitter(Engine::IParticleEmitter *target, const EmitterSettings &s) {
  return std::make_unique<Engine::ParticleEmitter>(target, s.center, s.halfSize, s.count, s.frequency,
                                           s.baseVel, s.velRandom, s.lifeMin, s.lifeMax);
}
constexpr float kNeverExpireSec = 99999.0f; // 出しっぱなしにする粒の寿命と間隔（秒）
// 中心から XY 方向にランダムな速度で出す
constexpr EmitterSettings kTestEmitter = {
    {0.0f, 0.0f, 5.0f}, {0.2f, 0.2f, 0.2f}, 3, 1.0f, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 1.6f, 2.1f};
// 噴水のように下から吹き上げる
constexpr EmitterSettings kFountainEmitter = {
    {1.0f, 0.0f, 2.0f}, {0.2f, 0.0f, 0.2f}, 8, 1.0f, {0.0f, 6.0f, 0.0f}, {1.5f, 1.0f, 1.5f}, 0.6f, 1.1f};
// 輪がその場に広がる
constexpr EmitterSettings kHitRingEmitter = {
    {0.0f, 2.0f, 0.0f}, {}, 8, 3.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 0.55f};
// 円柱を 1 つ出しっぱなしにする
constexpr EmitterSettings kCylinderEmitter = {
    {0.0f, 0.0f, 0.0f}, {}, 1, kNeverExpireSec, {0, 0, 0}, {0, 0, 0}, kNeverExpireSec, kNeverExpireSec};
// 板がその場に出る
constexpr EmitterSettings kPlaneHitEmitter = {
    {-2.0f, 2.0f, 0.0f}, {}, 3, 1.5f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.5f, 1.0f};
constexpr uint32_t kHitRingDivide = 64;          // 輪の分割数
constexpr float kHitRingOuterRadius = 1.0f;      // 輪の外側の半径
constexpr float kHitRingInnerRadius = 0.2f;      // 輪の内側の半径
constexpr Engine::Vector3 kHitRingBaseScale = {0.05f, 1.0f, 1.0f};
constexpr Engine::Vector3 kHitRingRotateRandom = {0.0f, 0.0f, 2.0f}; // 回転のばらつき（ラジアン）
constexpr uint32_t kCylinderDivide = 32;         // 円柱の分割数
constexpr float kCylinderTopRadius = 1.0f;       // 円柱の上の半径
constexpr float kCylinderBottomRadius = 1.0f;    // 円柱の下の半径
constexpr float kCylinderHeight = 3.0f;          // 円柱の高さ
constexpr Engine::Vector3 kPlaneHitBaseScale = {2.0f, 2.0f, 1.0f};
constexpr Engine::Vector3 kPlaneHitRotateRandom = {0.0f, 0.0f, Engine::kPi}; // 回転のばらつき（ラジアン）

// 毎フレームの変化
constexpr float kDissolveStepPerFrame = 0.015f;     // ディゾルブの閾値を 1 フレームで進める量
constexpr float kHologramScrollPerFrame = 0.005f;   // ホログラムのノイズを縦に流す量（UV/フレーム）
constexpr float kNoiseScrollPerFrame = 0.001f;      // ディゾルブのノイズを流す量（UV/フレーム）
constexpr float kCylinderUvScrollPerFrame = 0.0005f; // 円柱の模様を流す量（UV/フレーム）
constexpr float kCylinderHuePerFrame = 0.001f;      // 円柱の色相を進める量（色相の一周を 1 とする）
constexpr int kHueSectorCount = 6;                  // 色相環を分ける区間の数（赤→黄→緑→水→青→紫）

// ホログラム
constexpr float kHologramThreshold = 0.5f;                       // 半分だけ表示する閾値
constexpr float kHologramEdgeRange = 0.1f;                       // 縁の太さ
constexpr Engine::Vector4 kHologramEdgeColor = {0.0f, 1.0f, 1.0f, 1.0f}; // 縁の色（シアン）

constexpr int kBoxCornerCount = 8;      // 箱の角の数
constexpr float kSpotReachPerHeight = 2.0f; // スポットライトの届く距離を上げた高さの何倍にするか（真下の床まで届く長さ）
} // namespace

void DebugScene::Initialize(Engine::EngineBase *engine) {

  Engine::BaseScene::Initialize(engine);
  engine_ = engine;

  // マネージャーを初期化して、テスト用のプレイヤーを1人放り込む
  Engine::ActorManager::GetInstance()->Initialize();

  // PostProcess用テクスチャ
  for (size_t i = 0; i < kNoiseTextures.size(); ++i) {
    const std::string path = std::string("resources/") + kNoiseTextures[i];
    Engine::TextureManager::GetInstance()->LoadTexture(path);
    noiseTextureIndices_[i] = Engine::TextureManager::GetInstance()->GetSrvIndex(path);
  }

  //===========================
  // テクスチャファイルの読み込み
  //===========================

  // テクスチャの読み込み
  // TextureManager::GetInstance()->LoadTexture("resources/uvChecker.png");

  // TextureManager::GetInstance()->LoadTexture("resources/monsterball.png");

  //===========================
  // オーディオファイルの読み込み
  //===========================

  auto *sm = Engine::SoundManager::GetInstance();

  // Audioファイルを登録
  static constexpr std::array<Engine::SoundManager::SoundAsset, 2> kSounds = {{
      {"mokugyo", "resources/mokugyo.wav"},
      {"se", "resources/fanfare.wav"},
  }};
  sm->Load(kSounds);

  // bgm再生
  sm->PlayBGM("mokugyo");

  //===========================
  // スプライト関係の初期化
  //===========================

  // スプライトの生成と初期化
  for (int i = 0; i < kSpriteCount_; ++i) {
    auto sprite = std::make_unique<Engine::Sprite>();

    if (i == 0) {
      sprite->Initialize(engine_->GetSpriteRenderer(),
                         "resources/white1x1.png");
      // シェーダーで暗い文字として判定・加算されるように、マテリアルカラーを暗いブルーに設定
      sprite->SetColor(kWaveTextColor);
    } else if (i % 2 == 1) {
      sprite->Initialize(engine_->GetSpriteRenderer(),
                         "resources/white1x1.png");
    } else {
      sprite->Initialize(engine_->GetSpriteRenderer(),
                         "resources/monsterBall.png");
    }
    sprites_.push_back(std::move(sprite));
  }

  sprite_ = std::make_unique<Engine::Sprite>();
  sprite_->Initialize(engine_->GetSpriteRenderer(), "resources/white1x1.png");

  for (uint32_t i = 0; i < kSpriteCount_; ++i) {
    spritePositions_[i] = {i * kSpriteSpacingX, 0.0f};
    spriteSizes_[i] = kSpriteSize;
  }

  // スプライトのTransform
  spritePosition_ = kSingleSpritePosition;

  spriteRotation_ = 0.0f;

  spriteColor_ = {1.0f, 1.0f, 1.0f, 1.0f};

  spriteSize_ = {Engine::WindowSystem::kClientCenterX, Engine::WindowSystem::kClientCenterY};

  spriteAnchorPoint_ = {0.0f, 0.0f};

  sprite_->SetPosition(spritePosition_);
  sprite_->SetRotation(spriteRotation_);
  sprite_->SetColor(spriteColor_);
  sprite_->SetSize(spriteSize_);
  sprite_->SetAnchorPoint(spriteAnchorPoint_);
  sprite_->SetIsFlipX(isFlipX_);
  sprite_->SetIsFlipY(isFlipY_);

  // UVTransform用
  uvTransformSprite_ = {
      {1.0f, 1.0f, 1.0f},
      {0.0f, 0.0f, 0.0f},
      {0.0f, 0.0f, 0.0f},
  };

  //===========================
  // 3Dオブジェクト関係の初期化
  //===========================

  // カメラの生成と初期化
  camera_ = std::make_unique<Engine::GameCamera>();
  camera_->SetRotate(kCameraRotate);
  camera_->SetTranslate(kCameraPosition);

  // レールカメラの初期化
  waypoints_.assign(kRailWaypoints.begin(), kRailWaypoints.end());
  railCamera_ = std::make_unique<RailCamera>();
  railCamera_->Initialize(waypoints_);
  railCamera_->SetSpeed(kRailSpeed);

  // デフォルトカメラをレールカメラに設定
  engine_->GetObject3dRenderer()->SetDefaultCamera(railCamera_.get());

  // === Playerの初期化をここへ移動（railCamera_が生成された後に行う） ===
  // 自機用のモデルをロードしておく
  Engine::ModelManager::GetInstance()->LoadModel("suzanne.obj");

  auto player = std::make_unique<Player>(railCamera_.get());
  player->SetSpriteRenderer(engine_->GetSpriteRenderer());
  player->SetObject3dRenderer(engine_->GetObject3dRenderer()); // 追加
  player->SetInput(engine_->GetInputManager());                // Inputを渡す

  auto playerModel = std::make_unique<Engine::Object3d>();
  playerModel->Initialize(engine_->GetObject3dRenderer());
  playerModel->SetModel("suzanne.obj"); // 仮の自機モデル
  playerModel->SetColor(kPlayerColor);
  player->SetModel(std::move(playerModel));

  playerPtr_ = player.get(); // ポインタを控えておく
  Engine::ActorManager::GetInstance()->AddActor(std::move(player));

  cameraTransform_ = {
      {1.0f, 1.0f, 1.0f},
      kCameraRotate,
      kCameraPosition,
  };

  // デバッグカメラ
  debugCamera_ = std::make_unique<Engine::DebugCamera>();
  debugCamera_->Initialize(kCameraPosition);

  // モデルの読み込み
  for (const char *model : kPreloadModels) {
    Engine::ModelManager::GetInstance()->LoadModel(model);
  }

  // 【テスト用】Enemyの配置
  // auto testEnemy = std::make_unique<Enemy>();
  // testEnemy->GetTransform().translate = {0.0f, 0.0f, 5.0f};
  // auto enemyModel = std::make_unique<Object3d>();
  // enemyModel->Initialize(engine_->GetObject3dRenderer());
  // enemyModel->SetModel("suzanne.obj");
  // testEnemy->SetModel(std::move(enemyModel));
  // ActorManager::GetInstance()->AddActor(std::move(testEnemy));

  // オブジェクトの生成と初期化
  object3d_ = std::make_unique<Engine::Object3d>();
  object3d_->Initialize(engine_->GetObject3dRenderer());
  object3d_->SetModel("terrain.obj");

  // 複数のテスト用敵（スザンヌ）を扇状に配置する
  for (int i = 0; i < kTargetCount; ++i) {
    auto target = std::make_unique<Engine::Object3d>();
    target->Initialize(engine_->GetObject3dRenderer());
    target->SetModel("suzanne.obj");

    // X座標をずらして横に並べ、Y座標で少し高低差をつける
    float posX = kTargetStartX + (i * kTargetSpacingX);
    float posY = kTargetBaseY + (i % 2) * kTargetStepY;
    target->SetTranslation({posX, posY, kTargetZ});
    target->SetColor(kTargetColor);

    testTargets_.push_back(std::move(target));
  }

  // 前線で消える本物の箱（エンジン組み込みの一辺 1 の箱）
  motionTestBoxModel_ = std::make_unique<Engine::Object3d>();
  motionTestBoxModel_->Initialize(engine_->GetObject3dRenderer());
  motionTestBoxModel_->SetModel("__builtin_box");
  motionTestBoxModel_->SetColor(kMotionTestBoxColor_);
  motionTestBoxModel_->SetSpecularScale(0.0f);

  // ライトの格子を確かめる平らな床（エンジン組み込みの一辺 1 の箱を薄く広げる）
  lightGridFloor_ = std::make_unique<Engine::Object3d>();
  lightGridFloor_->Initialize(engine_->GetObject3dRenderer());
  lightGridFloor_->SetModel("__builtin_box");
  lightGridFloor_->SetScale(kLightGridFloorSize_);
  lightGridFloor_->SetColor(kLightGridFloorColor_);
  lightGridFloor_->SetSpecularScale(0.0f);

  animatedCube_ = std::make_unique<Engine::Object3d>();
  animatedCube_->Initialize(engine_->GetObject3dRenderer());
  animatedCube_->SetModel("AnimatedCube.gltf");
  animation_ = Engine::LoadAnimationFile("resources/AnimatedCube", "AnimatedCube.gltf");
  animatedCube_->PlayAnimation(animation_);
  animatedCube_->SetTranslation(kAnimatedCubePosition);

  // 自機ドラゴンの見比べ用
  Engine::ModelManager::GetInstance()->LoadModel("player_dragon.obj");
  dragonObj_ = std::make_unique<Engine::Object3d>();
  dragonObj_->Initialize(engine_->GetObject3dRenderer());
  dragonObj_->SetModel("player_dragon.obj");
  dragonSkinned_ = std::make_unique<Engine::SkinnedObject>();
  dragonSkinned_->Initialize(engine_->GetObject3dRenderer(),
                             engine_->GetSrvManager(),
                             "resources/player_dragon", "player_dragon.gltf");
  dragonTestJoint_ =
      dragonSkinned_->FindJoint("Wing_L_Root").value_or(dragonTestJoint_);
  const Engine::Animation dragonGlidePose = Engine::LoadAnimationFile(
      "resources/player_dragon", "player_dragon_glide_pose.gltf");
  const Engine::Animation dragonHoverPose = Engine::LoadAnimationFile(
      "resources/player_dragon", "player_dragon_hover_pose.gltf");
  dragonWing_.Initialize(dragonSkinned_.get(), &dragonGlidePose,
                         &dragonHoverPose);
  dragonWing_.SetStateImmediate(dragonWingState_);

  // ==========================
  // スケルトンのデバッグ描画用初期化
  // ==========================
  sneakWalk_ = std::make_unique<Engine::SkinnedObject>();
  sneakWalk_->Initialize(engine_->GetObject3dRenderer(),
                         engine_->GetSrvManager(), "resources/human",
                         "sneakWalk.gltf");

  Engine::Sphere sphere;
  sphere.Build(kJointSphereDivide, kJointSphereRadius);

  std::vector<Engine::Model::VertexData> sphereVertices;
  for (const auto &v : sphere.GetVertices()) {
    sphereVertices.push_back({v.position, v.texcoord, v.normal});
  }

  sphereModel_ = std::make_unique<Engine::Model>();
  sphereModel_->InitializeFromVertices(
      Engine::ModelManager::GetInstance()->GetModelRenderer(), sphereVertices);

  // 翼端の関節の位置に置く印
  dragonTipMarker_ = std::make_unique<Engine::Object3d>();
  dragonTipMarker_->Initialize(engine_->GetObject3dRenderer());
  dragonTipMarker_->SetModel(sphereModel_.get());
  dragonTipMarker_->SetColor(kTipMarkerColor);
  dragonTipJoint_ =
      dragonSkinned_->FindJoint("Wing_L_Finger3_2").value_or(dragonTipJoint_);

  jointObjects_.clear();
  for (size_t i = 0; i < sneakWalk_->GetSkeleton().joints.size(); ++i) {
    auto jointObj = std::make_unique<Engine::Object3d>();
    jointObj->Initialize(engine_->GetObject3dRenderer());
    jointObj->SetModel(sphereModel_.get());
    jointObj->SetColor(kJointColor);
    jointObjects_.push_back(std::move(jointObj));
  }

  //===========================
  // SkyBox
  //===========================
  Engine::TextureManager::GetInstance()->LoadTexture("resources/Skybox/Skybox.dds");

  skybox_ = std::make_unique<Engine::Skybox>();
  skybox_->Initialize(engine_->GetSkyboxRenderer());
  skybox_->SetTexture("resources/Skybox/Skybox.dds");
  skybox_->SetCamera(camera_.get());
  skybox_->SetScale({kSkyboxScale, kSkyboxScale, kSkyboxScale});

  //===========================
  // パーティクル関係の初期化
  //===========================

  // グループ（実体）の作成と初期化
  testParticleGroup_ = std::make_unique<Engine::BillboardParticleEmitter>();
  testParticleGroup_->Initialize("resources/circle.png");

  clearParticleGroup_ = std::make_unique<Engine::BillboardParticleEmitter>();
  clearParticleGroup_->Initialize("resources/uvChecker.png");

  hitParticleGroup_ = std::make_unique<Engine::MeshParticleEmitter>();
  hitParticleGroup_->InitializeAsRing("resources/white1x1.png", kHitRingDivide,
                                      kHitRingOuterRadius, kHitRingInnerRadius);

  cylinderParticleGroup_ = std::make_unique<Engine::MeshParticleEmitter>();
  cylinderParticleGroup_->InitializeAsCylinder("resources/gradationLine.png",
                                               kCylinderDivide, kCylinderTopRadius,
                                               kCylinderBottomRadius, kCylinderHeight);

  planeHitParticleGroup_ = std::make_unique<Engine::MeshParticleEmitter>();
  planeHitParticleGroup_->InitializeAsPlane("resources/uvChecker.png");

  motionTestGroup_ = std::make_unique<Engine::BillboardParticleEmitter>();
  motionTestGroup_->Initialize("resources/white1x1.png", kMotionTestMaxParticles_);
  motionTestGroup_->SetBlendMode(Engine::IParticleEmitter::BlendMode::Alpha);

  particleEmitter_ = MakeEmitter(testParticleGroup_.get(), kTestEmitter);
  clearParticleEmitter_ = MakeEmitter(clearParticleGroup_.get(), kFountainEmitter);

  hitParticleEmitter_ = MakeEmitter(hitParticleGroup_.get(), kHitRingEmitter);
  hitParticleEmitter_->SetBaseScale(kHitRingBaseScale);
  hitParticleEmitter_->SetRotateRandom(kHitRingRotateRandom);

  cylinderEmitter_ = MakeEmitter(cylinderParticleGroup_.get(), kCylinderEmitter);
  cylinderEmitter_->SetBaseScale(Engine::Vector3{1.0f, 1.0f, 1.0f});
  cylinderEmitter_->Emit();

  planeHitParticleEmitter_ = MakeEmitter(planeHitParticleGroup_.get(), kPlaneHitEmitter);
  planeHitParticleEmitter_->SetBaseScale(kPlaneHitBaseScale);
  planeHitParticleEmitter_->SetRotateRandom(kPlaneHitRotateRandom);

  //===========================
  // レベルデータの読み込みと配置
  //===========================
  levelData_ = std::make_unique<Engine::LevelData>();

  // Blenderから出力した testScene.json が存在するか確認してから読み込む
  std::ifstream levelFile("resources/testScene.json");
  if (levelFile.is_open()) {
    levelFile.close();
    levelData_->LoadFile("resources/testScene.json");

    // ツリー構造を再帰的に生成
    for (auto &objectData : levelData_->objects) {
      CreateObjectsRecursive(objectData, nullptr);
    }

    // プレイヤー配置データからプレイヤーを配置
    if (!levelData_->players.empty()) {
      auto &playerData = levelData_->players[0];
      if (sneakWalk_) {
        sneakWalk_->GetObject3d()->SetTranslation(playerData.translation);
        sneakWalk_->GetObject3d()->SetRotation(playerData.rotation);
      }
    }

    // レベルデータから敵を生成、配置
    for (auto &enemyData : levelData_->enemies) {
      // 敵キャラの生成
      auto enemy = std::make_unique<Engine::Object3d>();
      enemy->Initialize(engine_->GetObject3dRenderer());

      // fileNameがあれば読み込んでセット、なければダミーとしてsuzanne.objをセット
      if (!enemyData.fileName.empty()) {
        Engine::ModelManager::GetInstance()->LoadModel(enemyData.fileName);
        enemy->SetModel(enemyData.fileName);
      } else {
        enemy->SetModel("suzanne.obj");
      }

      // 敵キャラの初期化
      enemy->SetTranslation(enemyData.translation);
      enemy->SetRotation(enemyData.rotation);

      // 敵リストに追加
      enemies_.push_back(std::move(enemy));
    }
  }
}

void DebugScene::CreateObjectsRecursive(const Engine::LevelData::ObjectData &objectData,
                                        Engine::Object3d *parent) {
  Engine::Object3d *newObject = nullptr;

  // ファイル名（モデル名）が設定されていればモデルをロード
  if (!objectData.fileName.empty()) {
    Engine::ModelManager::GetInstance()->LoadModel(objectData.fileName);
    auto obj = std::make_unique<Engine::Object3d>();
    obj->Initialize(engine_->GetObject3dRenderer());
    obj->SetModel(objectData.fileName);

    // トランスフォームの設定
    obj->SetTranslation(objectData.translation);
    obj->SetRotation(objectData.rotation);
    obj->SetScale(objectData.scaling);

    // 親子関係の設定
    if (parent) {
      obj->SetParent(parent);
    }

    newObject = obj.get();
    levelObjects_.push_back(std::move(obj));
  } else {
    // モデルがない場合でもダミーのトランスフォームノード（親）として機能させるために生成
    auto obj = std::make_unique<Engine::Object3d>();
    obj->Initialize(engine_->GetObject3dRenderer());
    obj->SetTranslation(objectData.translation);
    obj->SetRotation(objectData.rotation);
    obj->SetScale(objectData.scaling);

    if (parent) {
      obj->SetParent(parent);
    }

    newObject = obj.get();
    levelObjects_.push_back(std::move(obj));
  }

  // 子オブジェクトの再帰生成
  for (const auto &childData : objectData.children) {
    CreateObjectsRecursive(childData, newObject);
  }
}

void DebugScene::Finalize() {
  testParticleGroup_->ClearParticles();
  clearParticleGroup_->ClearParticles();
  hitParticleGroup_->ClearParticles();
  cylinderParticleGroup_->ClearParticles();
  planeHitParticleGroup_->ClearParticles();
  motionTestGroup_->ClearParticles();

  auto *sm = Engine::SoundManager::GetInstance();
  sm->StopBGM();
  sm->StopAllSE();

  // ゲームシーンだけで使う運用ならここで解放してOK
  sm->Unload("mokugyo");
  sm->Unload("se");
}

void DebugScene::Update() {

  // 毎フレームマネージャーに号令をかけさせる
  Engine::ActorManager::GetInstance()->Update();

  // 当たり判定の全チェック
  Engine::CollisionManager::GetInstance()->Update();

  // input取得
  auto *input = engine_->GetInputManager();

  // Sound更新
  Engine::SoundManager::GetInstance()->Update();

  //==============================
  // ゲームシーンに移行
  //==============================

  // フェードはデフォで 0.35秒 & 黒色
  if (engine_->GetInputManager()->IsKeyTrigger(Engine::KeyCode::Enter)) {
    // SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
  }

  if (input->IsPadTrigger(Engine::PadButton::A)) {
    // SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
  }

  // フェードにかかる時間とフェードタイプと色とイージングを指定できる
  if (engine_->GetInputManager()->IsKeyTrigger(Engine::KeyCode::C)) {

    // 0.5秒
    // WipeLeft(左から右へ塗りつぶし)
    // 白色フェード
    // EaseOut
    //   SceneManager::GetInstance()->SetNextTransitionFade(
    //      0.5f, Fade::FadeType::WipeLeft, Vector4{1.0f, 1.0f, 1.0f, 1.0f});

    // SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
  }

  // テクスチャ差し替え
  if (engine_->GetInputManager()->IsTriggerKey(DIK_SPACE)) {
    sprites_[0]->ChangeTexture("resources/uvChecker.png");

    sprites_[1]->SetColor({0.0f, 0.0f, 0.0f, 1.0f});
  }

  // デバッグカメラ切り替え

#ifdef USE_IMGUI

  if (engine_->GetInputManager()->IsTriggerKey(DIK_P)) {
    if (useDebugCamera_) {
      useDebugCamera_ = false;
    } else {
      useDebugCamera_ = true;
    }
  }

#endif // USE_IMGUI

  auto *sm = Engine::SoundManager::GetInstance();

  // BGMを停止
  if (engine_->GetInputManager()->IsTriggerKey(DIK_B)) {
    sm->StopBGM();
  }

  // VキーでSE(重複可能）
  if (engine_->GetInputManager()->IsTriggerKey(DIK_V)) {
    Engine::SoundManager::GetInstance()->PlaySE("se");
  }

  // Bキーで重複不可のSE
  if (engine_->GetInputManager()->IsKeyTrigger(Engine::KeyCode::B)) {
    Engine::SoundManager::GetInstance()->PlaySE_Once("se");
  }

  //=======================
  // ディゾルブアニメーション
  //=======================
  if (engine_->GetInputManager()->IsTriggerKey(DIK_1)) {
    suzanneEnableDissolve_ = true;
    suzanneDissolveThreshold_ = 0.0f; // 0から開始
    isPlayingSuzanneDissolve_ = true;
  }

  if (isPlayingSuzanneDissolve_) {
    // フレームごとに閾値を増加
    suzanneDissolveThreshold_ += kDissolveStepPerFrame;

    if (suzanneDissolveThreshold_ >= 1.0f) {
      suzanneDissolveThreshold_ = 1.0f;
      isPlayingSuzanneDissolve_ = false; // アニメーション終了
    }
  }

  // 常時ノイズをゆっくりスクロールさせる
  if (suzanneEnableDissolve_) {
    if (isHologramMode_) {
      // ホログラムモード時は縦方向のみ少し速く流す（スキャンライン風）
      suzanneMaskTransform_.y += kHologramScrollPerFrame;
    } else {
      suzanneMaskTransform_.x += kNoiseScrollPerFrame;
      suzanneMaskTransform_.y += kNoiseScrollPerFrame;
    }
  }

  //=======================
  // スプライトの更新
  //=======================

  // スプライトの情報を呼び出す
  spritePosition_ = sprite_->GetPosition();
  spriteRotation_ = sprite_->GetRotation();
  spriteColor_ = sprite_->GetColor();
  spriteSize_ = sprite_->GetSize();
  spriteAnchorPoint_ = sprite_->GetAnchorPoint();

  // スプライトに設定
  sprite_->SetPosition(spritePosition_);
  sprite_->SetRotation(spriteRotation_);
  sprite_->SetColor(spriteColor_);
  sprite_->SetSize(spriteSize_);
  sprite_->SetAnchorPoint(spriteAnchorPoint_);
  sprite_->SetIsFlipX(isFlipX_);
  sprite_->SetIsFlipY(isFlipY_);

  for (uint32_t i = 0; i < kSpriteCount_; ++i) {
    // spritePositions[i].x++;
    sprites_[i]->SetPosition(spritePositions_[i]);
    sprites_[i]->SetSize(spriteSizes_[i]);
  }

  sprites_[0]->SetScale(kWaveTextScale);

  sprite_->Update(uvTransformSprite_);

  for (uint32_t i = 0; i < kSpriteCount_; ++i) {
    sprites_[i]->Update(uvTransformSprite_);
  }

  //=======================
  // 3Dオブジェクトの更新
  //=======================

  object3d_->Update();

  // 平らな床は、ライトの格子の真下（上の面が高さ 0）に置く
  lightGridFloor_->SetTranslation({lightGridCenter_.x,
                                   -kLightGridFloorSize_.y * 0.5f,
                                   lightGridCenter_.z});
  lightGridFloor_->Update();

  for (auto &target : testTargets_) {
    target->Update();
  }

  animatedCube_->Update();

  // 本物の箱を試しの箱に合わせ、前線の半径より近い所を消す
  motionTestBoxModel_->SetTranslation(motionTestBoxCenter_);
  motionTestBoxModel_->SetRotation(motionTestBoxRotate_);
  motionTestBoxModel_->SetScale(motionTestBoxHalfSize_ * 2.0f);
  if (motionTestFrontRadius_ > 0.0f) {
    motionTestBoxModel_->SetDissolveSphere(motionTestBandCenter_, motionTestFrontRadius_,
                                           motionTestDissolveNoise_);
    motionTestBoxModel_->SetDissolveEdgeRange(motionTestDissolveEdge_);
    motionTestBoxModel_->SetDissolveEdgeColor(motionTestDissolveEdgeColor_);
  } else {
    motionTestBoxModel_->SetEnableDissolve(false);
  }
  motionTestBoxModel_->Update();

  // 自機ドラゴンの見比べ：中心から左右へ半分ずつずらして並べる
  const float dragonHalfSpacing = dragonCompareSpacing_ * 0.5f;
  const Engine::Vector3 dragonScale = {dragonCompareScale_, dragonCompareScale_,
                               dragonCompareScale_};
  const Engine::Vector3 dragonRotate = {0.0f, dragonCompareYaw_, 0.0f};
  dragonObj_->SetTranslation({dragonCompareCenter_.x - dragonHalfSpacing,
                              dragonCompareCenter_.y, dragonCompareCenter_.z});
  Engine::Object3d *dragonSkinnedObject = dragonSkinned_->GetObject3d();
  for (Engine::Object3d *dragon : {dragonObj_.get(), dragonSkinnedObject}) {
    dragon->SetScale(dragonScale);
    dragon->SetRotation(dragonRotate);
  }
  dragonObj_->Update();

  // 体を揺らす：周期の違う sin でロール・ピッチ・上下を動かす
  Engine::Vector3 dragonShakeRotate = {};
  float dragonShakeY = 0.0f;
  if (dragonShake_) {
    dragonShakeTime_ += kDragonDeltaTime_;
    const float angularSpeed =
        2.0f * std::numbers::pi_v<float> / dragonShakePeriod_;
    const float t = dragonShakeTime_ * angularSpeed;
    dragonShakeRotate.z = dragonShakeRoll_ * std::sin(t);
    dragonShakeRotate.x =
        dragonShakePitch_ * std::sin(t * kDragonShakePitchRate_);
    dragonShakeY = dragonShakeHeight_ * std::sin(t * kDragonShakeHeightRate_);
  }
  // 急に横へ動かす：残りの差の一定割合ずつ目指す位置へ近づく
  dragonSideOffset_ +=
      (dragonSideTarget_ - dragonSideOffset_) *
      (1.0f - std::exp(-dragonSideSpeed_ * kDragonDeltaTime_));
  dragonSkinnedObject->SetRotation(dragonRotate + dragonShakeRotate);
  dragonSkinnedObject->SetTranslation(
      {dragonCompareCenter_.x + dragonHalfSpacing + dragonSideOffset_,
       dragonCompareCenter_.y + dragonShakeY, dragonCompareCenter_.z});

  if (dragonAnimateWing_) {
    // 羽ばたき
    dragonWing_.SetTargetState(dragonWingState_);
    dragonWing_.Update(
        kDragonDeltaTime_,
        Engine::MakeAffineMatrix(dragonSkinnedObject->GetScale(),
                         dragonSkinnedObject->GetRotation(),
                         dragonSkinnedObject->GetTranslation()));
  } else {
    // 選んだ関節を、元の姿勢から X → Y → Z の順にローカル軸まわりで回す
    const Engine::Quaternion jointDelta = Engine::Multiply(
        Engine::MakeRotateAxisAngleQuaternion({0.0f, 0.0f, 1.0f},
                                      dragonTestJointAngles_.z),
        Engine::Multiply(Engine::MakeRotateAxisAngleQuaternion({0.0f, 1.0f, 0.0f},
                                               dragonTestJointAngles_.y),
                 Engine::MakeRotateAxisAngleQuaternion({1.0f, 0.0f, 0.0f},
                                               dragonTestJointAngles_.x)));
    dragonSkinned_->ClearJointOverrides();
    dragonSkinned_->SetJointRotation(
        dragonTestJoint_,
        Engine::Multiply(dragonSkinned_->GetRestRotation(dragonTestJoint_),
                 jointDelta));
  }
  dragonSkinned_->Update(kDragonDeltaTime_);

  // 翼端の印を関節の位置へ
  const Engine::Matrix4x4 tipMatrix =
      dragonSkinned_->GetJointWorldMatrix(dragonTipJoint_);
  dragonTipMarker_->SetTranslation(
      {tipMatrix.m[3][0], tipMatrix.m[3][1], tipMatrix.m[3][2]});
  dragonTipMarker_->SetScale(dragonScale);
  dragonTipMarker_->Update();

  // レベルデータのオブジェクト更新
  for (auto &obj : levelObjects_) {
    obj->Update();
  }

  // 敵の更新
  for (auto &enemy : enemies_) {
    enemy->Update();
  }

  // スケルトンのアニメーション更新
  sneakWalk_->Update(Engine::kFixedDeltaTime);

  for (size_t i = 0; i < sneakWalk_->GetSkeleton().joints.size(); ++i) {
    const Engine::Joint &joint = sneakWalk_->GetSkeleton().joints[i];
    Engine::Vector3 pos = {joint.skeletonSpaceMatrix.m[3][0],
                   joint.skeletonSpaceMatrix.m[3][1],
                   joint.skeletonSpaceMatrix.m[3][2]};
    jointObjects_[i]->SetTranslation(pos);
    jointObjects_[i]->Update();
  }

  //=======================
  // パーティクルの更新
  //=======================
  Engine::ParticleManager::GetInstance()->Update();

  /* エミッタの更新(パーティクルを生成間隔に基づいて自動生成)
  --------------------------------------------------*/
  particleEmitter_->Update();
  clearParticleEmitter_->Update();
  hitParticleEmitter_->Update();
  cylinderEmitter_->Update();
  planeHitParticleEmitter_->Update();

  /* 手動でパーティクルを生成することも可能
  -------------------------------------*/
  if (input->IsKeyTrigger(Engine::KeyCode::E)) {

    // デフォルトカラーで生成
    clearParticleEmitter_->Emit();

  } else if (input->IsKeyTrigger(Engine::KeyCode::F)) {

    // 色を指定して生成
    clearParticleEmitter_->Emit(Engine::Vector4{0.0f, 0.0f, 1.0f, 1.0f});
  }

  //=======================
  // カメラの更新
  //=======================
  const Engine::ICamera *activeCamera = nullptr;

  camera_->SetRotate(cameraTransform_.rotate);
  camera_->SetTranslate(cameraTransform_.translate);

  // カメラの更新処理

  // デバッグ機能：Tキーでレールカメラの一時停止/再開
  if (engine_->GetInputManager()->IsTriggerKey(DIK_T)) {
    isRailCameraMoving_ = !isRailCameraMoving_;
  }

  if (useDebugCamera_) {
    debugCamera_->Update(*engine_->GetInputManager());
    activeCamera = debugCamera_->GetCamera();
  } else {
    railCamera_->SetSpeed(isRailCameraMoving_ ? kRailSpeed : 0.0f);
    railCamera_->Update();
    activeCamera = railCamera_.get();
  }

  // アクティブカメラを描画で使用する
  engine_->GetObject3dRenderer()->SetDefaultCamera(activeCamera);

  // 個別のパーティクルグループを更新
  testParticleGroup_->Update(activeCamera->GetViewMatrix(),
                             activeCamera->GetProjectionMatrix());
  clearParticleGroup_->Update(activeCamera->GetViewMatrix(),
                              activeCamera->GetProjectionMatrix());
  hitParticleGroup_->Update(activeCamera->GetViewMatrix(),
                            activeCamera->GetProjectionMatrix());
  motionTestGroup_->Update(activeCamera->GetViewMatrix(),
                           activeCamera->GetProjectionMatrix());

  // === Playerにロックオン用の情報を渡す ===
  if (playerPtr_) {
    // DebugCamera 中もプレイヤーはレール上に残す
    playerPtr_->SetCamera(railCamera_.get());

    // 敵のポインタリストを作成して渡す
    // std::vector<Object3d*> enemyPointers;
    // for (auto& t : testTargets_) {
    //     enemyPointers.push_back(t.get());
    // }
    // playerPtr_->SetEnemies(enemyPointers); //
    // Enemyクラスへの変更に伴い一旦無効化
  }

  // シリンダーの回転アニメーション
  cylinderUVOffset_ -= kCylinderUvScrollPerFrame;
  if (cylinderUVOffset_ < -1.0f)
    cylinderUVOffset_ += 1.0f;
  Engine::Matrix4x4 uvTransform =
      Engine::MakeAffineMatrix(Engine::Vector3{1.0f, 1.0f, 1.0f}, Engine::Vector3{0.0f, 0.0f, 0.0f},
                       Engine::Vector3{cylinderUVOffset_, 0.0f, 0.0f});
  cylinderParticleGroup_->SetUVTransform(uvTransform);

  // シリンダー色変化
  cylinderColorHue_ += kCylinderHuePerFrame;
  if (cylinderColorHue_ > 1.0f)
    cylinderColorHue_ -= 1.0f;
  float h = cylinderColorHue_ * kHueSectorCount;
  int i = static_cast<int>(h);
  float f = h - i;
  float q = 1.0f - f;
  float t = f;
  Engine::Vector4 color{1.0f, 1.0f, 1.0f, 1.0f};
  switch (i % kHueSectorCount) {
  case 0:
    color = {1.0f, t, 0.0f, 1.0f};
    break;
  case 1:
    color = {q, 1.0f, 0.0f, 1.0f};
    break;
  case 2:
    color = {0.0f, 1.0f, t, 1.0f};
    break;
  case 3:
    color = {0.0f, q, 1.0f, 1.0f};
    break;
  case 4:
    color = {t, 0.0f, 1.0f, 1.0f};
    break;
  case 5:
    color = {1.0f, 0.0f, q, 1.0f};
    break;
  }
  cylinderParticleGroup_->SetMaterialColor(color);

  cylinderParticleGroup_->Update(activeCamera->GetViewMatrix(),
                                 activeCamera->GetProjectionMatrix());
  planeHitParticleGroup_->Update(activeCamera->GetViewMatrix(),
                                 activeCamera->GetProjectionMatrix());

  // 天球の更新
  if (skybox_) {
    skybox_->SetCamera(activeCamera);
    skybox_->Update();
  }

  // 粒の動きの試し：力の設定は毎フレーム渡し、出す頼みは出すフレームだけ積む
  motionTestGroup_->SetGravity(motionTestGravity_);
  motionTestGroup_->SetWind(motionTestWind_);
  motionTestGroup_->SetDrag(motionTestDrag_);
  if (motionTestShape_ == kMotionShapeBoxSurface_ && motionTestFrontRunning_) {
    // 前線を走らせる間は毎フレーム、前線の距離の範囲から出す
    motionTestFrontRadius_ += motionTestFrontSpeed_ * kMotionTestDeltaTime_;
    motionTestEmitOnce_ = true;
    // 箱の一番遠い角を前線が越えたら止める
    float farthest = 0.0f;
    const Engine::Matrix4x4 boxWorld = MotionTestBoxWorld();
    for (int corner = 0; corner < kBoxCornerCount; ++corner) {
      const Engine::Vector3 local = {(corner & 1 ? 1.0f : -1.0f) * motionTestBoxHalfSize_.x,
                             (corner & 2 ? 1.0f : -1.0f) * motionTestBoxHalfSize_.y,
                             (corner & 4 ? 1.0f : -1.0f) * motionTestBoxHalfSize_.z};
      farthest = (std::max)(farthest, Engine::Length(Engine::TransformPoint(local, boxWorld) - motionTestBandCenter_));
    }
    if (motionTestFrontRadius_ - motionTestBandWidth_ > farthest) {
      motionTestFrontRunning_ = false;
    }
  } else if (motionTestAutoEmit_) {
    motionTestTimer_ += kMotionTestDeltaTime_;
    if (motionTestTimer_ >= motionTestInterval_) {
      motionTestTimer_ = 0.0f;
      motionTestEmitOnce_ = true;
    }
  }
  if (motionTestEmitOnce_) {
    EmitMotionTest();
    motionTestEmitOnce_ = false;
  }

  // パーティクルの射出処理(GPU)
  Engine::ParticleManager::GetInstance()->Emit();

  if (lightGridEnabled_) {
    AddLightGrid();
  }

#ifdef USE_IMGUI
  auto *renderer = engine_->GetObject3dRenderer();

  //========================
  // 粒の動きの試し
  //========================
  ImGui::Begin("World Settings");
  if (ImGui::CollapsingHeader("Particle Motion Test",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::Checkbox("Auto Emit##Motion", &motionTestAutoEmit_);
    ImGui::SameLine();
    if (ImGui::Button("Emit Once##Motion")) {
      motionTestEmitOnce_ = true;
    }
    ImGui::DragFloat("Interval##Motion", &motionTestInterval_, 0.05f, 0.05f, 10.0f);
    ImGui::DragFloat3("Center##Motion", &motionTestCenter_.x, 0.1f);
    ImGui::Text("Max Particles %u  FPS %.1f (%.2f ms)", kMotionTestMaxParticles_,
                ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
    ImGui::DragInt("Count##Motion", &motionTestCount_, 10.0f, 1, kMotionTestMaxCount_);
    ImGui::SliderInt("Requests##Motion", &motionTestRequests_, 1,
                     static_cast<int>(Engine::IParticleEmitter::kMaxEmitRequests));
    ImGui::DragFloat("Speed Random##Motion", &motionTestSpeed_, 0.05f, 0.0f, 50.0f);
    ImGui::DragFloat("Life##Motion", &motionTestLife_, 0.05f, 0.1f, 20.0f);
    ImGui::DragFloat("Weight Min##Motion", &motionTestWeightMin_, 0.01f, 0.01f, 20.0f);
    ImGui::DragFloat("Weight Max##Motion", &motionTestWeightMax_, 0.01f, 0.01f, 20.0f);
    ImGui::DragFloat3("Gravity##Motion", &motionTestGravity_.x, 0.1f);
    ImGui::DragFloat3("Wind##Motion", &motionTestWind_.x, 0.1f);
    ImGui::DragFloat("Drag##Motion", &motionTestDrag_, 0.01f, 0.0f, 50.0f);
    ImGui::ColorEdit3("Color Start##Motion", &motionTestColorStart_.x);
    ImGui::ColorEdit3("Color End##Motion", &motionTestColorEnd_.x);
    ImGui::DragFloat("Scale##Motion", &motionTestScale_, 0.01f, 0.01f, 5.0f);
    ImGui::DragFloat("Scale End Rate##Motion", &motionTestScaleEndRate_, 0.01f, 0.0f, 5.0f);
    ImGui::SliderFloat("Fade Start##Motion", &motionTestFadeStart_, 0.0f, 0.99f);

    ImGui::SeparatorText("Box Surface");
    const char *shapes[] = {"Volume", "Box Surface"};
    ImGui::Combo("Shape##Motion", &motionTestShape_, shapes, IM_ARRAYSIZE(shapes));
    ImGui::DragFloat3("Box Center##Motion", &motionTestBoxCenter_.x, 0.1f);
    ImGui::DragFloat3("Box Half Size##Motion", &motionTestBoxHalfSize_.x, 0.05f, 0.05f, 100.0f);
    ImGui::DragFloat3("Box Rotate##Motion", &motionTestBoxRotate_.x, 0.01f);
    ImGui::DragFloat3("Band Center##Motion", &motionTestBandCenter_.x, 0.1f);
    ImGui::DragFloat("Band Width##Motion", &motionTestBandWidth_, 0.01f, 0.01f, 20.0f);
    ImGui::DragFloat("Front Speed##Motion", &motionTestFrontSpeed_, 0.1f, 0.1f, 200.0f);
    ImGui::DragFloat("Surface Speed##Motion", &motionTestSurfaceSpeed_, 0.05f, 0.0f, 50.0f);
    ImGui::DragFloat("Dissolve Noise##Motion", &motionTestDissolveNoise_, 0.01f, 0.0f, 10.0f);
    ImGui::DragFloat("Dissolve Edge##Motion", &motionTestDissolveEdge_, 0.01f, 0.0f, 10.0f);
    ImGui::ColorEdit3("Dissolve Edge Color##Motion", &motionTestDissolveEdgeColor_.x);
    if (ImGui::Button("Reset Box##Motion")) {
      motionTestFrontRunning_ = false;
      motionTestFrontRadius_ = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Run Front##Motion")) {
      motionTestShape_ = kMotionShapeBoxSurface_;
      motionTestFrontRunning_ = true;
      motionTestFrontRadius_ = 0.0f;
    }
    ImGui::SameLine();
    ImGui::Text("Radius %.2f m%s", motionTestFrontRadius_,
                motionTestFrontRunning_ ? " (running)" : "");
  }
  ImGui::End();

  //========================
  // ライトを格子状に並べる台
  //========================
  ImGui::Begin("World Settings");
  if (ImGui::CollapsingHeader("Light Grid Test",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::Checkbox("Enable##LightGrid", &lightGridEnabled_);
    ImGui::SliderInt("Point Count", &lightGridPointCount_, 0,
                     static_cast<int>(Engine::LightManager::kMaxPointLights_));
    ImGui::SliderInt("Spot Count", &lightGridSpotCount_, 0,
                     static_cast<int>(Engine::LightManager::kMaxSpotLights_));
    ImGui::DragFloat3("Center##LightGrid", &lightGridCenter_.x, 0.1f);
    ImGui::DragFloat("Spacing##LightGrid", &lightGridSpacing_, 0.05f, 0.1f,
                     50.0f);
    ImGui::DragFloat("Radius##LightGrid", &lightGridRadius_, 0.05f, 0.1f,
                     50.0f);
    ImGui::DragFloat("Intensity##LightGrid", &lightGridIntensity_, 0.05f,
                     0.0f, 20.0f);
    ImGui::DragFloat("Spot Height##LightGrid", &lightGridSpotHeight_, 0.05f,
                     0.0f, 50.0f);
    ImGui::SliderAngle("Spot Angle##LightGrid", &lightGridSpotAngle_, 1.0f,
                       89.0f);
    ImGui::Checkbox("Floor Only##LightGrid", &lightGridFloorOnly_);
  }
  ImGui::End();

  //========================
  // PostProcess Settings UI
  //========================
  if (postProcess_) {
    elapsedTime_ += Engine::kFixedDeltaTime;
    postProcess_->SetTime(elapsedTime_);
    uint32_t currentMaskSrvIndex =
        noiseTextureIndices_[static_cast<size_t>(useNoiseTextureType_)];
    postProcess_->SetMaskSrvIndex(currentMaskSrvIndex);

#ifdef USE_IMGUI
    ImGui::Begin("World Settings");

    // Draw the main PostProcess UI inside World Settings (without creating a
    // new window)
    postProcess_->DrawDebugUI("World Settings", false);

    // Draw the extra noise texture combo box if Dissolve is selected
    if (postProcess_->GetPostEffectType() == Engine::PostEffectType::Dissolve) {
      ImGui::Combo("Noise Texture", &useNoiseTextureType_, kNoiseTextures.data(),
                   static_cast<int>(kNoiseTextures.size()));
    }

    ImGui::End();
#endif
  }

  //========================
  // Object3D Dissolve Test (Suzanne)
  //========================
  if (!testTargets_.empty() && testTargets_[0]) {
    ImGui::Begin("World Settings");
    if (ImGui::CollapsingHeader("Object3D Dissolve Test (Suzanne)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
      ImGui::Checkbox("Enable Dissolve", &suzanneEnableDissolve_);
      ImGui::SliderFloat("Threshold", &suzanneDissolveThreshold_, 0.0f, 1.0f);
      ImGui::SliderFloat("Edge Range", &suzanneDissolveEdgeRange_, 0.0f, 0.5f);
      ImGui::ColorEdit4("Edge Color", &suzanneDissolveEdgeColor_.x);
      ImGui::DragFloat2("Mask UV Offset", &suzanneMaskTransform_.x, 0.01f);

      if (ImGui::Button("Play Animation (or Press '1' Key)")) {
        suzanneEnableDissolve_ = true;
        suzanneDissolveThreshold_ = 0.0f;
        isPlayingSuzanneDissolve_ = true;
        isHologramMode_ = false;
      }

      ImGui::Separator();
      // ホログラム演出
      if (ImGui::Checkbox("Hologram / Energy Shield Mode", &isHologramMode_)) {
        if (isHologramMode_) {
          suzanneEnableDissolve_ = true;
          isPlayingSuzanneDissolve_ = false; // アニメーションを止める
          suzanneDissolveThreshold_ = kHologramThreshold;
          suzanneDissolveEdgeRange_ = kHologramEdgeRange;
          suzanneDissolveEdgeColor_ = kHologramEdgeColor;
          testTargets_[0]->SetMaskTexturePath(
              "resources/hex_noise.png"); // 六角形テクスチャを使用
        } else {
          suzanneEnableDissolve_ = false;
          suzanneDissolveThreshold_ = 0.0f;
          testTargets_[0]->SetMaskTexturePath(
              "resources/noise0.png"); // 元に戻す
        }
      }

      testTargets_[0]->SetEnableDissolve(suzanneEnableDissolve_);
      testTargets_[0]->SetDissolveThreshold(suzanneDissolveThreshold_);
      testTargets_[0]->SetDissolveEdgeRange(suzanneDissolveEdgeRange_);
      testTargets_[0]->SetMaskTransform(suzanneMaskTransform_);
      testTargets_[0]->SetDissolveEdgeColor(suzanneDissolveEdgeColor_);
    }
    ImGui::End();
  }

  //========================
  // 自機ドラゴンの見比べ（左: OBJ / 右: glTF）
  //========================
  ImGui::Begin("World Settings");
  if (ImGui::CollapsingHeader("Dragon Compare (L: OBJ / R: glTF)",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::Checkbox("Show", &showDragonCompare_);
    ImGui::DragFloat3("Center", &dragonCompareCenter_.x, 0.1f);
    ImGui::SliderAngle("Yaw", &dragonCompareYaw_, -180.0f, 180.0f);
    ImGui::DragFloat("Scale", &dragonCompareScale_, 0.05f, 0.1f, 20.0f);
    ImGui::DragFloat("Spacing", &dragonCompareSpacing_, 0.05f, 0.0f, 20.0f);

    // 羽ばたき（オフのときは、選んだ関節を手で回す）
    ImGui::Checkbox("Animate Wing", &dragonAnimateWing_);
    ImGui::SliderFloat("Strength", &dragonWingState_.strength, 0.0f, 1.0f);
    ImGui::SliderFloat("Frequency", &dragonWingState_.frequency, 0.2f, 4.0f);
    ImGui::SliderFloat("Fold", &dragonWingState_.fold, 0.0f, 1.0f);
    ImGui::SliderFloat("Asymmetry", &dragonWingState_.asymmetry, -1.0f, 1.0f);
    ImGui::SliderFloat("Pose", &dragonWingState_.pose, 0.0f, 1.0f);
    ImGui::SliderFloat("Hover", &dragonWingState_.hover, 0.0f, 1.0f);
    ImGui::Checkbox("Shake Body", &dragonShake_);
    ImGui::SliderAngle("Shake Roll", &dragonShakeRoll_, 0.0f, 90.0f);
    ImGui::SliderAngle("Shake Pitch", &dragonShakePitch_, 0.0f, 90.0f);
    ImGui::SliderFloat("Shake Height", &dragonShakeHeight_, 0.0f, 2.0f);
    ImGui::SliderFloat("Shake Period", &dragonShakePeriod_, 0.5f, 6.0f);
    if (ImGui::Button("Side Move")) {
      dragonSideTarget_ =
          (dragonSideTarget_ == 0.0f) ? dragonSideDistance_ : 0.0f;
    }
    ImGui::SameLine();
    ImGui::SliderFloat("Side Distance", &dragonSideDistance_, 0.0f, 10.0f);
    ImGui::SliderFloat("Side Speed", &dragonSideSpeed_, 1.0f, 40.0f);
    if (ImGui::TreeNode("Wing Config")) {
      dragonWing_.DrawImGui();
      ImGui::TreePop();
    }

    // 関節を1本選んで回す
    const auto &joints = dragonSkinned_->GetSkeleton().joints;
    if (ImGui::BeginCombo("Joint", joints[dragonTestJoint_].name.c_str())) {
      for (const Engine::Joint &joint : joints) {
        const bool selected = (joint.index == dragonTestJoint_);
        if (ImGui::Selectable(joint.name.c_str(), selected)) {
          dragonTestJoint_ = joint.index;
          dragonTestJointAngles_ = {};
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SliderAngle("Joint X", &dragonTestJointAngles_.x, -90.0f, 90.0f);
    ImGui::SliderAngle("Joint Y", &dragonTestJointAngles_.y, -90.0f, 90.0f);
    ImGui::SliderAngle("Joint Z", &dragonTestJointAngles_.z, -90.0f, 90.0f);
    if (ImGui::Button("Reset Joint")) {
      dragonTestJointAngles_ = {};
    }
  }
  ImGui::End();

#endif // USE_IMGUI
}

void DebugScene::EmitMotionTest() {
  Engine::ParticleEmitDesc desc{};
  desc.position = motionTestCenter_;
  desc.count = static_cast<uint32_t>(motionTestCount_);
  desc.velocityRandom = {motionTestSpeed_, motionTestSpeed_, motionTestSpeed_};
  desc.lifeMin = motionTestLife_;
  desc.lifeMax = motionTestLife_;
  desc.color = motionTestColorStart_;
  desc.colorEnd = Engine::Vector3{motionTestColorEnd_.x, motionTestColorEnd_.y,
                          motionTestColorEnd_.z};
  desc.baseScale = {motionTestScale_, motionTestScale_, motionTestScale_};
  desc.scaleEndRate = motionTestScaleEndRate_;
  desc.fadeStart = motionTestFadeStart_;
  desc.weightMin = motionTestWeightMin_;
  desc.weightMax = motionTestWeightMax_;

  if (motionTestShape_ == kMotionShapeBoxSurface_) {
    // 箱の表面から出す。前線を走らせている間は、前線の幅の範囲だけ
    desc.shape = Engine::ParticleEmitShape::BoxSurface;
    desc.boxWorld = MotionTestBoxWorld();
    desc.boxHalfSize = motionTestBoxHalfSize_;
    desc.bandCenter = motionTestBandCenter_;
    if (motionTestFrontRunning_) {
      desc.bandInner = (std::max)(motionTestFrontRadius_ - motionTestBandWidth_, 0.0f);
      desc.bandOuter = motionTestFrontRadius_;
    }
    desc.surfaceSpeed = motionTestSurfaceSpeed_;
    motionTestGroup_->Emit(desc);
    return;
  }

  // 頼みを Requests 個積む。出す位置は 1 m ずつ横にずらす
  for (int i = 0; i < motionTestRequests_; ++i) {
    desc.position = motionTestCenter_ + Engine::Vector3{static_cast<float>(i), 0.0f, 0.0f};
    motionTestGroup_->Emit(desc);
  }
}

Engine::Matrix4x4 DebugScene::MotionTestBoxWorld() const {
  return Engine::MakeAffineMatrix(Engine::Vector3{1.0f, 1.0f, 1.0f}, motionTestBoxRotate_,
                          motionTestBoxCenter_);
}

void DebugScene::DrawMotionTestBox() {
  if (motionTestShape_ != kMotionShapeBoxSurface_) {
    return;
  }
  const Engine::Matrix4x4 boxWorld = MotionTestBoxWorld();
  // 角の番号のビット 0・1・2 が、x・y・z の + 側か - 側か
  auto corner = [&](int index) {
    const Engine::Vector3 local = {(index & 1 ? 1.0f : -1.0f) * motionTestBoxHalfSize_.x,
                           (index & 2 ? 1.0f : -1.0f) * motionTestBoxHalfSize_.y,
                           (index & 4 ? 1.0f : -1.0f) * motionTestBoxHalfSize_.z};
    return Engine::TransformPoint(local, boxWorld);
  };
  const Engine::Vector4 kBoxLineColor = {1.0f, 1.0f, 0.0f, 1.0f}; // 箱の辺の色（黄）
  // 1 ビットだけ違う角どうしを結ぶと、12 本の辺になる
  for (int a = 0; a < kBoxCornerCount; ++a) {
    for (int bit = 1; bit < kBoxCornerCount; bit <<= 1) {
      const int b = a | bit;
      if (b != a) {
        engine_->GetLineRenderer()->DrawLine(corner(a), corner(b), kBoxLineColor);
      }
    }
  }
}

void DebugScene::AddLightGrid() const {
  Engine::LightManager *lightManager = engine_->GetLightManager();

  // count 個を、なるべく正方形になる格子の何列目・何行目に置くかを決め、
  // 格子の中心が center に来る位置を返す
  auto gridPosition = [&](int index, int count, const Engine::Vector3 &center) {
    const int side =
        (std::max)(1, static_cast<int>(std::ceil(std::sqrt(float(count)))));
    const float half = float(side - 1) * 0.5f;
    const float x = (float(index % side) - half) * lightGridSpacing_;
    const float z = (float(index / side) - half) * lightGridSpacing_;
    return Engine::Vector3{center.x + x, center.y, center.z + z};
  };

  // 番号ごとに色相をずらした、彩度・明度が最大の色
  auto hueColor = [](int index, int count) {
    const float hue = float(index) / float((std::max)(count, 1)) * kHueSectorCount;
    const float r = std::clamp(std::abs(hue - 3.0f) - 1.0f, 0.0f, 1.0f);
    const float g = std::clamp(2.0f - std::abs(hue - 2.0f), 0.0f, 1.0f);
    const float b = std::clamp(2.0f - std::abs(hue - 4.0f), 0.0f, 1.0f);
    return Engine::Vector4{r, g, b, 1.0f};
  };

  for (int i = 0; i < lightGridPointCount_; ++i) {
    Engine::LightManager::PointLight light;
    light.color = hueColor(i, lightGridPointCount_);
    light.position = gridPosition(i, lightGridPointCount_, lightGridCenter_);
    light.intensity = lightGridIntensity_;
    light.radius = lightGridRadius_;
    lightManager->AddPointLight(light);
  }

  // スポットライトは格子の中心から上げた所に並べ、真下を照らす
  const Engine::Vector3 spotCenter = {lightGridCenter_.x,
                              lightGridCenter_.y + lightGridSpotHeight_,
                              lightGridCenter_.z};
  for (int i = 0; i < lightGridSpotCount_; ++i) {
    Engine::LightManager::SpotLight light;
    light.color = hueColor(i, lightGridSpotCount_);
    light.position = gridPosition(i, lightGridSpotCount_, spotCenter);
    light.direction = {0.0f, -1.0f, 0.0f};
    light.intensity = lightGridIntensity_;
    light.distance = lightGridSpotHeight_ * kSpotReachPerHeight;
    light.cosAngle = std::cos(lightGridSpotAngle_);
    lightManager->AddSpotLight(light);
  }
}

void DebugScene::Draw() { Draw3D(); }

void DebugScene::Draw3D() {
  engine_->Begin3D();

  // ここから下で3DオブジェクトのDrawを呼ぶ

  // 床だけを描く間は空も描かない
  if (skybox_ && !lightGridFloorOnly_) {
    engine_->GetSkyboxRenderer()->Begin();
    skybox_->Draw();
  }
  // 通常3Dの描き方にする
  engine_->GetObject3dRenderer()->Begin();

  // 床だけを描く間は、起伏のある地面の代わりに平らな床を描き、
  // ほかの物・パーティクル・この関数で足す線を描かない
  // （ほかの所で足された線は、溜まらないようにここで描いて空にする）
  if (lightGridFloorOnly_) {
    lightGridFloor_->Draw();
    if (const Engine::ICamera *camera =
            engine_->GetObject3dRenderer()->GetDefaultCamera()) {
      engine_->GetLineRenderer()->Render(camera->GetViewProjectionMatrix());
    }
    return;
  }

  object3d_->Draw();
  for (auto &target : testTargets_) {
    target->Draw();
  }
  animatedCube_->Draw();
  if (motionTestShape_ == kMotionShapeBoxSurface_) {
    motionTestBoxModel_->Draw();
  }

  if (showDragonCompare_) {
    dragonObj_->Draw();
    dragonSkinned_->Draw();
    dragonTipMarker_->Draw();
  }

  // 全アクターの3Dモデル部分だけをまとめて描く
  Engine::ActorManager::GetInstance()->Draw3D();

  // レベルデータのオブジェクト描画
  for (auto &obj : levelObjects_) {
    obj->Draw();
  }

  // 敵の描画
  for (auto &enemy : enemies_) {
    enemy->Draw();
  }

  // CSで計算済みの頂点を使って描画されるため、通常のBegin()のまま
  sneakWalk_->Draw();

  // スケルトンのデバッグ描画（最前面に表示するためZテスト無効）
  engine_->GetObject3dRenderer()->SetDepthEnable(false);

  // 関節間のLineを登録
  for (size_t i = 0; i < sneakWalk_->GetSkeleton().joints.size(); ++i) {
    const Engine::Joint &joint = sneakWalk_->GetSkeleton().joints[i];
    if (joint.parent) {
      const Engine::Joint &parentJoint =
          sneakWalk_->GetSkeleton().joints[*joint.parent];
      Engine::Vector3 start = {parentJoint.skeletonSpaceMatrix.m[3][0],
                       parentJoint.skeletonSpaceMatrix.m[3][1],
                       parentJoint.skeletonSpaceMatrix.m[3][2]};
      Engine::Vector3 end = {joint.skeletonSpaceMatrix.m[3][0],
                     joint.skeletonSpaceMatrix.m[3][1],
                     joint.skeletonSpaceMatrix.m[3][2]};
      engine_->GetLineRenderer()->DrawLine(start, end,
                                           {1.0f, 1.0f, 1.0f, 1.0f}); // 白い線
    }
  }

  //  関節のSphereを描画
  for (auto &jointObj : jointObjects_) {
    jointObj->Draw();
  }
  engine_->GetObject3dRenderer()->SetDepthEnable(true); // 元に戻す

  testParticleGroup_->Draw();
  clearParticleGroup_->Draw();
  hitParticleGroup_->Draw();
  cylinderParticleGroup_->Draw();
  planeHitParticleGroup_->Draw();
  motionTestGroup_->Draw();
  DrawMotionTestBox();

  // レールのデバッグ描画（Catmull-Rom曲線）
  if (waypoints_.size() >= 2) {
    const int divisions = 20; // 1区間あたりの分割数
    Engine::Vector3 prevPos = waypoints_[0];
    float maxT = static_cast<float>(waypoints_.size() - 1);

    // 曲線を緑色の線で描画
    for (float t = 0.0f; t <= maxT; t += 1.0f / divisions) {
      Engine::Vector3 currentPos = railCamera_->CalcPosition(t);
      engine_->GetLineRenderer()->DrawLine(prevPos, currentPos,
                                           {0.0f, 1.0f, 0.0f, 1.0f});
      prevPos = currentPos;
    }
  }

  //  Lineを描画 (他の描画のパイプラインを壊さないように最後に呼ぶ)
  if (const Engine::ICamera *camera =
          engine_->GetObject3dRenderer()->GetDefaultCamera()) {
    engine_->GetLineRenderer()->Render(camera->GetViewProjectionMatrix());
  }
}

void DebugScene::Draw2D() {
  // ここから下で2DオブジェクトのDrawを呼ぶ

  // 床だけを描く間は 2D も描かない
  if (lightGridFloorOnly_) {
    return;
  }

  // まず通常描画で下地となる文字（上半分が見える部分）を描画
  engine_->GetSpriteRenderer()->Begin();
  sprites_[0]->Draw();

  // その上に、波エフェクト専用のシェーダーでもう一度描画（波の形にマスクされる）
  static float effectTime = 0.0f;
  effectTime += Engine::kFixedDeltaTime;
  if (effectTime > kWaveLoopSec) {
    effectTime = 0.0f;
  }
  // 波打ちエフェクト
  sprites_[0]->SetUIEffectParams(effectTime, kUIEffectWave, kWaveSplitY, kWaveAmplitude,
                                 kWaveFrequency, kWaveSpeed);

  engine_->GetSpriteRenderer()->BeginUIEffect();
  sprites_[0]->DrawUIEffect();

  // 通常描画に戻す
  engine_->GetSpriteRenderer()->Begin();
  // for (uint32_t i = 0; i < kSpriteCount_; ++i) {
  //   sprites_[i]->Draw();
  // }

  // アクターの2D部分の描画
  Engine::ActorManager::GetInstance()->Draw2D();
}

DebugScene::~DebugScene() = default;
