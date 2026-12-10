#include "Sprite/Sprite.h"
#include "Debug/Logger.h"
#include "Math/MathUtil.h"
#include "Renderer/SpriteRenderer.h"
#include "Texture/TextureManager.h"
#include <algorithm>
#include <array>

namespace Engine {

namespace {
constexpr size_t kQuadVertexCount = 4; // 四角の頂点の数
constexpr size_t kQuadIndexCount = 6;  // 四角を 2 枚の三角形で描く頂点番号の数
} // namespace

std::unique_ptr<Sprite> Sprite::Create(SpriteRenderer *spriteRenderer,
                                       const std::string &textureFilePath,
                                       Engine::Vector2 anchor) {
  auto sprite = std::make_unique<Sprite>();
  sprite->Initialize(spriteRenderer, textureFilePath);
  sprite->SetAnchorPoint(anchor);
  return sprite;
}

void Sprite::Initialize(SpriteRenderer *spriteRenderer,
                        const std::string &textureFilePath) {

  if (!spriteRenderer) {
    Engine::Logger::Log("[Sprite] Initialize: spriteRenderer is null\n");
    assert(false && "Sprite::Initialize: spriteRenderer is null");
    return;
  }

  spriteRenderer_ = spriteRenderer;

  dx12Core_ = spriteRenderer->GetDx12Core();

  if (!dx12Core_) {
    Engine::Logger::Log("[Sprite] Initialize: dx12Core is null\n");
    assert(false && "Sprite::Initialize: dx12Core is null");
    return;
  }

  // テクスチャをロードしてファイルパスを保持
  TextureManager::GetInstance()->LoadTexture(textureFilePath);

  textureFilePath_ = textureFilePath;

  CreateVertexData();

  CreateMaterialData();

  CreateTransformationMatrixData();

  CreateUIEffectParamsData();

  AdjustTextureSize();
}

void Sprite::Update(const Engine::Transform &uvTransform) {

  assert(dx12Core_ && "Sprite::Update: not initialized");
  assert(vertexData_ && "Sprite::Update: vertexData is null");
  assert(materialData_ && "Sprite::Update: materialData is null");
  assert(transformationMatrixData_ &&
         "Sprite::Update: transformationMatrixData is null");

  // アンカーポイントを設定
  float left = 0.0f - anchorPoint_.x;
  float right = 1.0f - anchorPoint_.x;
  float top = 0.0f - anchorPoint_.y;
  float bottom = 1.0f - anchorPoint_.y;

  // 左右反転
  if (isFlipX_) {
    left = -left;
    right = -right;
  }

  // 上下反転
  if (isFlipY_) {
    top = -top;
    bottom = -bottom;
  }

  const DirectX::TexMetadata &metadata =
      TextureManager::GetInstance()->GetMetaData(textureFilePath_);

  float texLeft = textureLeftTop.x / metadata.width;
  float texRight = (textureLeftTop.x + textureSize.x) / metadata.width;
  float texTop = textureLeftTop.y / metadata.height;
  float texBottom = (textureLeftTop.y + textureSize.y) / metadata.height;

  // 頂点リソースにデータを書き込む(4点分)

  // 一枚目の三角形
  vertexData_[0].position = {left, bottom, 0.0f, 1.0f}; // 左
  vertexData_[0].texcoord = {texLeft, texBottom};
  vertexData_[1].position = {left, top, 0.0f, 1.0f}; // 左上
  vertexData_[1].texcoord = {texLeft, texTop};
  vertexData_[2].position = {right, bottom, 0.0f, 1.0f}; // 右下
  vertexData_[2].texcoord = {texRight, texBottom};

  // 二枚目
  vertexData_[3].position = {right, top, 0.0f, 1.0f}; // 右上
  vertexData_[3].texcoord = {texRight, texTop};

  Engine::Vector3 finalScale = {size_.x * transform_.scale.x,
                        size_.y * transform_.scale.y, 1.0f};

  // TransformからWorldMatrixを作る
  Engine::Matrix4x4 worldMatrix =
      Engine::MakeAffineMatrix(finalScale, transform_.rotate, transform_.translate);

  // ViewMatrixを作って単位行列を代入
  Engine::Matrix4x4 viewMatrix = Engine::MakeIdentity4x4();

  // ProjectionMatrixを作って並列投影行列を書き込む
  Engine::Matrix4x4 projectionMatrix =
      Engine::MakeOrthographicMatrix(0.0f, 0.0f, float(Engine::WindowSystem::kClientWidth),
                             float(Engine::WindowSystem::kClientHeight), SpriteRenderer::kOrthoNear, SpriteRenderer::kOrthoFar);

  // Sprite用のWorldViewProjectionMatrixを作る
  Engine::Matrix4x4 worldViewProjectionMatrix =
      Engine::Multiply(Engine::Multiply(worldMatrix, viewMatrix), projectionMatrix);

  // uvTransformの情報
  Engine::Matrix4x4 uvTransformMatrix = Engine::MakeScaleMatrix(uvTransform.scale);
  uvTransformMatrix =
      Engine::Multiply(uvTransformMatrix, Engine::MakeRotateZMatrix(uvTransform.rotate.z));
  uvTransformMatrix =
      Engine::Multiply(uvTransformMatrix, Engine::MakeTranslateMatrix(uvTransform.translate));
  materialData_->uvTransform = uvTransformMatrix;

  // データに代入
  transformationMatrixData_->WVP = worldViewProjectionMatrix;
}

void Sprite::Draw() {

  assert(dx12Core_ && "Sprite::Draw: not initialized");
  assert(materialResource_ && "Sprite::Draw: materialResource is null");
  assert(transformationMatrixResource_ &&
         "Sprite::Draw: transformationMatrixResource is null");
  assert(vertexResource_ && "Sprite::Draw: vertexResource is null");
  assert(indexResource_ && "Sprite::Draw: indexResource is null");

  ID3D12GraphicsCommandList *commandList_ = dx12Core_->GetCommandList();

  // VertexBufferViewを設定
  commandList_->IASetVertexBuffers(0, 1,
                                   &vertexBufferView); // VBVを設定

  // IndexBufferViewを設定
  commandList_->IASetIndexBuffer(&indexBufferView); // IBVを設定

  // マテリアルCBufferの場所を設定。球とは別のマテリアルを使う
  commandList_->SetGraphicsRootConstantBufferView(
      SpriteRenderer::kRootMaterial, materialResource_->GetGPUVirtualAddress());

  // TransformationMatrixCBufferの場所を設定
  commandList_->SetGraphicsRootConstantBufferView(
      SpriteRenderer::kRootTransform, transformationMatrixResource_->GetGPUVirtualAddress());

  // SRVのDescriptorTableの先頭を設定(描画に使うテクスチャの設定)
  commandList_->SetGraphicsRootDescriptorTable(
      SpriteRenderer::kRootTexture, TextureManager::GetInstance()->GetSrvHandleGPU(textureFilePath_));

  // 描画(ドローコール)
  commandList_->DrawIndexedInstanced(kQuadIndexCount, 1, 0, 0, 0);
}

void Sprite::DrawUIEffect() {
  assert(dx12Core_ && "Sprite::DrawUIEffect: not initialized");
  assert(materialResource_ && "Sprite::DrawUIEffect: materialResource is null");
  assert(transformationMatrixResource_ && "Sprite::DrawUIEffect: transformationMatrixResource is null");
  assert(vertexResource_ && "Sprite::DrawUIEffect: vertexResource is null");
  assert(indexResource_ && "Sprite::DrawUIEffect: indexResource is null");
  assert(uiEffectParamsResource_ && "Sprite::DrawUIEffect: uiEffectParamsResource is null");

  ID3D12GraphicsCommandList *commandList_ = dx12Core_->GetCommandList();

  commandList_->IASetVertexBuffers(0, 1, &vertexBufferView);
  commandList_->IASetIndexBuffer(&indexBufferView);

  // b0: Material
  commandList_->SetGraphicsRootConstantBufferView(SpriteRenderer::kRootMaterial, materialResource_->GetGPUVirtualAddress());

  // b0 (VS): TransformationMatrix
  commandList_->SetGraphicsRootConstantBufferView(SpriteRenderer::kRootTransform, transformationMatrixResource_->GetGPUVirtualAddress());

  // t0: Texture
  commandList_->SetGraphicsRootDescriptorTable(SpriteRenderer::kRootTexture, TextureManager::GetInstance()->GetSrvHandleGPU(textureFilePath_));

  // b1: UIEffectParams
  commandList_->SetGraphicsRootConstantBufferView(SpriteRenderer::kRootUIEffectParams, uiEffectParamsResource_->GetGPUVirtualAddress());

  commandList_->DrawIndexedInstanced(kQuadIndexCount, 1, 0, 0, 0);
}

void Sprite::SetUIEffectParams(float time, int effectType, float splitY, float amplitude, float frequency, float speed) {
  if (uiEffectParamsData_) {
    uiEffectParamsData_->time = time;
    uiEffectParamsData_->effectType = effectType;
    uiEffectParamsData_->splitY = splitY;
    uiEffectParamsData_->amplitude = amplitude;
    uiEffectParamsData_->frequency = frequency;
    uiEffectParamsData_->speed = speed;
  }
}

void Sprite::SetDissolveParams(float progress, float edgeWidth, bool flip,
                               float glowStrength, bool descend) {
  if (uiEffectParamsData_) {
    uiEffectParamsData_->progress = progress;
    uiEffectParamsData_->edgeWidth = edgeWidth;
    uiEffectParamsData_->dissolveFlip = flip ? 1.0f : 0.0f;
    uiEffectParamsData_->glowStrength = glowStrength;
    uiEffectParamsData_->dissolveDescend = descend ? 1.0f : 0.0f;
  }
}

void Sprite::SetCloudShadeColors(const Engine::Vector4 &shadowColor,
                                 const Engine::Vector4 &glowColor) {
  if (uiEffectParamsData_) {
    uiEffectParamsData_->cloudShadowColor = shadowColor;
    uiEffectParamsData_->cloudGlowColor = glowColor;
  }
}

void Sprite::CreateVertexData() {

  // VertexResourceを作る
  //=========================
  vertexResource_ = dx12Core_->CreateBufferResource(sizeof(VertexData) * kQuadVertexCount);

  // IndexResourceを作る
  //=========================
  indexResource_ = dx12Core_->CreateBufferResource(sizeof(uint32_t) * kQuadIndexCount);

  // VertexBufferViewを作る(値を設定するだけ)
  //=======================================
  // リソースの先頭アドレスから使う
  vertexBufferView.BufferLocation = vertexResource_->GetGPUVirtualAddress();

  // 使用するリソースサイズは頂点四つ分のサイズ
  vertexBufferView.SizeInBytes = sizeof(VertexData) * kQuadVertexCount;

  // 1頂点あたりのサイズ
  vertexBufferView.StrideInBytes = sizeof(VertexData);

  // IndexBufferViewを作る(値を設定するだけ)
  //=======================================
  // リソースの先頭アドレスから使う
  indexBufferView.BufferLocation = indexResource_->GetGPUVirtualAddress();

  // 使用するリソースのサイズはインデックス六つ分
  indexBufferView.SizeInBytes = sizeof(uint32_t) * kQuadIndexCount;

  // インデックスはuint32_tとする
  indexBufferView.Format = DXGI_FORMAT_R32_UINT;

  // VertexResourceにデータを書き込むためのアドレスを取得してvertexDataに割り当てる
  //==========================================================================
  // 頂点データ設定
  HRESULT hr =
      vertexResource_->Map(0, nullptr, reinterpret_cast<void **>(&vertexData_));
  assert(SUCCEEDED(hr));
  assert(vertexData_);

  // IndexResourceにデータを書き込むためのアドレスを取得してindexDataに割り当てる
  //==========================================================================
  hr = indexResource_->Map(0, nullptr, reinterpret_cast<void **>(&indexData_));
  assert(SUCCEEDED(hr));
  assert(indexData_);

  // インデックスリソースにデータを書き込む(6点分)
  // 頂点の番号は 0 左下・1 左上・2 右下・3 右上。三角形 2 枚ぶん
  constexpr std::array<uint32_t, 6> kQuadIndices = {0, 1, 2, 1, 3, 2};
  std::copy(kQuadIndices.begin(), kQuadIndices.end(), indexData_);
}

void Sprite::CreateMaterialData() {

  UINT materialSize = Engine::AlignConstantBufferSize(sizeof(Material));

  // リソースを作る
  materialResource_ = dx12Core_->CreateBufferResource(materialSize);

  // 書き込むためのアドレスを取得
  HRESULT hr = materialResource_->Map(0, nullptr,
                                     reinterpret_cast<void **>(&materialData_));
  assert(SUCCEEDED(hr));
  assert(materialData_);

  // マテリアルデータの初期値を書き込む
  materialData_->color = Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
  materialData_->uvTransform = Engine::MakeIdentity4x4();
}

void Sprite::CreateTransformationMatrixData() {

  // リソースサイズ
  UINT transformationMatrixSize = Engine::AlignConstantBufferSize(sizeof(TransformationMatrix));

  // リソースを作る
  transformationMatrixResource_ =
      dx12Core_->CreateBufferResource(transformationMatrixSize);

  // 書き込むためのアドレスを取得
  HRESULT hr = transformationMatrixResource_->Map(
      0, nullptr, reinterpret_cast<void **>(&transformationMatrixData_));
  assert(SUCCEEDED(hr));
  assert(transformationMatrixData_);

  // 単位行列を書き込んでおく
  transformationMatrixData_->WVP = Engine::MakeIdentity4x4();
}

void Sprite::CreateUIEffectParamsData() {
  // バッファリソースを作る
  uiEffectParamsResource_ = dx12Core_->CreateBufferResource(sizeof(UIEffectParams));
  // データを書き込むためのアドレスを取得して割り当てる
  HRESULT hr = uiEffectParamsResource_->Map(0, nullptr, reinterpret_cast<void **>(&uiEffectParamsData_));
  assert(SUCCEEDED(hr));
  assert(uiEffectParamsData_);

  constexpr float kDefaultSplitY = 0.5f;
  constexpr float kDefaultAmplitude = 0.05f;
  constexpr float kDefaultFrequency = 20.0f;
  constexpr float kDefaultSpeed = 5.0f;
  constexpr float kDefaultBlurWidth = 0.05f;
  constexpr float kDefaultBoundaryAmp = 0.03f;
  constexpr float kDefaultEdgeWidth = 0.05f;

  // デフォルト値を設定
  uiEffectParamsData_->time = 0.0f;
  uiEffectParamsData_->effectType = 0; // 通常
  uiEffectParamsData_->splitY = kDefaultSplitY;
  uiEffectParamsData_->amplitude = kDefaultAmplitude;
  uiEffectParamsData_->frequency = kDefaultFrequency;
  uiEffectParamsData_->speed = kDefaultSpeed;
  uiEffectParamsData_->blurWidth = kDefaultBlurWidth;
  uiEffectParamsData_->boundaryAmp = kDefaultBoundaryAmp;
  uiEffectParamsData_->progress = 0.0f;
  uiEffectParamsData_->edgeWidth = kDefaultEdgeWidth;
  uiEffectParamsData_->dissolveFlip = 0.0f;
  uiEffectParamsData_->glowStrength = 1.0f;
  uiEffectParamsData_->dissolveDescend = 0.0f;
  // 雲ディゾルブの色は、使う側（Fade）が描く前に SetCloudShadeColors で決める
  uiEffectParamsData_->cloudShadowColor = Engine::Vector4{0.0f, 0.0f, 0.0f, 1.0f};
  uiEffectParamsData_->cloudGlowColor = Engine::Vector4{0.0f, 0.0f, 0.0f, 1.0f};
}

void Sprite::ChangeTexture(const std::string &textureFilePath) {

  // まだ読み込まれていないテクスチャであれば読み込む
  TextureManager::GetInstance()->LoadTexture(textureFilePath);

  // テクスチャの差し替え
  textureFilePath_ = textureFilePath;

  AdjustTextureSize();
}

void Sprite::AdjustTextureSize() {

  // テクスチャデータを取得
  const DirectX::TexMetadata &metadata =
      TextureManager::GetInstance()->GetMetaData(textureFilePath_);

  textureSize.x = static_cast<float>(metadata.width);
  textureSize.y = static_cast<float>(metadata.height);

  size_ = textureSize;
}

} // namespace Engine