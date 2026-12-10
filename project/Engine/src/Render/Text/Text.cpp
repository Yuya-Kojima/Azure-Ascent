#include "Render/Text/Text.h"
#include "Core/Dx12Core.h"
#include "Debug/Logger.h"
#include "Math/MathUtil.h"
#include "Render/Renderer/SpriteRenderer.h"
#include "Render/Text/FontManager.h"
#include "Render/Texture/TextureManager.h"
#include "stb_truetype.h"
#include <algorithm>
#include <array>

namespace Engine {

namespace {
constexpr size_t kQuadVertexCount = 4;
constexpr size_t kQuadIndexCount = 6;
constexpr char kAsciiFirstChar = 32; // ' '
constexpr int kAsciiEndChar = 128;   // ASCII 範囲の上限
} // namespace

void Text::Initialize(SpriteRenderer *spriteRenderer,
                      const std::string &fontName) {
  spriteRenderer_ = spriteRenderer;
  dx12Core_ = spriteRenderer->GetDx12Core();
  fontName_ = fontName;

  CreateBuffers();
}

void Text::CreateBuffers() {
  vertexResource_ =
      dx12Core_->CreateBufferResource(sizeof(VertexData) * kMaxCharacters * kQuadVertexCount);
  vertexResource_->Map(0, nullptr, reinterpret_cast<void **>(&vertexData_));

  indexResource_ =
      dx12Core_->CreateBufferResource(sizeof(uint32_t) * kMaxCharacters * kQuadIndexCount);
  indexResource_->Map(0, nullptr, reinterpret_cast<void **>(&indexData_));

  // 1 文字の四角形の中の頂点の番号（0 左下・1 左上・2 右下・3 右上）。三角形 2 枚ぶん
  constexpr std::array<uint32_t, kQuadIndexCount> kQuadIndices = {0, 1, 2, 1, 3, 2};
  for (int i = 0; i < kMaxCharacters; ++i) {
    for (size_t j = 0; j < kQuadIndices.size(); ++j) {
      indexData_[i * kQuadIndexCount + j] = static_cast<uint32_t>(i * kQuadVertexCount) + kQuadIndices[j];
    }
  }

  vertexBufferView.BufferLocation = vertexResource_->GetGPUVirtualAddress();
  vertexBufferView.SizeInBytes = sizeof(VertexData) * kMaxCharacters * kQuadVertexCount;
  vertexBufferView.StrideInBytes = sizeof(VertexData);

  indexBufferView.BufferLocation = indexResource_->GetGPUVirtualAddress();
  indexBufferView.SizeInBytes = sizeof(uint32_t) * kMaxCharacters * kQuadIndexCount;
  indexBufferView.Format = DXGI_FORMAT_R32_UINT;

  materialResource_ = dx12Core_->CreateBufferResource(sizeof(Material));
  materialResource_->Map(0, nullptr, reinterpret_cast<void **>(&materialData_));
  materialData_->color = color_;
  materialData_->uvTransform = Engine::MakeIdentity4x4();

  transformationMatrixResource_ =
      dx12Core_->CreateBufferResource(sizeof(TransformationMatrix));
  transformationMatrixResource_->Map(
      0, nullptr, reinterpret_cast<void **>(&transformationMatrixData_));

  uiEffectParamsResource_ =
      dx12Core_->CreateBufferResource(sizeof(UIEffectParams));
  uiEffectParamsResource_->Map(0, nullptr,
                               reinterpret_cast<void **>(&uiEffectParamsData_));
  *uiEffectParamsData_ = {0};
}

void Text::UpdateVertices() {
  const FontData *fontData = FontManager::GetInstance()->GetFontData(fontName_);
  if (!fontData)
    return;

  float x = 0.0f;
  float y = fontData->pixelHeight; // ベースラインを下げて画面内に収める

  int charCount = (std::min)((int)text_.size(), kMaxCharacters);

  for (int i = 0; i < charCount; ++i) {
    char c = text_[i];
    if (c >= kAsciiFirstChar && c < kAsciiEndChar) {
      stbtt_aligned_quad q;
      stbtt_GetBakedQuad(const_cast<stbtt_bakedchar *>(fontData->cdata.data()),
                         fontData->textureWidth, fontData->textureHeight,
                         c - kAsciiFirstChar, &x, &y, &q, 1);

      int vIdx = i * static_cast<int>(kQuadVertexCount);

      // Bottom-Left
      vertexData_[vIdx + 0].position = {q.x0, q.y1, 0.0f, 1.0f};
      vertexData_[vIdx + 0].texcoord = {q.s0, q.t1};

      // Top-Left
      vertexData_[vIdx + 1].position = {q.x0, q.y0, 0.0f, 1.0f};
      vertexData_[vIdx + 1].texcoord = {q.s0, q.t0};

      // Bottom-Right
      vertexData_[vIdx + 2].position = {q.x1, q.y1, 0.0f, 1.0f};
      vertexData_[vIdx + 2].texcoord = {q.s1, q.t1};

      // Top-Right
      vertexData_[vIdx + 3].position = {q.x1, q.y0, 0.0f, 1.0f};
      vertexData_[vIdx + 3].texcoord = {q.s1, q.t0};
    } else {
      int vIdx = i * static_cast<int>(kQuadVertexCount);
      for (int j = 0; j < static_cast<int>(kQuadVertexCount); ++j) {
        vertexData_[vIdx + j].position = {0, 0, 0, 1};
        vertexData_[vIdx + j].texcoord = {0, 0};
      }
    }
  }
  size_ = {x, fontData->pixelHeight};

  // アンカーポイントの適用
  float offsetX = size_.x * anchorPoint_.x;
  float offsetY = size_.y * anchorPoint_.y;
  for (int i = 0; i < charCount * static_cast<int>(kQuadVertexCount); ++i) {
    vertexData_[i].position.x -= offsetX;
    vertexData_[i].position.y -= offsetY;
  }
}

void Text::Update() {
  UpdateVertices();

  materialData_->color = color_;
  materialData_->uvTransform = Engine::MakeIdentity4x4();

  Engine::Matrix4x4 worldMatrix = Engine::MakeAffineMatrix(transform_.scale, transform_.rotate,
                                           transform_.translate);
  Engine::Matrix4x4 viewMatrix = Engine::MakeIdentity4x4();
  Engine::Matrix4x4 projectionMatrix =
      Engine::MakeOrthographicMatrix(0.0f, 0.0f, (float)Engine::WindowSystem::kClientWidth,
                             (float)Engine::WindowSystem::kClientHeight, SpriteRenderer::kOrthoNear, SpriteRenderer::kOrthoFar);
  Engine::Matrix4x4 wvpMatrix =
      Engine::Multiply(worldMatrix, Engine::Multiply(viewMatrix, projectionMatrix));

  transformationMatrixData_->WVP = wvpMatrix;
}

void Text::Draw() {
  if (text_.empty())
    return;

  ID3D12GraphicsCommandList *commandList = dx12Core_->GetCommandList();

  commandList->IASetVertexBuffers(0, 1, &vertexBufferView);
  commandList->IASetIndexBuffer(&indexBufferView);

  commandList->SetGraphicsRootConstantBufferView(
      SpriteRenderer::kRootMaterial, materialResource_->GetGPUVirtualAddress());
  commandList->SetGraphicsRootConstantBufferView(
      SpriteRenderer::kRootTransform, transformationMatrixResource_->GetGPUVirtualAddress());

  commandList->SetGraphicsRootDescriptorTable(
      SpriteRenderer::kRootTexture, TextureManager::GetInstance()->GetSrvHandleGPU(fontName_));

  int charCount = (std::min)((int)text_.size(), kMaxCharacters);
  commandList->DrawIndexedInstanced(charCount * static_cast<int>(kQuadIndexCount), 1, 0, 0, 0);
}

} // namespace Engine