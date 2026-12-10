#pragma once
#include "Core/WindowSystem.h"
#include "Math/Matrix4x4.h"
#include "Math/Transform.h"
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <cassert>
#include <d3d12.h>
#include <memory>
#include <string>
#include <wrl.h>

namespace Engine {

class Dx12Core;

class SpriteRenderer;

class Sprite {

  struct VertexData {
    Engine::Vector4 position;
    Engine::Vector2 texcoord;
  };

  struct Material {
    Engine::Vector4 color;
    Engine::Matrix4x4 uvTransform;
  };

  struct TransformationMatrix {
    Engine::Matrix4x4 WVP;
  };

  struct UIEffectParams {
    float time;
    int effectType;
    float splitY;
    float amplitude;
    float frequency;
    float speed;
    float blurWidth;    // 波エフェクトの横方向ブラー幅
    float boundaryAmp;  // 波エフェクトの境界線の波打ち幅
    float progress;     // ディゾルブの進行度（しきい値）0〜1
    float edgeWidth;    // ディゾルブの縁の光を、覆いきる直前に消していく進行度の幅
    float dissolveFlip; // ディゾルブの縦方向を反転するか（0 = しない、1 = する）
    float glowStrength; // ディゾルブの縁の光の強さ 0〜1
    float dissolveDescend; // ディゾルブの縦の動きを上下逆にするか（0 = 上から, 1 = 下から）
    float padding[3];      // 次の Vector4 を 16 バイトの区切りから始めるための詰め物
    Engine::Vector4 cloudShadowColor; // 雲ディゾルブの影の色（rgb、画面で見える値 sRGB）
    Engine::Vector4 cloudGlowColor;   // 雲ディゾルブの縁の光の色（rgb、画面で見える値 sRGB）
  };

public:
  /// <summary>
  /// 画像 textureFilePath のスプライトを作って初期化し、基準点を anchor にして返す
  /// </summary>
  static std::unique_ptr<Sprite> Create(SpriteRenderer *spriteRenderer,
                                        const std::string &textureFilePath,
                                        Engine::Vector2 anchor);

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(SpriteRenderer *spriteRenderer,
                  const std::string &textureFilePath);

  /// <summary>
  /// 更新処理
  /// </summary>
  void Update(const Engine::Transform &uvTransform);

  /// <summary>
  /// 描画処理
  /// </summary>
  void Draw();

  /// <summary>
  /// UIエフェクト用の描画処理
  /// </summary>
  void DrawUIEffect();

  /// <summary>
  /// UIEffectのパラメータを設定する
  /// </summary>
  void SetUIEffectParams(float time, int effectType, float splitY = 0.5f, float amplitude = 0.05f, float frequency = 20.0f, float speed = 5.0f);

  /// <summary>
  /// ディゾルブ（ノイズ＋しきい値）エフェクトのパラメータを設定する
  /// </summary>
  void SetDissolveParams(float progress, float edgeWidth, bool flip = false,
                         float glowStrength = 1.0f, bool descend = false);

  /// <summary>
  /// 雲ディゾルブの影の色と縁の光の色を設定する（rgb、画面で見える値 sRGB）
  /// </summary>
  void SetCloudShadeColors(const Engine::Vector4 &shadowColor, const Engine::Vector4 &glowColor);

private:
  SpriteRenderer *spriteRenderer_ = nullptr;

  Engine::Dx12Core *dx12Core_ = nullptr;

  // テクスチャ番号
  // uint32_t textureIndex_ = 0;

  // テクスチャのファイルパス
  std::string textureFilePath_;

  // D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU_{};

private:
  /* 頂点データ
  -----------------------*/

  // バッファリソース
  Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_ = nullptr;
  Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_ = nullptr;

  // バッファリソース内のデータを指すポインタ
  VertexData *vertexData_ = nullptr;
  uint32_t *indexData_ = nullptr;

  // バッファリソースの使い道を補足するバッファビュー
  D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};
  D3D12_INDEX_BUFFER_VIEW indexBufferView{};

  /* マテリアルデータ
  ----------------------------*/

  // マテリアルバッファリソース
  Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_ = nullptr;

  // バッファリソース内のデータを指すポインタ
  Material *materialData_ = nullptr;

  /* 座標変換行列データ
  -----------------------------*/

  // バッファリソース
  Microsoft::WRL::ComPtr<ID3D12Resource> transformationMatrixResource_ = nullptr;

  // バッファリソース内のデータを指すポインタ
  TransformationMatrix *transformationMatrixData_ = nullptr;

  /// <summary>
  /// 頂点データを作成
  /// </summary>
  void CreateVertexData();

  /// <summary>
  /// マテリアルデータを作成
  /// </summary>
  void CreateMaterialData();

  /// <summary>
  /// 座標変換行列データを生成
  /// </summary>
  void CreateTransformationMatrixData();

  /// <summary>
  /// UIEffectデータを生成
  /// </summary>
  void CreateUIEffectParamsData();

