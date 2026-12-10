#include "Renderer/Object3dRenderer.h"
#include "Debug/Logger.h"
#include "Render/Light/TiledLightCuller.h"
#include "Util/StringUtil.h"

namespace Engine {

void Object3dRenderer::Initialize(Engine::Dx12Core *dx12Core,
                                  Engine::ConstantBufferManager *constantBufferManager) {
  dx12Core_ = dx12Core;
  constantBufferManager_ = constantBufferManager;

  CreatePSO();
  CreateSkinningComputePSO();

  CreateDirectionalLightData();

  CreateFogData();
}

void Object3dRenderer::CreateRootSignature() {

  // RootSignatureを作成
  D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
  descriptionRootSignature.Flags =
      D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

  // Object3d用のRootParameterを作成
  D3D12_ROOT_PARAMETER rootParameterObject3d[kRootParameterCount_] = {};
  rootParameterObject3d[kRootMaterial_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_CBV; // CBVを使う
  rootParameterObject3d[kRootMaterial_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL; // PixelShaderで使う
  rootParameterObject3d[kRootMaterial_].Descriptor.ShaderRegister =
      0; // レジスタ番号0とバインド

  rootParameterObject3d[kRootTransform_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_CBV; // CBVを使う
  rootParameterObject3d[kRootTransform_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_VERTEX;                     // VertexShaderで使う
  rootParameterObject3d[kRootTransform_].Descriptor.ShaderRegister = 0; // レジスタ番号0を使う

  D3D12_DESCRIPTOR_RANGE descriptorRange[1] = {};
  descriptorRange[0].BaseShaderRegister = 0; // ０から始まる
  descriptorRange[0].NumDescriptors = 1;     // 数は1つ
  descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; // SRVを使う
  descriptorRange[0].OffsetInDescriptorsFromTableStart =
      D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND; // Offsetを自動計算

  rootParameterObject3d[kRootTexture_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; // DescriptorTableを使う
  rootParameterObject3d[kRootTexture_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL; // PixelShaderで使う
  rootParameterObject3d[kRootTexture_].DescriptorTable.pDescriptorRanges =
      descriptorRange; // Tableの中身の配列を指定
  rootParameterObject3d[kRootTexture_].DescriptorTable.NumDescriptorRanges =
      _countof(descriptorRange); // Tableで利用する数

  rootParameterObject3d[kRootDirectionalLight_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_CBV; // CBVを使う
  rootParameterObject3d[kRootDirectionalLight_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL;                      // PSで使う
  rootParameterObject3d[kRootDirectionalLight_].Descriptor.ShaderRegister = 1; // レジスタ番号1を使う

  rootParameterObject3d[kRootCamera_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_CBV; // CBVを使う
  rootParameterObject3d[kRootCamera_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL;                      // PSで使う
  rootParameterObject3d[kRootCamera_].Descriptor.ShaderRegister = 2; // レジスタ番号2を使う

  // ライトの数 (b3)
  rootParameterObject3d[kRootLightCounts_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  rootParameterObject3d[kRootLightCounts_].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootLightCounts_].Descriptor.ShaderRegister = 3;

  // 点の光の名簿 (t3)。バッファの GPU アドレスを直接渡すルート SRV
  rootParameterObject3d[kRootPointLights_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  rootParameterObject3d[kRootPointLights_].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootPointLights_].Descriptor.ShaderRegister = 3;

  D3D12_DESCRIPTOR_RANGE descriptorRangeEnvMap[1] = {};
  descriptorRangeEnvMap[0].BaseShaderRegister = 1; // t1
  descriptorRangeEnvMap[0].NumDescriptors = 1;
  descriptorRangeEnvMap[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  descriptorRangeEnvMap[0].OffsetInDescriptorsFromTableStart =
      D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

  rootParameterObject3d[kRootEnvironmentMap_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  rootParameterObject3d[kRootEnvironmentMap_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootEnvironmentMap_].DescriptorTable.pDescriptorRanges =
      descriptorRangeEnvMap;
  rootParameterObject3d[kRootEnvironmentMap_].DescriptorTable.NumDescriptorRanges =
      _countof(descriptorRangeEnvMap);

  D3D12_DESCRIPTOR_RANGE descriptorRangeMaskMap[1] = {};
  descriptorRangeMaskMap[0].BaseShaderRegister = 2; // t2
  descriptorRangeMaskMap[0].NumDescriptors = 1;
  descriptorRangeMaskMap[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  descriptorRangeMaskMap[0].OffsetInDescriptorsFromTableStart =
      D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

  rootParameterObject3d[kRootMaskMap_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  rootParameterObject3d[kRootMaskMap_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootMaskMap_].DescriptorTable.pDescriptorRanges =
      descriptorRangeMaskMap;
  rootParameterObject3d[kRootMaskMap_].DescriptorTable.NumDescriptorRanges =
      _countof(descriptorRangeMaskMap);

  // フォグ用データ (b5)
  rootParameterObject3d[kRootFog_].ParameterType =
      D3D12_ROOT_PARAMETER_TYPE_CBV;
  rootParameterObject3d[kRootFog_].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootFog_].Descriptor.ShaderRegister = 5;

  // スポットライトの名簿 (t4)。バッファの GPU アドレスを直接渡すルート SRV
  rootParameterObject3d[kRootSpotLights_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  rootParameterObject3d[kRootSpotLights_].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootSpotLights_].Descriptor.ShaderRegister = 4;

  // マスごとのライトの名簿 (t5)。バッファの GPU アドレスを直接渡すルート SRV
  rootParameterObject3d[kRootTileLights_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
  rootParameterObject3d[kRootTileLights_].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  rootParameterObject3d[kRootTileLights_].Descriptor.ShaderRegister = 5;

  D3D12_STATIC_SAMPLER_DESC staticSamplers[1] = {};
  staticSamplers[0].Filter =
      D3D12_FILTER_MIN_MAG_MIP_LINEAR; // バイリニアフィルタ
  staticSamplers[0].AddressU =
      D3D12_TEXTURE_ADDRESS_MODE_WRAP; // 0~1の範囲外をリピート
  staticSamplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
  staticSamplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
  staticSamplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER; // 比較しない
  staticSamplers[0].MaxLOD = D3D12_FLOAT32_MAX;
  staticSamplers[0].ShaderRegister = 0; // レジスタ番号0
  staticSamplers[0].ShaderVisibility =
      D3D12_SHADER_VISIBILITY_PIXEL; // pixelShaderを使う

  descriptionRootSignature.pParameters =
      rootParameterObject3d; // ルートパラメータ配列へのポインタ
  descriptionRootSignature.NumParameters =
      _countof(rootParameterObject3d); // 配列の長さ
  descriptionRootSignature.pStaticSamplers = staticSamplers;
  descriptionRootSignature.NumStaticSamplers = _countof(staticSamplers);

  // シリアライズしてバイナリにする
  rootSignature_ = dx12Core_->CreateRootSignature(descriptionRootSignature);
}

void Object3dRenderer::CreatePSO() {
  HRESULT hr;

  ID3D12Device *device = dx12Core_->GetDevice();

  CreateRootSignature();

  // inputLayout
  // 頂点 1 つぶんの並び（意味の名前・番号・形式・置き場所は前の要素の直後）
  const D3D12_INPUT_ELEMENT_DESC inputElementDescs[] = {
      {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
       D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
      {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
       D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
      {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
       D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
  };

  D3D12_INPUT_LAYOUT_DESC inputLayoutDesc{};
  inputLayoutDesc.pInputElementDescs = inputElementDescs;
  inputLayoutDesc.NumElements = _countof(inputElementDescs);

  // BlendStateの設定
  D3D12_BLEND_DESC blendDesc{};

  // すべての色要素を書き込む
  blendDesc.RenderTarget[0].RenderTargetWriteMask =
      D3D12_COLOR_WRITE_ENABLE_ALL;

  blendDesc.RenderTarget[0].BlendEnable = true; // ブレンドを有効化

  blendDesc.RenderTarget[0].SrcBlend =
      D3D12_BLEND_SRC_ALPHA; // 元画像の透明度を使う

  blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD; // 合成方法　(加算)

  blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;

  blendDesc.RenderTarget[0].SrcBlendAlpha =
      D3D12_BLEND_ONE; // 元画像の透明度をブレンドに反映

  blendDesc.RenderTarget[0].BlendOpAlpha =
      D3D12_BLEND_OP_ADD; // 上二つを合成(加算)

  blendDesc.RenderTarget[0].DestBlendAlpha =
      D3D12_BLEND_INV_SRC_ALPHA; // 背景の透明度は無視

  // RasterizerStateの設定
  D3D12_RASTERIZER_DESC rasterizerDesc{};

  // 裏面(時計回り)を表示しない
  rasterizerDesc.CullMode = D3D12_CULL_MODE_BACK;
  rasterizerDesc.FrontCounterClockwise = FALSE;

  // 三角形の中を塗りつぶす
  rasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;

  // shaderをcompileする
  Microsoft::WRL::ComPtr<IDxcBlob> vertexShaderBlob = dx12Core_->CompileShader(
      L"resources/shaders/Object3d.VS.hlsl", L"vs_6_0");
  assert(vertexShaderBlob != nullptr);

  Microsoft::WRL::ComPtr<IDxcBlob> geometryShaderBlob = dx12Core_->CompileShader(
      L"resources/shaders/Object3d.GS.hlsl", L"gs_6_0");
  assert(geometryShaderBlob != nullptr);

  Microsoft::WRL::ComPtr<IDxcBlob> pixelShaderBlob = dx12Core_->CompileShader(
      L"resources/shaders/Object3d.PS.hlsl", L"ps_6_0");
  assert(pixelShaderBlob != nullptr);

  // DepthStencilStateの設定
  D3D12_DEPTH_STENCIL_DESC depthStencilDesc{};

  // Depthの機能を有効化する
  depthStencilDesc.DepthEnable = true;

  // 書き込み
  depthStencilDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;

  // 比較関数はLessEqual。近ければ描画される
  depthStencilDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

  // PSOの生成
  D3D12_GRAPHICS_PIPELINE_STATE_DESC graphicsPipeLineStateDesc{};
  graphicsPipeLineStateDesc.pRootSignature =
      rootSignature_.Get();                                // RootSignature
  graphicsPipeLineStateDesc.InputLayout = inputLayoutDesc; // InputLayout
  graphicsPipeLineStateDesc.VS = {
      vertexShaderBlob->GetBufferPointer(),
      vertexShaderBlob->GetBufferSize()}; // VertexShader
  graphicsPipeLineStateDesc.GS = {
      geometryShaderBlob->GetBufferPointer(),
      geometryShaderBlob->GetBufferSize()}; // geometryShader
  graphicsPipeLineStateDesc.PS = {
      pixelShaderBlob->GetBufferPointer(),
      pixelShaderBlob->GetBufferSize()};                      // PixelShader
  graphicsPipeLineStateDesc.BlendState = blendDesc;           // BlendState
  graphicsPipeLineStateDesc.RasterizerState = rasterizerDesc; // RasterizerState
  graphicsPipeLineStateDesc.DepthStencilState = depthStencilDesc;
  graphicsPipeLineStateDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

  // 書き込むRTVの情報
  graphicsPipeLineStateDesc.NumRenderTargets = 1;
  graphicsPipeLineStateDesc.RTVFormats[0] = DXGI_FORMAT_R16G16B16A16_FLOAT;

  // 利用するトポロジ(形状)のタイプ。三角形
  graphicsPipeLineStateDesc.PrimitiveTopologyType =
      D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

  // どのように画面に色を打ち込むかの設定
  graphicsPipeLineStateDesc.SampleDesc.Count = 1;
  graphicsPipeLineStateDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

  // 実際に生成
  graphicsPipeLineState_ = nullptr;
  hr = device->CreateGraphicsPipelineState(
      &graphicsPipeLineStateDesc, IID_PPV_ARGS(&graphicsPipeLineState_));
  assert(SUCCEEDED(hr));

  // Depthを無効にしたPSOを生成
  depthStencilDesc.DepthEnable = false;
  graphicsPipeLineStateDesc.DepthStencilState = depthStencilDesc;
  
  graphicsPipeLineStateDepthDisabled_ = nullptr;
  hr = device->CreateGraphicsPipelineState(
      &graphicsPipeLineStateDesc, IID_PPV_ARGS(&graphicsPipeLineStateDepthDisabled_));
  assert(SUCCEEDED(hr));

  // 深度だけの描画の PSO。ルートシグネチャ・VS・GS・ラスタライザは上と同じ物を使い、同じ位置に深度を書く
  Microsoft::WRL::ComPtr<IDxcBlob> depthPrepassPixelShaderBlob = dx12Core_->CompileShader(
      L"resources/shaders/Object3d.DepthPrepass.PS.hlsl", L"ps_6_0");
  assert(depthPrepassPixelShaderBlob != nullptr);

  D3D12_GRAPHICS_PIPELINE_STATE_DESC depthPrepassDesc = graphicsPipeLineStateDesc;
  depthPrepassDesc.PS = {depthPrepassPixelShaderBlob->GetBufferPointer(),
                         depthPrepassPixelShaderBlob->GetBufferSize()};
  // 色は書かない
  depthPrepassDesc.BlendState = D3D12_BLEND_DESC{};
  depthPrepassDesc.NumRenderTargets = 0;
  depthPrepassDesc.RTVFormats[0] = DXGI_FORMAT_UNKNOWN;
  // 深度だけの絵（D32）に、近ければ書き込む
  depthPrepassDesc.DepthStencilState.DepthEnable = true;
  depthPrepassDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
  depthPrepassDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
  depthPrepassDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;

  depthPrepassPipelineState_ = nullptr;
  hr = device->CreateGraphicsPipelineState(
      &depthPrepassDesc, IID_PPV_ARGS(&depthPrepassPipelineState_));
  assert(SUCCEEDED(hr));
}

void Object3dRenderer::Begin() {
  Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList =
      dx12Core_->GetCommandList();

  // RootSignatureをセット
  commandList->SetGraphicsRootSignature(rootSignature_.Get());

  // PSOをセット
  commandList->SetPipelineState(graphicsPipeLineState_.Get());

  // プリミティブトポロジー(形状）をセット
  commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

  depthEnabled_ = true;
}

void Object3dRenderer::SetDepthEnable(bool enable) {
  Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList =
      dx12Core_->GetCommandList();
  
  if (enable) {
      commandList->SetPipelineState(graphicsPipeLineState_.Get());
  } else {
      commandList->SetPipelineState(graphicsPipeLineStateDepthDisabled_.Get());
  }
  depthEnabled_ = enable;
}

bool Object3dRenderer::IsRecordingPrepass() const {
  return tiledLightCuller_ && tiledLightCuller_->IsRecordingPrepass() &&
         depthEnabled_;
}

ID3D12GraphicsCommandList *Object3dRenderer::PreparePrepassCommandList() {
  ID3D12GraphicsCommandList *prepassCommandList =
      dx12Core_->GetPrepassCommandList();

  // P は毎フレーム新しく開いた列なので、そのフレームで最初に積むときだけ描画の設定を積む
  const uint64_t prepassFrame = tiledLightCuller_->GetPrepassFrame();
  if (prepassStateFrame_ != prepassFrame) {
    prepassCommandList->SetGraphicsRootSignature(rootSignature_.Get());
    prepassCommandList->SetPipelineState(depthPrepassPipelineState_.Get());
    prepassCommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    prepassStateFrame_ = prepassFrame;
  }
  return prepassCommandList;
}

void Object3dRenderer::CreateDirectionalLightData() {
  UINT size = Engine::AlignConstantBufferSize(sizeof(DirectionalLight));
  directionalLightResource_ = dx12Core_->CreateBufferResource(size);

  // データを書き込む
  directionalLightData_ = nullptr;

  // 書き込むためのアドレスを取得
  directionalLightResource_->Map(
      0, nullptr, reinterpret_cast<void **>(&directionalLightData_));

  // Lightingの色
  directionalLightData_->color = Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
  directionalLightData_->direction = Engine::Normalize(Engine::Vector3(0.0f, -1.0f, 0.0f));
  directionalLightData_->intensity = 1.0f;
  directionalLightData_->skyAmbient = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  directionalLightData_->groundAmbient = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  directionalLightData_->backRimColor = Engine::Vector4(0.0f, 0.0f, 0.0f, 0.0f);
  directionalLightData_->backRimPower = 2.5f;
  directionalLightData_->backRimDirection = Engine::Vector3(0.0f, 0.0f, -1.0f);
  directionalLightData_->debugView = 0;
}

void Object3dRenderer::CreateSkinningComputeRootSignature() {
  D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
  descriptionRootSignature.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

  D3D12_ROOT_PARAMETER rootParameters[kSkinningRootParameterCount_] = {};

  // t0: gMatrixPalette (SRV)
  D3D12_DESCRIPTOR_RANGE descriptorRangePalette[1] = {};
  descriptorRangePalette[0].BaseShaderRegister = 0;
  descriptorRangePalette[0].NumDescriptors = 1;
  descriptorRangePalette[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  descriptorRangePalette[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

  rootParameters[kSkinningRootPalette_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  rootParameters[kSkinningRootPalette_].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  rootParameters[kSkinningRootPalette_].DescriptorTable.pDescriptorRanges = descriptorRangePalette;
  rootParameters[kSkinningRootPalette_].DescriptorTable.NumDescriptorRanges = _countof(descriptorRangePalette);

  // t1: gInputVertices (SRV)
  D3D12_DESCRIPTOR_RANGE descriptorRangeInputVertices[1] = {};
  descriptorRangeInputVertices[0].BaseShaderRegister = 1;
  descriptorRangeInputVertices[0].NumDescriptors = 1;
  descriptorRangeInputVertices[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  descriptorRangeInputVertices[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

  rootParameters[kSkinningRootInputVertices_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  rootParameters[kSkinningRootInputVertices_].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  rootParameters[kSkinningRootInputVertices_].DescriptorTable.pDescriptorRanges = descriptorRangeInputVertices;
  rootParameters[kSkinningRootInputVertices_].DescriptorTable.NumDescriptorRanges = _countof(descriptorRangeInputVertices);

  // t2: gInfluences (SRV)
  D3D12_DESCRIPTOR_RANGE descriptorRangeInfluences[1] = {};
  descriptorRangeInfluences[0].BaseShaderRegister = 2;
  descriptorRangeInfluences[0].NumDescriptors = 1;
  descriptorRangeInfluences[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
  descriptorRangeInfluences[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

  rootParameters[kSkinningRootInfluences_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  rootParameters[kSkinningRootInfluences_].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  rootParameters[kSkinningRootInfluences_].DescriptorTable.pDescriptorRanges = descriptorRangeInfluences;
  rootParameters[kSkinningRootInfluences_].DescriptorTable.NumDescriptorRanges = _countof(descriptorRangeInfluences);

  // u0: gOutputVertices (UAV)
  D3D12_DESCRIPTOR_RANGE descriptorRangeOutputVertices[1] = {};
  descriptorRangeOutputVertices[0].BaseShaderRegister = 0;
  descriptorRangeOutputVertices[0].NumDescriptors = 1;
  descriptorRangeOutputVertices[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
  descriptorRangeOutputVertices[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

  rootParameters[kSkinningRootOutputVertices_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  rootParameters[kSkinningRootOutputVertices_].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  rootParameters[kSkinningRootOutputVertices_].DescriptorTable.pDescriptorRanges = descriptorRangeOutputVertices;
  rootParameters[kSkinningRootOutputVertices_].DescriptorTable.NumDescriptorRanges = _countof(descriptorRangeOutputVertices);

  // b0: gSkinningInformation (CBV)
  rootParameters[kSkinningRootInformation_].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  rootParameters[kSkinningRootInformation_].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  rootParameters[kSkinningRootInformation_].Descriptor.ShaderRegister = 0;

  descriptionRootSignature.pParameters = rootParameters;
  descriptionRootSignature.NumParameters = _countof(rootParameters);

  skinningComputeRootSignature_ = dx12Core_->CreateRootSignature(descriptionRootSignature);
}

void Object3dRenderer::CreateSkinningComputePSO() {
  CreateSkinningComputeRootSignature();

  skinningComputePipelineState_ = dx12Core_->CreateComputePipeline(skinningComputeRootSignature_, L"resources/shaders/Skinning.CS.hlsl");
}

void Object3dRenderer::CreateFogData() {
  UINT size = Engine::AlignConstantBufferSize(sizeof(FogData));
  fogResource_ = dx12Core_->CreateBufferResource(size);

  fogData_ = nullptr;
  fogResource_->Map(0, nullptr, reinterpret_cast<void **>(&fogData_));

  // デフォルト値
  fogData_->color = Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
  fogData_->nearDist = 100.0f;
  fogData_->farDist = 200.0f;
  fogData_->enabled = 0.0f;
}

} // namespace Engine