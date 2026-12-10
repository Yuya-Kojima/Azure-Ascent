#pragma once
#include "Camera/CameraForGPU.h"
#include "Core/ConstantBufferHandle.h"
#include "Core/Dx12Core.h"
#include "Math/MathUtil.h"
#include "Model/Model.h"
#include <d3d12.h>
#include <stdint.h>
#include <string>
#include <wrl.h>

namespace Engine {

class Dx12Core;

class Object3dRenderer;

class ICamera;
struct SkinCluster;

class Object3d {

  struct TransformationMatrix {
    Engine::Matrix4x4 WVP;
    Engine::Matrix4x4 World;
    Engine::Matrix4x4 WorldInverseTranspose;
  };

public:
  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(Object3dRenderer *object3dRenderer);

  /// <summary>
  /// 更新
  /// </summary>
  void Update();

  /// <summary>
  /// 描画。3D の描画の列（B）に積み、深度だけの描画を記録中なら P にも同じ物を積む
  /// </summary>
  void Draw();

private:
  /// <summary>
  /// 指定した命令の列に、ルートの設定（0〜11）とモデルの描画を積む
  /// </summary>
  void RecordDraw(ID3D12GraphicsCommandList *commandList);

  Object3dRenderer *object3dRenderer_ = nullptr;

  Engine::Dx12Core *dx12Core_ = nullptr;

  Model *model_ = nullptr;
  SkinCluster *skinCluster_ = nullptr;

public:
  Model *GetModel() const { return model_; }

  void SetModel(const std::string &filePath);

  void SetModel(Model *model) { model_ = model; }
  
  const std::string& GetModelPath() const { return modelFilePath_; }

  void SetSkinCluster(SkinCluster *skinCluster) { skinCluster_ = skinCluster; }

private:
  /* 座標変換行列データ
  -----------------------------*/
  // 定数バッファの置き場から借りた枠
  Engine::ConstantBufferHandle transformationMatrixBuffer_;

  // バッファリソース内のデータを指すポインタ
  TransformationMatrix *transformationMatrixData_ = nullptr;

  /// <summary>
  /// 座標変換行列データを生成
  /// </summary>
  void CreateTransformationMatrixData();

  /* 鏡面反射用データ
  -----------------------------*/
  // 定数バッファの置き場から借りた枠
  Engine::ConstantBufferHandle cameraForGPUBuffer_;

  // バッファリソース内のデータを指すポインタ
  CameraForGPU *cameraForGPUData_ = nullptr;

  /// <summary>
  /// カメラデータを生成
  /// </summary>
  void CreateCameraForGPUData();

  /* マテリアルデータ
----------------------------*/

  // 定数バッファの置き場から借りた枠
  Engine::ConstantBufferHandle materialBuffer_;

  // バッファリソース内のデータを指すポインタ
  Model::Material *materialData_ = nullptr;

  /// <summary>
  /// マテリアルデータを作成
  /// </summary>
  void CreateMaterialData();

private:
  Engine::Transform transform_{
      {1.0f, 1.0f, 1.0f},
      {0.0f, 0.0f, 0.0f},
      {0.0f, 0.0f, 0.0f},
  };
  Engine::Quaternion rotationQuaternion_{0.0f, 0.0f, 0.0f, 1.0f};
  bool useRotationQuaternion_ = false; // true の間は transform_.rotate の代わりに rotationQuaternion_ で回す

  Animation currentAnimation_;
  float animationTime_ = 0.0f;
  bool isPlayingAnimation_ = false;

public:
  void PlayAnimation(const Animation& animation) {
      currentAnimation_ = animation;
      animationTime_ = 0.0f;
      isPlayingAnimation_ = true;
  }

  // scale
  Engine::Vector3 GetScale() const { return transform_.scale; }

  void SetScale(const Engine::Vector3 &scale) { transform_.scale = scale; }

  // rotation
  Engine::Vector3 GetRotation() const { return transform_.rotate; }

  void SetRotation(const Engine::Vector3 &rotate) { transform_.rotate = rotate; }

  /// <summary>
  /// 回転をクォータニオンで渡す（ClearRotationQuaternion を呼ぶまで、角度の回転より優先する）
  /// </summary>
  void SetRotationQuaternion(const Engine::Quaternion &rotate) {
    rotationQuaternion_ = rotate;
    useRotationQuaternion_ = true;
  }

  /// <summary>
  /// 角度の回転に戻す
  /// </summary>
  void ClearRotationQuaternion() { useRotationQuaternion_ = false; }

