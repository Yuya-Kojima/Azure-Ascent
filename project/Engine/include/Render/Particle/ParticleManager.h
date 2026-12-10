#pragma once
#include "Core/Dx12Core.h"
#include "Debug/GpuTimer.h"
#include "Math/Matrix4x4.h"
#include "Math/VertexData.h"
#include "Particle/Particle.h"
#include <list>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>

namespace Engine {

class SrvManager;
class IParticleEmitter;

class ParticleManager {

public:
	// 描画のルートシグネチャの番号
	enum RootParameter : uint32_t {
		kRootMaterial_ = 0,   // マテリアル（b1）
		kRootInstancing_ = 1, // 粒の一覧（VS t0、表）
		kRootTexture_ = 2,    // テクスチャ（PS t0、表）
		kRootPerView_ = 3,    // カメラごとの値（b0）
		kRootParameterCount_ = 4,
	};


	/// <summary>
	/// シングルトンインスタンスの取得
	/// </summary>
	static ParticleManager* GetInstance();

	/// <summary>
	/// 初期化
	/// </summary>
	void Initialize(Engine::Dx12Core* dx12Core, Engine::SrvManager* srvManager);

	/// <summary>
	/// 終了
	/// </summary>
	void Finalize();


private:
	// 粒の初期化の計算シェーダーのルートシグネチャの番号
	enum InitializeRootParameter : uint32_t {
		kInitRootParticles_ = 0,     // 粒（u0、表）
		kInitRootFreeListIndex_ = 1, // 空き番号の位置（u1）
		kInitRootFreeList_ = 2,      // 空き番号の一覧（u2）
		kInitRootParameterCount_ = 3,
	};

	// 粒を出す計算シェーダーのルートシグネチャの番号
	enum EmitRootParameter : uint32_t {
		kEmitRootParticles_ = 0,     // 粒（u0、表）
		kEmitRootRequests_ = 1,      // 出す要求の一覧（t0）
		kEmitRootPerFrame_ = 2,      // フレームごとの値（b1）
		kEmitRootFreeListIndex_ = 3, // 空き番号の位置（u1）
		kEmitRootFreeList_ = 4,      // 空き番号の一覧（u2）
		kEmitRootParameterCount_ = 5,
	};

	// 粒の更新の計算シェーダーのルートシグネチャの番号
	enum UpdateRootParameter : uint32_t {
		kUpdateRootParticles_ = 0,     // 粒（u0、表）
		kUpdateRootPerFrame_ = 1,      // フレームごとの値（b0）
		kUpdateRootFreeListIndex_ = 2, // 空き番号の位置（u1）
		kUpdateRootFreeList_ = 3,      // 空き番号の一覧（u2）
		kUpdateRootMotion_ = 4,        // 動きの設定（b1）
		kUpdateRootParameterCount_ = 5,
	};


	ParticleManager() = default;
	~ParticleManager() = default;
	ParticleManager(const ParticleManager&) = delete;
	ParticleManager& operator=(const ParticleManager&) = delete;


private:
	Engine::Dx12Core* dx12Core_ = nullptr;
	Engine::SrvManager* srvManager_ = nullptr;

	// ルートシグネチャ (Graphics)
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_ = nullptr;
	// PSO (Graphics)
	Microsoft::WRL::ComPtr<ID3D12PipelineState> graphicsPipeLineState_ = nullptr;
	// PSO (Graphics、半透明合成)
	Microsoft::WRL::ComPtr<ID3D12PipelineState> alphaPipelineState_ = nullptr;
	// PSO (Graphics、透明度を掛け済みの色を足し、背景を (1 - α) の割合で残す)
	Microsoft::WRL::ComPtr<ID3D12PipelineState> premultipliedPipelineState_ = nullptr;

	// Particleを0クリアするためのComputePipeline
	Microsoft::WRL::ComPtr<ID3D12RootSignature> computeRootSignature_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> initializeComputePipelineState_ = nullptr;

	// ParticleをEmitするためのComputePipeline
	Microsoft::WRL::ComPtr<ID3D12RootSignature> emitComputeRootSignature_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> emitComputePipelineState_ = nullptr;

	// ParticleをUpdateするためのComputePipeline
	Microsoft::WRL::ComPtr<ID3D12RootSignature> updateComputeRootSignature_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> updateComputePipelineState_ = nullptr;

	// ComputePipelineの生成
	void CreateUpdateComputePipeline();

	// PerView 用構造体とリソース
	struct PerView {
		Engine::Matrix4x4 viewProjection;  // 64 bytes
		Engine::Matrix4x4 billboardMatrix; // 64 bytes
		Engine::Vector3 cameraPosition;    // 12 bytes
		float padding;             // 4 bytes
		Engine::Vector4 padding2[7];       // 112 bytes (合計 256 bytes)
	};
	Microsoft::WRL::ComPtr<ID3D12Resource> perViewResource_ = nullptr;
	PerView* perViewData_ = nullptr;

