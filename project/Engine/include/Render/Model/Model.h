#pragma once
#include "Animation.h"
#include "Math/MathUtil.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <cstdint>
#include <d3d12.h>
#include <string>
#include <vector>
#include <map>
#include <wrl.h>

namespace Engine {

class ModelRenderer;
class Dx12Core;
struct SkinCluster;

class Model {

public:
  struct VertexData {
    Engine::Vector4 position;
    Engine::Vector2 texcoord;
    Engine::Vector3 normal;
  };
  struct MaterialData {
    std::string textureFilePath;
    // uint32_t textureIndex = 0;
  };

public:
  struct Node {
    Engine::QuaternionTransform transform;
    Engine::Matrix4x4 localMatrix;
    std::string name;
    std::vector<Node> children;
  };

public:
  struct VertexWeightData {
      float weight;
      uint32_t vertexIndex;
  };

  struct JointWeightData {
      Engine::Matrix4x4 inverseBindPoseMatrix;
      std::vector<VertexWeightData> vertexWeights;
  };

  struct ModelData {
    std::vector<VertexData> vertices;
    std::vector<uint32_t> indices;
    MaterialData material;
    Node rootNode;
    std::map<std::string, JointWeightData> skinClusterData;
  };

  // 頂点を囲む、軸にそろった箱（モデルの頂点の座標系）
  struct Bounds {
    Engine::Vector3 min;
    Engine::Vector3 max;
  };

public:
  struct Material {
    Engine::Vector4 color;
    int32_t enableLighting;
    float padding[3];
    Engine::Matrix4x4 uvTransform;
    float shininess;
    float environmentCoefficient;
    int32_t enableDissolve;
    float dissolveThreshold;
    float dissolveEdgeRange;
    Engine::Vector2 maskTransform;
    float dissolveNoise = 0.0f; // 距離のディゾルブで、境目を模様の画像でずらす幅（ワールドの長さ）
    Engine::Vector4 dissolveEdgeColor;
    // リムライト（縁の発光）: rgb=色, w=強度(0で無効)
    Engine::Vector4 rimColor = {0.0f, 0.0f, 0.0f, 0.0f};
    float rimPower = 3.0f; // 大きいほど縁の細い範囲だけ光る
    float backRimScale = 0.0f; // 平行光源の逆光の縁を掛ける倍率（0で無効）
    float specularScale = 1.0f; // 鏡面反射の倍率（0で鏡面反射なし）
    // ライティングなしのときの描き方: 0=中心が白く光る描き方, 1=色をそのまま出す
    float flatUnlit = 0.0f;
    // 模様の光（テクスチャの水色の所に足す光）: rgb=色, w=強さ(0で無効)
    Engine::Vector4 patternGlow = {0.0f, 0.0f, 0.0f, 0.0f};
    // 模様とみなす水色らしさ（min(緑, 青) − 赤。リニアの色）: x=光り始める値, y=光りきる値, zw=未使用
    Engine::Vector4 patternRange = {0.45f, 0.6f, 0.0f, 0.0f};
    // 傷の中心: xyz=ワールド座標, w=穴の半径（ワールドの長さ）
    Engine::Vector4 woundCenter = {0.0f, 0.0f, 0.0f, 0.0f};
    // 傷の外向きの向き: xyz=単位ベクトル, w=ひびの長さ（中心から。ワールドの長さ）
    Engine::Vector4 woundNormal = {0.0f, 1.0f, 0.0f, 0.0f};
    // 傷の面に沿った向き（ひびの向きの基準）: xyz=単位ベクトル, w=開いた割合（0で傷なし、1で開ききる）
    Engine::Vector4 woundTangent = {1.0f, 0.0f, 0.0f, 0.0f};
    // 傷から漏れる光: rgb=色, w=強さ（0で穴とひびは暗いまま）
    Engine::Vector4 woundGlow = {0.0f, 0.0f, 0.0f, 0.0f};
    // 傷の形: x=ひびの根元の太さ（ワールドの長さ）, y=縁の欠けた殻の幅（穴の半径に対する割合）, z=縁のぎざぎざの深さ（穴の半径に対する割合）, w=周りの面ににじむ光の強さ
    Engine::Vector4 woundShape = {0.0f, 0.0f, 0.0f, 0.0f};
    // 距離のディゾルブ: xyz=距離を測る点（ワールド座標）, w=この距離より近い所を消す半径（ワールドの長さ）
    Engine::Vector4 dissolveSphere = {0.0f, 0.0f, 0.0f, 0.0f};
  };

  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(ModelRenderer *modelRenderer,
                  const std::string &directorypath,
                  const std::string &filename);