  /// <summary>
  /// 拡大・回転・位置の行列（親を掛ける前。クォータニオンを渡していればそれで回す）
  /// </summary>
  Engine::Matrix4x4 MakeTransformMatrix() const {
    return useRotationQuaternion_
               ? Engine::MakeAffineMatrix(transform_.scale, rotationQuaternion_, transform_.translate)
               : Engine::MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
  }

  // translation
  Engine::Vector3 GetTranslation() const { return transform_.translate; }

  void SetTranslation(const Engine::Vector3 &translate) {
    transform_.translate = translate;
  }

  Engine::Vector4 GetColor() const {
    return materialData_ ? materialData_->color : Engine::Vector4(1, 1, 1, 1);
  }

  void SetColor(const Engine::Vector4 &color) {
    if (materialData_) {
      materialData_->color = color;
    }
  }

  void SetAlpha(float a) {
    if (materialData_) {
      materialData_->color.w = a;
    }
  }

  /// テクスチャ座標の変換（拡大すると、テクスチャを繰り返し貼る）
  void SetUVTransform(const Engine::Matrix4x4 &uvTransform) {
    if (materialData_) {
      materialData_->uvTransform = uvTransform;
    }
  }
  Engine::Matrix4x4 GetUVTransform() const {
    return materialData_ ? materialData_->uvTransform : Engine::MakeIdentity4x4();
  }

  bool GetEnableLighting() const {
    return materialData_ ? (materialData_->enableLighting != 0) : true;
  }

  void SetEnableLighting(bool enable) {
    if (materialData_) {
      materialData_->enableLighting = enable ? 1 : 0;
    }
  }

  /// <summary>
  /// ライティングなしのときに、色をそのまま出すか（false で中心が白く光る描き方）
  /// </summary>
  void SetFlatUnlit(bool flat) {
    if (materialData_) {
      materialData_->flatUnlit = flat ? 1.0f : 0.0f;
    }
  }

  float GetEnvironmentCoefficient() const {
    return materialData_ ? materialData_->environmentCoefficient : 0.0f;
  }

  void SetEnvironmentCoefficient(float coefficient) {
    if (materialData_) {
      materialData_->environmentCoefficient = coefficient;
    }
  }

  /// <summary>
  /// 鏡面反射の鋭さ（大きいほどハイライトが小さくなり、実質消える）
  /// </summary>
  void SetShininess(float shininess) {
    if (materialData_) {
      materialData_->shininess = shininess;
    }
  }

  /// <summary>
  /// リムライト（縁の発光）の設定。intensity=0で無効
  /// </summary>
  void SetRimLight(const Engine::Vector3 &color, float intensity, float power = 3.0f) {
    if (materialData_) {
      materialData_->rimColor = {color.x, color.y, color.z, intensity};
      materialData_->rimPower = power;
    }
  }

  /// <summary>
  /// 平行光源の逆光の縁をどれだけ受けるか。0で受けない
  /// </summary>
  void SetBackRimScale(float scale) {
    if (materialData_) {
      materialData_->backRimScale = scale;
    }
  }

  /// <summary>
  /// 鏡面反射の倍率。0で鏡面反射なし
  /// </summary>
  void SetSpecularScale(float scale) {
    if (materialData_) {
      materialData_->specularScale = scale;
    }
  }

  float GetSpecularScale() const {
    return materialData_ ? materialData_->specularScale : 1.0f;
  }

  /// <summary>
  /// 模様の光。テクスチャの水色らしさ（min(緑, 青) − 赤）が rangeLow〜rangeHigh で 0〜1 になる所に、色 × 強さの光を足す。強さ0で無効
  /// </summary>
  void SetPatternGlow(const Engine::Vector3 &color, float strength, float rangeLow,
                      float rangeHigh) {
    if (materialData_) {
      materialData_->patternGlow = {color.x, color.y, color.z, strength};
      materialData_->patternRange = {rangeLow, rangeHigh, 0.0f, 0.0f};
    }
  }

  /// <summary>
  /// 傷（宝石が割れたような丸い穴と、放射状のひび）。長さはすべてワールドの長さ
  /// </summary>
  struct Wound {
    Engine::Vector3 center{};                  // 穴の中心
    Engine::Vector3 normal = {0.0f, 1.0f, 0.0f};  // 外向き（単位ベクトル）
    Engine::Vector3 tangent = {1.0f, 0.0f, 0.0f}; // 面に沿った向き（ひびの向きの基準。単位ベクトル）
    float radius = 0.0f;               // 穴の半径
    float crackLength = 0.0f;          // ひびの長さ（中心から）
    float crackWidth = 0.0f;           // ひびの根元の太さ
    float rimWidth = 0.0f;             // 縁の欠けた殻の幅（半径に対する割合）
    float rimJag = 0.0f;               // 縁のぎざぎざの深さ（半径に対する割合）
    float open = 0.0f;                 // 開いた割合（0で傷なし、1で開ききる）
    Engine::Vector3 glowColor{};               // 漏れる光の色
    float glow = 0.0f;                 // 漏れる光の強さ（0で穴とひびは暗いまま）
    float spill = 0.0f;                // 穴の周りの面ににじむ光の強さ
  };

