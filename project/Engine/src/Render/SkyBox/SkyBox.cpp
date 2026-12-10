#include "Render/SkyBox/SkyBox.h"
#include "Camera/ICamera.h"
#include "Render/Renderer/SkyBoxRenderer.h"
#include "Texture/TextureManager.h"
#include <array>
#include <cassert>
#include <cstring>
#include <iterator>

namespace Engine {

namespace {
// 立方体の面ごとの 4 つの角（kCornerOrder の番号で三角形 2 枚に組む順）
const std::array<std::array<Engine::Vector3, 4>, 6> kFaceCorners = {{
    {{{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, -1.0f}, {1.0f, -1.0f, 1.0f}, {1.0f, -1.0f, -1.0f}}},     // 右
    {{{-1.0f, 1.0f, -1.0f}, {-1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, -1.0f}, {-1.0f, -1.0f, 1.0f}}}, // 左
    {{{-1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 1.0f}, {1.0f, -1.0f, 1.0f}}},     // 前
    {{{1.0f, 1.0f, -1.0f}, {-1.0f, 1.0f, -1.0f}, {1.0f, -1.0f, -1.0f}, {-1.0f, -1.0f, -1.0f}}}, // 後
    {{{-1.0f, 1.0f, -1.0f}, {1.0f, 1.0f, -1.0f}, {-1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}}},     // 上
    {{{-1.0f, -1.0f, 1.0f}, {1.0f, -1.0f, 1.0f}, {-1.0f, -1.0f, -1.0f}, {1.0f, -1.0f, -1.0f}}}, // 下
}};
// 1 つの面を作る三角形 2 枚の角の番号（0-1-2 と 2-1-3）
constexpr size_t kCornerOrder[] = {0, 1, 2, 2, 1, 3};
} // namespace

std::unique_ptr<Skybox> Skybox::CreateProceduralSky(SkyboxRenderer *skyboxRenderer) {
  const std::string kTexturePath = "resources/Skybox/Skybox.dds";
  const Engine::Vector3 kScale = {100.0f, 100.0f, 100.0f};
  TextureManager::GetInstance()->LoadTexture(kTexturePath);
  auto skybox = std::make_unique<Skybox>();
  skybox->Initialize(skyboxRenderer);
  skybox->SetTexture(kTexturePath);
  skybox->SetScale(kScale);
  skybox->SetProceduralSky(true);
  return skybox;
}

void Skybox::Initialize(SkyboxRenderer *skyboxRenderer) {
  skyboxRenderer_ = skyboxRenderer;
  dx12Core_ = skyboxRenderer_->GetDx12Core();

  CreateVertices();
  CreateVertexResource();
  CreateTransformationMatrixResource();
  CreateMaterialResource();
}

void Skybox::Update() {

  assert(transformationMatrixData_);
  assert(materialData_);

  Engine::Vector3 translation = transform_.translate;

  if (camera_) {
    translation = camera_->GetTranslate();
  }

  Engine::Matrix4x4 worldMatrix =
      Engine::MakeAffineMatrix(transform_.scale, transform_.rotate, translation);

  Engine::Matrix4x4 worldViewProjectionMatrix = worldMatrix;

  if (camera_) {
    worldViewProjectionMatrix =
        Engine::Multiply(worldMatrix, camera_->GetViewProjectionMatrix());
  }

  transformationMatrixData_->World = worldMatrix;
  transformationMatrixData_->WVP = worldViewProjectionMatrix;
}

void Skybox::Draw() {

  assert(dx12Core_);
  assert(materialResource_);
  assert(transformationMatrixResource_);
  assert(!textureFilePath_.empty());

  auto commandList = dx12Core_->GetCommandList();
  assert(commandList);

  // Material : root parameter 0
  commandList->SetGraphicsRootConstantBufferView(
      SkyboxRenderer::kRootMaterial_, materialResource_->GetGPUVirtualAddress());

  // Transformation : root parameter 1
  commandList->SetGraphicsRootConstantBufferView(
      SkyboxRenderer::kRootTransform_, transformationMatrixResource_->GetGPUVirtualAddress());

  // TextureCube SRV : root parameter 2
  commandList->SetGraphicsRootDescriptorTable(
      SkyboxRenderer::kRootTexture_, TextureManager::GetInstance()->GetSrvHandleGPU(textureFilePath_));

  // VertexBuffer
  commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);