  // UIEffectのバッファリソース
  Microsoft::WRL::ComPtr<ID3D12Resource> uiEffectParamsResource_ = nullptr;
  UIEffectParams *uiEffectParamsData_ = nullptr;

private:
  Engine::Transform transform_{
      {1.0f, 1.0f, 1.0f},
      {0.0f, 0.0f, 0.0f},
      {0.0f, 0.0f, 0.0f},
  };

  // アンカーポイント
  Engine::Vector2 anchorPoint_ = {0.0f, 0.0f};

  Engine::Vector2 size_{100.0f, 100.0f};

public:
  /// <summary>
  /// positionのゲッター
  /// </summary>
  /// <returns></returns>
  Engine::Vector2 GetPosition() const {
    return {transform_.translate.x, transform_.translate.y};
  }

  /// <summary>
  /// positionのセッター
  /// </summary>
  /// <param name="position"></param>
  void SetPosition(Engine::Vector2 position) {
    transform_.translate.x = position.x;
    transform_.translate.y = position.y;
  }

  /// <summary>
  /// rotationのゲッター
  /// </summary>
  /// <returns></returns>
  float GetRotation() const { return transform_.rotate.z; }

  /// <summary>
  /// rotationのセッター
  /// </summary>
  /// <param name="rotation"></param>
  void SetRotation(float rotation) { transform_.rotate.z = rotation; }

  /// <summary>
  /// scale のゲッター（倍率）
  /// </summary>
  Engine::Vector2 GetScale() const { return {transform_.scale.x, transform_.scale.y}; }

  /// <summary>
  /// scale のセッター（倍率）
  /// </summary>
  void SetScale(Engine::Vector2 scale) {
    transform_.scale = {scale.x, scale.y, 1.0f};
  }

  /// <summary>
  /// colorのゲッター
  /// </summary>
  /// <param name="rotation"></param>
  Engine::Vector4 GetColor() const {
    return materialData_ ? materialData_->color : Engine::Vector4(1, 1, 1, 1);
  }

  /// <summary>
  /// colorのセッター
  /// </summary>
  /// <param name="rotation"></param>
  void SetColor(const Engine::Vector4 &color) {
    assert(materialData_);
    materialData_->color = color;
  }

  ///// <summary>
  ///// sizeのゲッター
  ///// </summary>
  ///// <returns></returns>
  // Vector2 GetSize() const { return {transform_.scale.x, transform_.scale.y};
  // }

  ///// <summary>
  ///// sizeのセッター
  ///// </summary>
  ///// <param name="position"></param>
  // void SetSize(const Vector2 &size) {
  //   transform_.scale = {size.x, size.y, 1.0f};
  // }

  Engine::Vector2 GetSize() const { return size_; }

  void SetSize(Engine::Vector2 size) { size_ = size; }

  /// <summary>
  /// アンカーポイントのゲッター
  /// </summary>
  /// <returns></returns>
  Engine::Vector2 GetAnchorPoint() const { return anchorPoint_; }

  /// <summary>
  /// アンカーポイントのセッター
  /// </summary>
  /// <param name="anchorPoint"></param>
  void SetAnchorPoint(Engine::Vector2 anchorPoint) { anchorPoint_ = anchorPoint; }

  /// <summary>
  /// 任意のタイミングでテクスチャを変更する
  /// </summary>
  /// <param name="textureFilePath"></param>
  void ChangeTexture(const std::string &textureFilePath);

  // フリップのゲッター
  bool GetIsFlipX() const { return isFlipX_; }
  bool GetIsFlipY() const { return isFlipY_; }

  // フリップのセッター
  void SetIsFlipX(const bool isFlipX) { isFlipX_ = isFlipX; }
  void SetIsFlipY(const bool isFlipY) { isFlipY_ = isFlipY; }

  /// <summary>
  /// テクスチャ左上座標ゲッター
  /// </summary>
  /// <returns></returns>
  Engine::Vector2 GetTextureLeftTop() const { return textureLeftTop; }

  /// <summary>
  /// テクスチャ左上座標セッター
  /// </summary>
  /// <param name="textureLeftTop"></param>
  void SetTextureLeftTop(Engine::Vector2 textureLeftTop) {
    this->textureLeftTop = textureLeftTop;
  }

  /// <summary>
  /// テクスチャ切り出しサイズゲッター
  /// </summary>
  /// <returns></returns>
  Engine::Vector2 GetTextureSize() const { return textureSize; }

  /// <summary>
  /// テクスチャ切り出しサイズセッター
  /// </summary>
  /// <param name="textureSize"></param>
  void SetTextureSize(Engine::Vector2 textureSize) { this->textureSize = textureSize; }

private:
  // 左右フリップ
  bool isFlipX_ = false;

  // 上下フリップ
  bool isFlipY_ = false;

private:
  // テクスチャ左上座標
  Engine::Vector2 textureLeftTop{0.0f, 0.0f};

  // テクスチャ切り出しサイズ
  Engine::Vector2 textureSize{100.0f, 100.0f};

  // テクスチャサイズをイメージに合わせる
  void AdjustTextureSize();
};

} // namespace Engine