  void SetWound(const Wound &wound) {
    if (materialData_) {
      materialData_->woundCenter = {wound.center.x, wound.center.y,
                                   wound.center.z, wound.radius};
      materialData_->woundNormal = {wound.normal.x, wound.normal.y,
                                   wound.normal.z, wound.crackLength};
      materialData_->woundTangent = {wound.tangent.x, wound.tangent.y,
                                    wound.tangent.z, wound.open};
      materialData_->woundGlow = {wound.glowColor.x, wound.glowColor.y,
                                 wound.glowColor.z, wound.glow};
      materialData_->woundShape = {wound.crackWidth, wound.rimWidth,
                                  wound.rimJag, wound.spill};
    }
  }

  /// <summary>
  /// ディゾルブエフェクトの有効/無効を切り替える
  /// </summary>
  /// <param name="enable">trueで有効、falseで無効</param>
  void SetEnableDissolve(bool enable) {
    if (materialData_) {
      materialData_->enableDissolve = enable ? kDissolveMask : 0;
    }
  }

  /// <summary>
  /// 点からの距離で消すディゾルブにする。点から radius より近い所が消え、
  /// radius から edgeRange（SetDissolveEdgeRange、ワールドの長さ）までが境目として光る
  /// </summary>
  /// <param name="center">距離を測る点（ワールド座標）</param>
  /// <param name="radius">消す半径（ワールドの長さ）</param>
  /// <param name="noise">境目を模様の画像でずらす幅（ワールドの長さ）</param>
  void SetDissolveSphere(const Engine::Vector3& center, float radius, float noise) {
    if (materialData_) {
      materialData_->enableDissolve = kDissolveSphere;
      materialData_->dissolveSphere = {center.x, center.y, center.z, radius};
      materialData_->dissolveNoise = noise;
    }
  }

  /// <summary>
  /// ディゾルブの進行度を設定する
  /// </summary>
  /// <param name="threshold">0.0f（完全表示）～ 1.0f（完全消失）</param>
  void SetDissolveThreshold(float threshold) {
    if (materialData_) {
      materialData_->dissolveThreshold = threshold;
    }
  }

  /// <summary>
  /// ディゾルブのエッジの太さを設定する
  /// </summary>
  /// <param name="range">エッジの太さ（例: 0.05f）</param>
  void SetDissolveEdgeRange(float range) {
    if (materialData_) {
      materialData_->dissolveEdgeRange = range;
    }
  }

  /// <summary>
  /// ディゾルブのエッジの色を設定する
  /// </summary>
  /// <param name="color">RGBAカラー</param>
  void SetDissolveEdgeColor(const Engine::Vector4& color) {
    if (materialData_) {
      materialData_->dissolveEdgeColor = color;
    }
  }

  /// <summary>
  /// ディゾルブに使用するマスク画像のファイルパスを設定する
  /// </summary>
  /// <param name="path">画像ファイルパス</param>
  void SetMaskTexturePath(const std::string& path);

  /// <summary>
  /// マスク画像のUVスクロール量を設定する
  /// </summary>
  /// <param name="transform">UVの移動量（X, Y）</param>
  void SetMaskTransform(Engine::Vector2 transform) {
    if (materialData_) {
      materialData_->maskTransform = transform;
    }
  }

private:
  // enableDissolve の値（Common.hlsli の kDissolveMask・kDissolveSphere と同じ）
  static constexpr int32_t kDissolveMask = 1;   // 模様の画像としきい値で消す
  static constexpr int32_t kDissolveSphere = 2; // 点からの距離で消す

  std::string maskTexturePath_ = "resources/noise0.png";
  std::string modelFilePath_ = "";

private:
  const ICamera *camera_ = nullptr;

  const Object3d *parent_ = nullptr;
  Engine::Matrix4x4 worldMatrix_{};

public:
  void SetCamera(const ICamera *camera) { this->camera_ = camera; }

  void SetParent(const Object3d *parent) { parent_ = parent; }
  const Object3d *GetParent() const { return parent_; }
  const Engine::Matrix4x4& GetWorldMatrix() const { return worldMatrix_; }
};

} // namespace Engine