  /// <summary>
  /// 頂点データから初期化（Primitive用）
  /// </summary>
  void InitializeFromVertices(ModelRenderer *modelRenderer,
                              const std::vector<VertexData> &vertices);

  /// <summary>
  /// ModelDataから直接初期化（プロシージャル・メッシュ生成用）
  /// </summary>
  void InitializeFromModelData(ModelRenderer *modelRenderer,
                              const ModelData &modelData);

  /// <summary>
  /// 描画（指定した命令の列に、頂点・テクスチャ・描画の命令を積む）
  /// </summary>
  void Draw(ID3D12GraphicsCommandList *commandList, const SkinCluster *skinCluster = nullptr);

private:
  ModelRenderer *modelRenderer_;

  Engine::Dx12Core *dx12Core_ = nullptr;

  // Objファイルのデータ
  ModelData modelData_;

  // 全頂点を囲む箱（CreateVertexData で求める）
  Bounds localBounds_{};

  /// <summary>
  /// mtlファイルを読む
  /// </summary>
  /// <param name="directoryPath"></param>
  /// <param name="filename"></param>
  /// <returns></returns>
  static MaterialData LoadMaterialTemplateFile(const std::string &directoryPath,
                                               const std::string &filename);

public:
  /// <summary>
  /// Objファイルを読む
  /// </summary>
  /// <param name="directoryPath"></param>
  /// <param name="filename"></param>
  /// <returns></returns>
  void LoadModelFile(const std::string &directoryPath,
                     const std::string &filename);

private:
  /* 頂点データ
  -----------------------------*/

  // バッファリソース
  Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_ = nullptr;

  // バッファリソース内のデータを指すポインタ
  VertexData *vertexData_ = nullptr;

  // バッファリソースの使い道を補足するバッファビュー
  D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};

  /* インデックスデータ
  -----------------------------*/
  Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_ = nullptr;
  D3D12_INDEX_BUFFER_VIEW indexBufferView_{};

  /// <summary>
  /// 頂点データを生成
  /// </summary>
  void CreateVertexData();

  /// <summary>
  /// 既定のマテリアル（白・ライティングあり）に戻す
  /// </summary>
  void ResetDefaultMaterial();

private:
  Material defaultMaterial_;

public:
  const Material &GetDefaultMaterial() const { return defaultMaterial_; }
  ID3D12Resource *GetVertexResource() const { return vertexResource_.Get(); }

private:
  Node ReadNode(aiNode *node);

public:
  const Engine::Matrix4x4 &GetRootLocalMatrix() const {
    return modelData_.rootNode.localMatrix;
  }

  const Node &GetRootNode() const { return modelData_.rootNode; }
  const ModelData &GetModelData() const { return modelData_; }
  const Bounds &GetLocalBounds() const { return localBounds_; }
};

Animation LoadAnimationFile(const std::string &directoryPath,
                            const std::string &filename);

Engine::Vector3 CalculateValue(const std::vector<KeyframeVector3> &keyframes,
                       float time);
Engine::Quaternion CalculateValue(const std::vector<KeyframeQuaternion> &keyframes,
                          float time);

} // namespace Engine