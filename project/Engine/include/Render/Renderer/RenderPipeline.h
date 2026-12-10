#pragma once
#include "Core/Dx12Core.h"
#include "Core/SrvManager.h"
#include "Render/Texture/RenderTexture.h"
#include "Render/Renderer/Bloom.h"
#include "Renderer/PostProcess.h"
#include <memory>

namespace Engine {

class ICamera;
class TiledLightCuller;

class RenderPipeline {
public:
  RenderPipeline() = default;
  ~RenderPipeline() = default;

  // 初期化（レンダーターゲットやブルームの生成）
  void Initialize(Engine::Dx12Core* dx12Core, Engine::SrvManager* srvManager, TiledLightCuller* tiledLightCuller);

  // 3D描画パスの開始。命令の列を A から P・B に分け、P に深度だけの絵の準備を、B に HDR キャンバスの設定とクリアを積む
  void Begin3DPass(Engine::Dx12Core* dx12Core);

  // 3D描画パスの終わり。P に積むのを止め、マス分けの CS を P に積む
  void End3DPass(const ICamera* camera);

  // ポストプロセス処理（Bloom, モーションブラー等）を実行し、メイン画面へ焼き付ける
  void DrawPostProcess(Engine::Dx12Core* dx12Core, Engine::SrvManager* srvManager, PostProcess* currentScenePostProcess);

  // エディタモードの有効/無効を設定
  void SetEditorMode(bool isEditorMode) { isEditorMode_ = isEditorMode; }
  
  // エディタ画面表示用テクスチャのSRVインデックスを取得
  uint32_t GetEditorGameViewSrvIndex() const;

  // オーバーレイ描画後、エディタテクスチャをSRVに遷移させ、ターゲットをバックバッファに戻す
  void EndEditorGameViewPass(Engine::Dx12Core* dx12Core);

private:
  bool isEditorMode_ = false;
  Engine::SrvManager* srvManager_ = nullptr;
  TiledLightCuller* tiledLightCuller_ = nullptr;
  std::unique_ptr<RenderTexture> editorGameViewTexture_ = nullptr;
  std::unique_ptr<RenderTexture> mainRenderTexture_ = nullptr;
  std::unique_ptr<Bloom> bloom_ = nullptr;
  static constexpr uint32_t kHistoryTextureCount_ = 2; // モーションブラー用の前のフレームの絵の数（書く物と読む物）
  std::unique_ptr<RenderTexture> historyTextures_[kHistoryTextureCount_] = { nullptr, nullptr };
  
  uint32_t currentHistoryIndex_ = 0;
  Engine::SrvHandle depthTextureSrv_;
};

} // namespace Engine