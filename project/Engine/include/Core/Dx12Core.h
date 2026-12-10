#pragma once
#include "Core/WindowSystem.h"
#include "Math/Vector4.h"
#include "DirectXTex.h"
#include <array>
#include <chrono>
#include <d3d12.h>
#include <dxcapi.h>
#include <dxgi1_6.h>
#include <string>
#include <wrl.h>
#include <unordered_map>

namespace Engine {

// 画面全体を覆う三角形の頂点の数
inline constexpr UINT kFullscreenTriangleVertexCount = 3;

// 定数バッファの大きさを D3D12 の決まり（256 バイト単位）に切り上げる
inline constexpr UINT AlignConstantBufferSize(size_t size) {
  constexpr size_t kAlignment = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
  return static_cast<UINT>((size + kAlignment - 1) & ~(kAlignment - 1));
}

Microsoft::WRL::ComPtr<ID3D12Resource>
CreateRenderTextureResource(const Microsoft::WRL::ComPtr<ID3D12Device> &device, uint32_t width, uint32_t height, DXGI_FORMAT format, const Engine::Vector4& clearColor);

class Dx12Core {
private:
  // DirectX12デバイス
  Microsoft::WRL::ComPtr<ID3D12Device> device_;

  // DXGIファクトリー
  Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory_;

  // 命令の列の役目。GPU では A → P → B の順に動く
  enum CommandListSlot : uint32_t {
    kCommandListA = 0,       // フレームの始め〜Update で積む物
    kCommandListPrepass = 1, // 深度だけの描画とマス分けの CS
    kCommandListB = 2,       // 3D の描画から後
    kCommandListCount = 3,
  };

  // コマンドアロケータ（命令の列ごとに 1 つ）
  std::array<Microsoft::WRL::ComPtr<ID3D12CommandAllocator>, kCommandListCount> commandAllocators_;

  // コマンドキュー
  Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue_;

  // コマンドリスト（A・P・B の 3 本）
  std::array<Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList>, kCommandListCount> commandLists_;

  // GetCommandList が返す、今積んでいる列（A か B）
  ID3D12GraphicsCommandList *commandList_ = nullptr;

  // このフレームで A を閉じて P・B を使い始めたか
  bool isSceneSplit_ = false;

  // WindowAPI
  WindowSystem *windowSystem_ = nullptr;

  // スワップチェーン
  Microsoft::WRL::ComPtr<IDXGISwapChain4> swapChain_ = nullptr;

  DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};

  // 深度バッファリソース
  Microsoft::WRL::ComPtr<ID3D12Resource> depthStencilResource_ = nullptr;

  // RTV用ヒープ
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvDescriptorHeap_;
  uint32_t descriptorSizeRTV_;

  // SRV用ヒープ
  // Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvDescriptorHeap;
  // uint32_t descriptorSizeSRV;

  // DSV用ヒープ
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap_;
  uint32_t descriptorSizeDSV_;

  // スワップチェーンからRTVに引っ張ってくるリソース(バックバッファ)
  static constexpr uint32_t kSwapChainBufferCount = 2; // バックバッファの数（ダブルバッファ）
  static constexpr UINT kMaxRtvCount = 64;              // RTV のヒープに入る数
  static constexpr UINT kMaxDsvCount = 1;               // DSV のヒープに入る数
  std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, kSwapChainBufferCount> swapChainResources_;

  // 取得したRTVハンドル
  D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles_[kSwapChainBufferCount];

  D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};

  // 動的なRTV割り当て用
  uint32_t useRtvIndex_ = 0;

  // フェンスカウント
  uint64_t fenceValue_;

  // フェンス
  Microsoft::WRL::ComPtr<ID3D12Fence> fence_ = nullptr;

  // フェンスイベント
  HANDLE fenceEvent_;

  // ビューポート
  D3D12_VIEWPORT viewport{};

  // シザー矩形
  D3D12_RECT scissorRect{};

  // dxcユーティリティ
  Microsoft::WRL::ComPtr<IDxcUtils> dxcUtils_ = nullptr;

  // dxcコンパイラ
  Microsoft::WRL::ComPtr<IDxcCompiler3> dxcCompiler_ = nullptr;

  // インクルードハンドラ
  Microsoft::WRL::ComPtr<IDxcIncludeHandler> includeHandler_ = nullptr;

  // リソースバリア
  D3D12_RESOURCE_BARRIER barrier{};

  /// <summary>
  /// CPUHandleの取得
  /// </summary>
  /// <param name="descriptorHeap">DescriptorHandle</param>
  /// <param name="descriptorSize">DescriptorSize</param>
  /// <param name="index">index</param>
  /// <returns></returns>
  static D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(
      const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> &descriptorHeap,
      uint32_t descriptorSize, uint32_t index);

  /// <summary>
  /// GPUHandleの取得
  /// </summary>
  /// <param name="descriptorHeap">descriptorHeap</param>
  /// <param name="descriptorSize">descriptorSize</param>
  /// <param name="index">index</param>
  /// <returns></returns>
  static D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(
      const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> &descriptorHeap,
      uint32_t descriptorSize, uint32_t index);

