#pragma once
#include "Core/Dx12Core.h"

namespace Engine {

class SpriteRenderer {

public:
  // 2D の平行投影の奥行きの範囲
  static constexpr float kOrthoNear_ = 0.0f;
  static constexpr float kOrthoFar_ = 100.0f;

  // ルートシグネチャの番号
  enum RootParameter : uint32_t {
    kRootMaterial_ = 0,       // マテリアル（PS b0）
    kRootTransform_ = 1,      // 座標変換行列（VS b0）
    kRootTexture_ = 2,        // テクスチャ（PS t0、表）
    kRootUIEffectParams_ = 3, // UI エフェクトの値（PS b1）
    kRootParameterCount_ = 4,
  };

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(Engine::Dx12Core *dx12Core);

  // Dx12Core *GetDx12Core() const { return dx12Core_; }

  /// <summary>
  /// 通常描画設定
  /// </summary>
  void Begin();

  /// <summary>
  /// UIEffect描画設定
  /// </summary>
  void BeginUIEffect();

private:
  Engine::Dx12Core *dx12Core_ = nullptr;

public:
  Engine::Dx12Core *GetDx12Core() const { return dx12Core_; }

private:
  ID3D12Device *device_ = nullptr;

  // ルートシグネチャ
  Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_ = nullptr;

  // PSO
  Microsoft::WRL::ComPtr<ID3D12PipelineState> graphicsPipeLineState_ = nullptr;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> uiEffectPipeLineState_ = nullptr;

  /// <summary>
  /// ルートシグネチャの生成
  /// </summary>
  void CreateSpriteRootSignature();

  /// <summary>
  /// PSOの生成
  /// </summary>
  void CreateSpritePSO();
};

} // namespace Engine