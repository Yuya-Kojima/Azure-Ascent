#pragma once
#include "Core/Dx12Core.h"

class SkyboxRenderer {

public:
  // ルートシグネチャの番号
  enum RootParameter : uint32_t {
    kRootMaterial_ = 0,  // マテリアル（PS b0）
    kRootTransform_ = 1, // 座標変換行列（VS b0）
    kRootTexture_ = 2,   // キューブマップ（PS t0、表）
    kRootParameterCount_ = 3,
  };

  void Initialize(Dx12Core *dx12Core);
  void Begin();

private:
  Dx12Core *dx12Core_ = nullptr;

  Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_ = nullptr;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> graphicsPipelineState_ = nullptr;

  void CreateRootSignature();
  void CreatePSO();

public:
  Dx12Core *GetDx12Core() const { return dx12Core_; }
};