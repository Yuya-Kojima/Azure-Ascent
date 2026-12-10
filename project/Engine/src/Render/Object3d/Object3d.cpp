#include "Object3d/Object3d.h"
#include "Core/FrameTime.h"
#include "Camera/ICamera.h"
#include "Core/ConstantBufferManager.h"
#include "Debug/Logger.h"
#include "Math/MathUtil.h"
#include "Model/ModelManager.h"
#include "Render/Light/LightManager.h"
#include "Render/Light/TiledLightCuller.h"
#include "Renderer/Object3dRenderer.h"
#include "Texture/TextureManager.h"
#include <cassert>
#include <fstream>
#include <numbers>
#include <unordered_set>

namespace Engine {

void Object3d::Initialize(Object3dRenderer *object3dRenderer) {

  if (!object3dRenderer) {
    Engine::Logger::Log("[Object3d] Initialize: object3dRenderer is null\n");
    assert(false && "Object3d::Initialize: object3dRenderer is null");
    return;
  }

  object3dRenderer_ = object3dRenderer;

  dx12Core_ = object3dRenderer->GetDx12Core();

  if (!dx12Core_) {
    Engine::Logger::Log("[Object3d] Initialize: dx12Core is null\n");
    assert(false && "Object3d::Initialize: dx12Core is null");
    return;
  }

  CreateTransformationMatrixData();

  CreateCameraForGPUData();

  CreateMaterialData();

  TextureManager::GetInstance()->LoadTexture("resources/Skybox/Skybox.dds");
  TextureManager::GetInstance()->LoadTexture(maskTexturePath_);

  this->camera_ = nullptr;
}

void Object3d::Update() {

  assert(object3dRenderer_ && "Object3d::Update: not initialized");
  assert(transformationMatrixData &&
         "Object3d::Update: transformationMatrixData is null");
  assert(cameraForGPUData && "Object3d::Update: cameraForGPUData is null");

  const ICamera *activeCamera =
      (camera_ != nullptr) ? camera_ : object3dRenderer_->GetDefaultCamera();

  Engine::Matrix4x4 localMatrix = Engine::MakeIdentity4x4();
  if (isPlayingAnimation_ && model_) {
      animationTime_ += Engine::kFixedDeltaTime; // 時刻を進める
      animationTime_ = std::fmod(animationTime_, currentAnimation_.duration); // リピート再生
      NodeAnimation& rootNodeAnimation = currentAnimation_.nodeAnimations[model_->GetRootNode().name];
      Engine::Vector3 translate = CalculateValue(rootNodeAnimation.translate.keyframes, animationTime_);
      Engine::Quaternion rotate = CalculateValue(rootNodeAnimation.rotate.keyframes, animationTime_);
      Engine::Vector3 scale = CalculateValue(rootNodeAnimation.scale.keyframes, animationTime_);
      localMatrix = Engine::MakeAffineMatrix(scale, rotate, translate);
  } else if (model_) {
      localMatrix = model_->GetRootLocalMatrix();
  }

  // スキニング描画の場合、パレット(skeletonSpaceMatrix)の計算ですでにRootNodeの変換が含まれているため、
  // ここで重ねてlocalMatrixを掛けると二重に変換がかかってしまう(極端に縮小される等)。
  // したがって、SkinClusterがある場合はlocalMatrixを単位行列にする。
  if (skinCluster_) {
      localMatrix = Engine::MakeIdentity4x4();
  }

  Engine::Matrix4x4 worldMatrix = MakeTransformMatrix();

  if (parent_) {
      worldMatrix = Engine::Multiply(worldMatrix, parent_->GetWorldMatrix());
  }

  Engine::Matrix4x4 finalWorld = Engine::Multiply(localMatrix, worldMatrix);
  worldMatrix_ = finalWorld;

  Engine::Matrix4x4 worldViewProjectionMatrix;

  if (activeCamera) {
    const Engine::Matrix4x4 &vp = activeCamera->GetViewProjectionMatrix();
    worldViewProjectionMatrix = Engine::Multiply(finalWorld, vp);
    cameraForGPUData->worldPosition = activeCamera->GetTranslate();
  } else {
    worldViewProjectionMatrix = finalWorld;
  }

  transformationMatrixData->WVP = worldViewProjectionMatrix;
  transformationMatrixData->World = finalWorld;
  transformationMatrixData->WorldInverseTranspose =
      Engine::Transpose(Engine::Inverse(finalWorld));
}

void Object3d::Draw() {

  assert(dx12Core_ && "Object3d::Draw: not initialized");
  assert(object3dRenderer_ && "Object3d::Draw: not initialized");
  assert(materialBuffer_.IsValid() && "Object3d::Draw: materialBuffer_ is empty");
  assert(transformationMatrixBuffer_.IsValid() &&
         "Object3d::Draw: transformationMatrixBuffer_ is empty");
  assert(cameraForGPUBuffer_.IsValid() &&
         "Object3d::Draw: cameraForGPUBuffer_ is empty");

  ID3D12GraphicsCommandList *commandList = dx12Core_->GetCommandList();
  assert(commandList && "Object3d::Draw: commandList is null");
  RecordDraw(commandList);

  // 深度だけの描画を記録中なら、同じ物を P にも積む（GPU では 3D の描画より先に動く）
  if (object3dRenderer_->IsRecordingPrepass()) {
    RecordDraw(object3dRenderer_->PreparePrepassCommandList());
  }
}

void Object3d::RecordDraw(ID3D12GraphicsCommandList *commandList) {

  // マテリアルCBufferの場所を設定
  commandList->SetGraphicsRootConstantBufferView(
      Object3dRenderer::kRootMaterial_, materialBuffer_.GetGpuAddress());

  // wvp用のCBufferの場所を設定
  commandList->SetGraphicsRootConstantBufferView(
      Object3dRenderer::kRootTransform_, transformationMatrixBuffer_.GetGpuAddress());

  // Lighting
  commandList->SetGraphicsRootConstantBufferView(
      Object3dRenderer::kRootDirectionalLight_,
      object3dRenderer_->GetDirectionalLightResource()->GetGPUVirtualAddress());

  // Camera
  commandList->SetGraphicsRootConstantBufferView(
      Object3dRenderer::kRootCamera_, cameraForGPUBuffer_.GetGpuAddress());

  // 点の光・スポットライトの数と名簿
  const LightManager *lightManager = object3dRenderer_->GetLightManager();
  assert(lightManager && "Object3d::Draw: lightManager is null");
  commandList->SetGraphicsRootConstantBufferView(
      Object3dRenderer::kRootLightCounts_, lightManager->GetCountsAddress());
  commandList->SetGraphicsRootShaderResourceView(
      Object3dRenderer::kRootPointLights_, lightManager->GetPointLightsAddress());
  commandList->SetGraphicsRootShaderResourceView(
      Object3dRenderer::kRootSpotLights_, lightManager->GetSpotLightsAddress());

  // マスごとのライトの名簿（Tiled Culling がオフでも渡す。シェーダーは useTiles が 0 なら読まない）
  const TiledLightCuller *tiledLightCuller = object3dRenderer_->GetTiledLightCuller();
  assert(tiledLightCuller && "Object3d::Draw: tiledLightCuller is null");
  commandList->SetGraphicsRootShaderResourceView(
      Object3dRenderer::kRootTileLights_, tiledLightCuller->GetTileLightsAddress());

  // Environment Map (Skybox)
  commandList->SetGraphicsRootDescriptorTable(
      Object3dRenderer::kRootEnvironmentMap_, TextureManager::GetInstance()->GetSrvHandleGPU("resources/Skybox/Skybox.dds"));

  // Mask Texture for Dissolve
  commandList->SetGraphicsRootDescriptorTable(
      Object3dRenderer::kRootMaskMap_, TextureManager::GetInstance()->GetSrvHandleGPU(maskTexturePath_));

  // Fog
  commandList->SetGraphicsRootConstantBufferView(
      Object3dRenderer::kRootFog_, object3dRenderer_->GetFogResource()->GetGPUVirtualAddress());

  // 3Dモデルが割り当てられていれば描画する
  if (model_) {
    model_->Draw(commandList, skinCluster_);
  }
}

void Object3d::SetModel(const std::string &filePath) {
  modelFilePath_ = filePath;
  
  // 自動で読み込む
  ModelManager::GetInstance()->LoadModel(filePath);
  
  // モデルを検索し、セット
  model_ = ModelManager::GetInstance()->FindModel(filePath);

  // モデルが見つからないときは止めずに、マゼンタと黒の市松模様のエラー用モデルで描く。
  // ログは同じパスにつき 1 回だけ出す
  if (!model_) {
    static std::unordered_set<std::string> reportedPaths;
    if (reportedPaths.insert(filePath).second) {
      Engine::Logger::Log(std::string("[Object3d] SetModel failed. Model not found: ") +
                  filePath + "\n");
      Engine::Logger::Log("[Object3d] Falling back to ERROR model (magenta checker cube).\n");
    }

    std::string fallbackPath = "error.obj";
    ModelManager::GetInstance()->LoadModel(fallbackPath);
    model_ = ModelManager::GetInstance()->FindModel(fallbackPath);
  }

  // モデルのデフォルトマテリアルをコピー
  if (materialData && model_) {
    *materialData = model_->GetDefaultMaterial();
  }
}

void Object3d::SetMaskTexturePath(const std::string& path) {
  maskTexturePath_ = path;
  TextureManager::GetInstance()->LoadTexture(maskTexturePath_);
}

void Object3d::CreateTransformationMatrixData() {

  // 定数バッファの置き場から枠を借り、書き込む先を受け取る
  transformationMatrixBuffer_ =
      object3dRenderer_->GetConstantBufferManager()->Allocate(
          sizeof(TransformationMatrix));
  transformationMatrixData = static_cast<TransformationMatrix *>(
      transformationMatrixBuffer_.GetCpuAddress());

  // 単位行列を書き込んでおく
  transformationMatrixData->World = Engine::MakeIdentity4x4();
  transformationMatrixData->WVP = Engine::MakeIdentity4x4();
  transformationMatrixData->WorldInverseTranspose = Engine::MakeIdentity4x4();
}

void Object3d::CreateCameraForGPUData() {

  // 定数バッファの置き場から枠を借り、書き込む先を受け取る
  cameraForGPUBuffer_ =
      object3dRenderer_->GetConstantBufferManager()->Allocate(
          sizeof(CameraForGPU));
  cameraForGPUData =
      static_cast<CameraForGPU *>(cameraForGPUBuffer_.GetCpuAddress());

  cameraForGPUData->worldPosition = {0.0f, 0.0f, 0.0f};
}

void Object3d::CreateMaterialData() {

  // 定数バッファの置き場から枠を借り、書き込む先を受け取る
  materialBuffer_ = object3dRenderer_->GetConstantBufferManager()->Allocate(
      sizeof(Model::Material));
  materialData = static_cast<Model::Material *>(materialBuffer_.GetCpuAddress());

  // 色の指定
  materialData->color = Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
  // Lightingさせるか
  materialData->enableLighting = true;
  // UVTransform 単位行列を入れておく
  materialData->uvTransform = Engine::MakeIdentity4x4();
  constexpr float kDefaultShininess = 30.0f;
  constexpr float kDefaultRimPower = 3.0f;
  constexpr float kDefaultDissolveEdgeRange = 0.05f;
  const Engine::Vector4 kDefaultDissolveEdgeColor = {1.0f, 0.4f, 0.3f, 1.0f};
  const Engine::Vector4 kDefaultPatternRange = {0.45f, 0.6f, 0.0f, 0.0f};

  materialData->shininess = kDefaultShininess;
  materialData->environmentCoefficient = 0.0f;
  materialData->rimColor = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData->rimPower = kDefaultRimPower;
  materialData->backRimScale = 0.0f;
  materialData->specularScale = 1.0f;
  materialData->flatUnlit = 0.0f;

  materialData->enableDissolve = 0;
  materialData->dissolveThreshold = 0.0f;
  materialData->dissolveEdgeRange = kDefaultDissolveEdgeRange;
  materialData->maskTransform = {0.0f, 0.0f};
  materialData->dissolveNoise = 0.0f;
  materialData->dissolveSphere = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData->dissolveEdgeColor = kDefaultDissolveEdgeColor;

  // 模様の光と傷は使わない
  materialData->patternGlow = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData->patternRange = kDefaultPatternRange;
  materialData->woundCenter = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData->woundNormal = Engine::Vector4(0.0f, 1.0f, 0.0f, 0.0f);
  materialData->woundTangent = Engine::Vector4(1.0f, 0.0f, 0.0f, 0.0f);
  materialData->woundGlow = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData->woundShape = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
}

} // namespace Engine