public:
  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(WindowSystem *windowSystem);

  /// <summary>
  /// 描画前処理
  /// </summary>
  void BeginFrame();

  /// <summary>
  /// ImGui描画前処理(Swapchainへの切り替え)
  /// </summary>
  void PreDrawImGui();

  /// <summary>
  /// 描画後処理
  /// </summary>
  void EndFrame();

  /// <summary>
  /// リソース状態の安全な遷移（自動バリア）
  /// </summary>
  void TransitionResource(ID3D12Resource* resource, D3D12_RESOURCE_STATES newState);

  /// <summary>
  /// 3D を描く先（HDR の画面）の RTV を覚える。3D の描画を始めるときに設定する
  /// </summary>
  void SetSceneRenderTarget(D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle) {
    sceneRtvHandle_ = rtvHandle;
  }
  D3D12_CPU_DESCRIPTOR_HANDLE GetSceneRenderTarget() const {
    return sceneRtvHandle_;
  }

  /// <summary>
  /// 3D の途中で深度をシェーダーから読める状態にする（描画先は 3D の画面だけにする）
  /// </summary>
  void BeginSceneDepthRead();

  /// <summary>
  /// 深度を書き込める状態に戻し、描画先を 3D の画面と深度に戻す
  /// </summary>
  void EndSceneDepthRead();

  /// <summary>
  /// リソースの初期状態を名簿に手動登録する
  /// </summary>
  void RegisterResourceState(ID3D12Resource* resource, D3D12_RESOURCE_STATES initialState) {
      if (resource) {
          resourceStates_[resource] = initialState;
      }
  }

  /// <summary>
  /// デバイスの初期化
  /// </summary>
  void InitializeDevice();

  /// <summary>
  /// コマンド関連の初期化
  /// </summary>
  void InitializeCommand();

  /// <summary>
  /// スワップチェーンの生成
  /// </summary>
  void InitializeSwapChain();

  /// <summary>
  /// 深度バッファの生成
  /// </summary>
  void InitializeDepthBuffer();

  /// <summary>
  /// ディスクリプタヒープの生成
  /// </summary>
  void InitializeDescriptorHeap();

  /// <summary>
  /// ディスクリプタヒープ生成関数
  /// </summary>
  /// <param name="heapType"></param>
  /// <param name="numDescriptors"></param>
  /// <param name="shaderVisible"></param>
  /// <returns></returns>
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>
  CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE heapType, UINT numDescriptors,
                       bool shaderVisible);

  /// <summary>
  /// RTVの初期化
  /// </summary>
  void InitializeRenderTargetView();

  // D3D12_CPU_DESCRIPTOR_HANDLE GetSRVCPUDescriptorHandle(uint32_t index);

  // D3D12_GPU_DESCRIPTOR_HANDLE GetSRVGPUDescriptorHandle(uint32_t index);

  /// <summary>
  /// DSVの初期化
  /// </summary>
  void InitializeDepthStencilView();

  /// <summary>
  /// フェンスの初期化
  /// </summary>
  void InitializeFence();

  /// <summary>
  /// ビューポート矩形の初期化
  /// </summary>
  void InitializeViewport();

  /// <summary>
  /// シザー矩形の初期化
  /// </summary>
  void InitializeScissorRect();

  /// <summary>
  /// DXCコンパイラの初期化
  /// </summary>
  void InitializeDXCcompiler();

  /// <summary>
  /// ImGuiの初期化
  /// </summary>
  void InitializeImGui();

  /// <summary>
  /// RTVインデックスの割り当て
  /// </summary>
  uint32_t AllocateRTV() { return useRtvIndex_++; }

  /// <summary>
  /// 指定インデックスのRTV CPUハンドルを取得
  /// </summary>
  D3D12_CPU_DESCRIPTOR_HANDLE GetRtvCpuDescriptorHandle(uint32_t index) {
      return GetCPUDescriptorHandle(rtvDescriptorHeap_, descriptorSizeRTV_, index);
  }

  /// <summary>
  /// デバイスのゲッター
  /// </summary>
  /// <returns></returns>
  /// <returns></returns>
  ID3D12Device *GetDevice() const { return device_.Get(); }

  /// <summary>
  /// 今積んでいる命令の列（BeginScene3DCommandLists より前は A、後は B）
  /// </summary>
  ID3D12GraphicsCommandList *GetCommandList() const {
    return commandList_;
  }

  /// <summary>
  /// 深度だけの描画とマス分けの CS を積む命令の列（P）。GPU では A の後、B の前に動く
  /// </summary>
  ID3D12GraphicsCommandList *GetPrepassCommandList() const {
    return commandLists_[kCommandListPrepass].Get();
  }

  /// <summary>
  /// A を閉じ、GetCommandList の返す列を B に替える。
  /// 列をまたぐと設定は引き継がれないので、B にビューポートとシザーを積み直す（SRV ヒープは呼んだ側が積む）
  /// </summary>
  void BeginScene3DCommandLists();

  ID3D12CommandQueue *GetCommandQueue() const {
    return commandQueue_.Get();
  }

  ID3D12Resource *GetDepthStencilResource() const {
    return depthStencilResource_.Get();
  }

  /// <summary>
  /// バックバッファのRTVハンドルを取得
  /// </summary>
  D3D12_CPU_DESCRIPTOR_HANDLE GetBackBufferRtvHandle() const {
      UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();
      return rtvHandles_[backBufferIndex];
  }

  /// <summary>
  /// DSVハンドルの取得
  /// </summary>
  D3D12_CPU_DESCRIPTOR_HANDLE GetDsvCpuDescriptorHandle() {
      return GetCPUDescriptorHandle(dsvDescriptorHeap_, descriptorSizeDSV_, 0);
  }

  /// <summary>
  /// シェーダーのコンパイル
  /// </summary>
  /// <param name="filePath">compileするshaderファイルへのパス</param>
  /// <param name="profile">compileに使用するprofile</param>
  /// <returns></returns>
  Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(const std::wstring &filePath, const wchar_t *profile);

  /// <summary>
  /// desc をシリアライズしてルートシグネチャを作る。失敗したらエラーの文をログに出して止める
  /// </summary>
  Microsoft::WRL::ComPtr<ID3D12RootSignature>
  CreateRootSignature(const D3D12_ROOT_SIGNATURE_DESC &desc);

  /// <summary>
  /// computeShaderPath の CS をコンパイルし、rootSignature で Compute パイプラインを作る
  /// </summary>
  Microsoft::WRL::ComPtr<ID3D12PipelineState>
  CreateComputePipeline(const Microsoft::WRL::ComPtr<ID3D12RootSignature> &rootSignature,
                        const std::wstring &computeShaderPath);

  /// <summary>
  /// リソースの生成
  /// </summary>
  /// <param name="device"></param>
  /// <param name="sizeInBytes"></param>
  /// <returns></returns>
  Microsoft::WRL::ComPtr<ID3D12Resource>
  CreateBufferResource(size_t sizeInBytes);

  /// <summary>
  /// UAV用のリソースを生成 (DEFAULTヒープ)
  /// </summary>
  /// <param name="sizeInBytes"></param>
  /// <returns></returns>
  Microsoft::WRL::ComPtr<ID3D12Resource>
  CreateUAVBufferResource(size_t sizeInBytes);

  /// <summary>
  /// TextureResourceを作る
  /// </summary>
  /// <param name="device"></param>
  /// <param name="metadata"></param>
  /// <returns></returns>
  Microsoft::WRL::ComPtr<ID3D12Resource>
  CreateTextureResource(const DirectX::TexMetadata &metadata);

  /// <summary>
  /// テクスチャデータの転送
  /// </summary>
  /// <param name="texture"></param>
  /// <param name="mipImages"></param>
  [[nodiscard]]
  Microsoft::WRL::ComPtr<ID3D12Resource>
  UploadTextureData(const Microsoft::WRL::ComPtr<ID3D12Resource> &texture,
                    const DirectX::ScratchImage &mipImages);

  /// <summary>
  /// テクスチャファイルの読み込み
  /// </summary>
  /// <param name="filePath">テクスチャファイルパス</param>
  /// <returns>画像イメージデータ</returns>
  static DirectX::ScratchImage LoadTexture(const std::string &filePath);

  /// <summary>
  /// FPSを60固定する
  /// </summary>
  /// <param name="FPS"></param>
  void SetFPS(bool isLockFPS) {
    if (isLockFPS) {
      set60FPS_ = true;
    } else {
      set60FPS_ = false;
    }
  };

private:
  // heapType のヒープにバッファを作り、初期状態を記録する。失敗したら callerName を出して止める
  Microsoft::WRL::ComPtr<ID3D12Resource>
  CreateCommittedBuffer(size_t sizeInBytes, D3D12_HEAP_TYPE heapType,
                        D3D12_RESOURCE_FLAGS flags,
                        D3D12_RESOURCE_STATES initialState,
                        const char *callerName);

  // FPS固定初期化
  void InitializeFixFPS();

  // FPS固定更新
  void UpdateFixFPS();

  // 記録時間
  std::chrono::steady_clock::time_point reference_;

  bool set60FPS_ = false;

  // 3D を描く先（HDR の画面）の RTV
  D3D12_CPU_DESCRIPTOR_HANDLE sceneRtvHandle_{};

  // 全てのリソースの現在の状態を監視する名簿
  std::unordered_map<ID3D12Resource*, D3D12_RESOURCE_STATES> resourceStates_;

public:
  // 最大SRV数(最大テクスチャ枚数)
  // static const uint32_t kMaxSRVCount;

public:
  size_t GetSwapChainResourceNum() const { return swapChainResources_.size(); }
};

} // namespace Engine