	// PerFrame用構造体とリソース
	struct PerFrame {
		float time;
		float deltaTime;
	};
	Microsoft::WRL::ComPtr<ID3D12Resource> perFrameResource_ = nullptr;
	PerFrame* perFrameData_ = nullptr;

	// 初期化・更新の CS の 1 グループのスレッド数（InitializeParticle・UpdateParticle の numthreads）
	static constexpr uint32_t kParticleGroupSize_ = 1024;
	// 出す CS の 1 グループのスレッド数（EmitParticle の numthreads）
	static constexpr uint32_t kEmitGroupSize_ = 256;

public:
	Engine::Dx12Core* GetDx12Core() const { return dx12Core_; }
	Engine::SrvManager* GetSrvManager() const { return srvManager_; }
	ID3D12RootSignature* GetRootSignature() const { return rootSignature_.Get(); }
	ID3D12PipelineState* GetPipelineState() const { return graphicsPipeLineState_.Get(); }
	ID3D12PipelineState* GetAlphaPipelineState() const { return alphaPipelineState_.Get(); }
	ID3D12PipelineState* GetPremultipliedPipelineState() const { return premultipliedPipelineState_.Get(); }

	ID3D12Resource* GetPerViewResource() const { return perViewResource_.Get(); }
	PerView* GetPerViewData() const { return perViewData_; }

	/// <summary>
	/// エミッターの登録・解除
	/// </summary>
	void RegisterEmitter(IParticleEmitter* emitter) { emitters_.push_back(emitter); }
	void UnregisterEmitter(IParticleEmitter* emitter) { emitters_.remove(emitter); }
	
	/// <summary>
	/// 新しいエミッターのGPUバッファを初期化する
	/// </summary>
	void InitializeEmitter(IParticleEmitter* emitter, bool isFirstInit = true);

	/// <summary>
	/// EmitterなどのCPUでの更新処理
	/// </summary>
	void Update();

	/// <summary>
	/// GPU側でParticleの射出を行う
	/// </summary>
	void Emit();

	/// <summary>
	/// パーティクルの GPU の時間を測り始める（Update・Emit・描画の前に呼ぶ）
	/// </summary>
	void BeginGpuTiming() { gpuTimer_->Begin(); }

	/// <summary>
	/// パーティクルの GPU の時間を測り終える（描画の後に呼ぶ）
	/// </summary>
	void EndGpuTiming() { gpuTimer_->End(); }

	/// <summary>
	/// パーティクルの発生・更新・描画に GPU でかかった時間の、直近の区切り（GpuTimer::GetWindowSampleCount() フレーム分）の平均・最小・最大
	/// </summary>
	Engine::GpuTimer::WindowStats GetGpuWindowStats() { return gpuTimer_->GetWindowStats(); }

	/// <summary>
	/// 1 フレームに積まれた出す頼みの数と、出すように頼まれた粒の数
	/// </summary>
	struct EmitStats {
		uint32_t requestCount = 0;           // 全部の入れ物の頼みの合計
		uint32_t maxRequestsPerEmitter = 0;  // 1 つの入れ物に積まれた頼みの最大
		uint32_t particleCount = 0;          // 頼まれた粒の合計
	};

	/// <summary>
	/// 直前の Emit で GPU へ渡した頼みの数
	/// </summary>
	const EmitStats& GetLastEmitStats() const { return lastEmitStats_; }

	/// <summary>
	/// ResetPeakEmitStats からこれまでで、項目ごとに一番大きかった値
	/// </summary>
	const EmitStats& GetPeakEmitStats() const { return peakEmitStats_; }

	/// <summary>
	/// 一番大きかった値を 0 に戻す
	/// </summary>
	void ResetPeakEmitStats() { peakEmitStats_ = {}; }

private:
	/// <summary>
	/// 共有リソースの生成と初期化
	/// </summary>
	void InitializeSharedResources();

	/// <summary>
	/// 初期化CS用のルートシグネチャとPSOを作成
	/// </summary>
	void CreateComputePipeline();

	/// <summary>
	/// 射出CS用のルートシグネチャとPSOを作成
	/// </summary>
	void CreateEmitComputePipeline();

private:
	/// <summary>
	/// ルートシグネチャを作成
	/// </summary>
	void CreateRootSignature();

	/// <summary>
	/// オブジェクト用のPSOを作成
	/// </summary>
	void CreatePSO();

	std::list<IParticleEmitter*> emitters_;

	// パーティクルの発生・更新・描画にかかる GPU の時間を測る
	std::unique_ptr<Engine::GpuTimer> gpuTimer_;
	EmitStats lastEmitStats_;
	EmitStats peakEmitStats_;
};

} // namespace Engine