  // Draw
  commandList->DrawInstanced(UINT(vertices_.size()), 1, 0, 0);
}

void Skybox::CreateVertices() {
  vertices_.clear();
  vertices_.reserve(kFaceCorners.size() * std::size(kCornerOrder));

  const Engine::Vector2 uv = {0.0f, 0.0f};
  const Engine::Vector3 normal = {0.0f, 0.0f, 0.0f};

  // 面ごとに、4 つの角を三角形 2 枚の順に並べる
  for (const std::array<Engine::Vector3, 4> &corners : kFaceCorners) {
    for (size_t cornerIndex : kCornerOrder) {
      const Engine::Vector3 &p = corners[cornerIndex];
      vertices_.push_back({{p.x, p.y, p.z, 1.0f}, uv, normal});
    }
  }
}

void Skybox::CreateVertexResource() {
  vertexResource_ =
      dx12Core_->CreateBufferResource(sizeof(Engine::VertexData) * vertices_.size());

  vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
  vertexBufferView_.SizeInBytes = UINT(sizeof(Engine::VertexData) * vertices_.size());
  vertexBufferView_.StrideInBytes = sizeof(Engine::VertexData);

  vertexResource_->Map(0, nullptr, reinterpret_cast<void **>(&vertexData_));
  std::memcpy(vertexData_, vertices_.data(),
              sizeof(Engine::VertexData) * vertices_.size());
}

void Skybox::CreateTransformationMatrixResource() {

  UINT size = Engine::AlignConstantBufferSize(sizeof(TransformationMatrix));
  transformationMatrixResource_ = dx12Core_->CreateBufferResource(size);

  HRESULT hr = transformationMatrixResource_->Map(
      0, nullptr, reinterpret_cast<void **>(&transformationMatrixData_));
  assert(SUCCEEDED(hr));
  assert(transformationMatrixData_);

  transformationMatrixData_->WVP = Engine::MakeIdentity4x4();
  transformationMatrixData_->World = Engine::MakeIdentity4x4();
}

void Skybox::CreateMaterialResource() {

  UINT size = Engine::AlignConstantBufferSize(sizeof(Material));
  materialResource_ = dx12Core_->CreateBufferResource(size);

  HRESULT hr = materialResource_->Map(
      0, nullptr, reinterpret_cast<void **>(&materialData_));
  assert(SUCCEEDED(hr));
  assert(materialData_);

  const Engine::Vector4 kDefaultZenithColor = {0.12f, 0.38f, 0.85f, 1.0f};
  const Engine::Vector4 kDefaultHorizonColor = {0.72f, 0.86f, 1.0f, 1.0f};
  const Engine::Vector4 kDefaultSunDir = {0.0f, 0.5f, 0.85f, 0.5f};
  const Engine::Vector4 kDefaultSunColor = {1.0f, 0.95f, 0.85f, 1.0f};

  materialData_->color = Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
  materialData_->skyParams = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData_->zenithColor = kDefaultZenithColor;
  materialData_->horizonColor = kDefaultHorizonColor;
  materialData_->sunDir = kDefaultSunDir;
  materialData_->sunColor = kDefaultSunColor;
  materialData_->cloudColor = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData_->horizonGlow = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  // 晴れた空は、円の半径 0（晴れなし）で始める
  materialData_->clearZenithColor = materialData_->zenithColor;
  materialData_->clearHorizonColor = materialData_->horizonColor;
  materialData_->clearSunDir = materialData_->sunDir;
  materialData_->clearSunColor = materialData_->sunColor;
  materialData_->clearCloudColor = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData_->clearHorizonGlow = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  materialData_->clearCircle = Engine::Vector4(0.0f, 1.0f, 0.0f, 0.0f);
  materialData_->clearEdge = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
}

} // namespace Engine