#pragma once

#include "Math/MathUtil.h"
#include <string>

namespace Engine {

class IParticleEmitter;

class ParticleEmitter {

public:
  /// <summary>
  /// パーティクルを自動発生させるスポナーを初期化します
  /// </summary>
  /// <param name="targetEmitter">パーティクルを描画する対象の実体（グループ）</param>
  /// <param name="center">エミッターの中心座標</param>
  /// <param name="halfSize">発生範囲の広さ（AABBの半分のサイズ。0なら一点から発生）</param>
  /// <param name="count">一度のタイミングで発生させるパーティクルの数</param>
  /// <param name="frequency">発生間隔（秒）。例: 1.0f なら1秒ごとに発生</param>
  /// <param name="baseVel">パーティクルの基本となる初速度</param>
  /// <param name="velRandom">初速度に加えるランダムなばらつき（±）</param>
  /// <param name="lifeMin">パーティクルの最短寿命（秒）</param>
  /// <param name="lifeMax">パーティクルの最長寿命（秒）</param>
  ParticleEmitter(IParticleEmitter* targetEmitter, const Engine::Vector3 &center, const Engine::Vector3 &halfSize,
                  int count, float frequency, const Engine::Vector3 &baseVel,
                  const Engine::Vector3 &velRandom, float lifeMin, float lifeMax);

  /// <summary>
  /// 生成間隔(frequency)に応じてパーティクル生成
  /// </summary>
  void Update();

  /// <summary>
  /// パーティクルを手動で生成
  /// </summary>
  void Emit();

  /// <summary>
  /// 色を指定して生成
  /// </summary>
  /// <param name="overrideColor">生成するパーティクルの色</param>
  void Emit(const Engine::Vector4 &overrideColor);

  void SetCenter(const Engine::Vector3 &center) { center_ = center; }

  void SetHalfSize(const Engine::Vector3 &halfSize);

  void SetCount(int count);
  void SetFrequency(float frequency);

  void SetBaseVelocity(const Engine::Vector3 &v) { baseVelocity_ = v; }
  void SetVelocityRandom(const Engine::Vector3 &v) { velocityRand_ = v; }

  void SetLifeRange(float lifeMin, float lifeMax);

  void SetColor(const Engine::Vector4 &color) { color_ = color; }

  void SetBaseScale(const Engine::Vector3 &s) { baseScale_ = s; }
  void SetScaleRandom(const Engine::Vector3 &s) { scaleRandom_ = s; }

  void SetBaseRotate(const Engine::Vector3 &r) { baseRotate_ = r; }
  void SetRotateRandom(const Engine::Vector3 &r) { rotateRandom_ = r; }
  void SetScaleVelocity(const Engine::Vector3 &sv) { scaleVelocity_ = sv; }
  void SetIsConverge(bool isConverge) { isConverge_ = isConverge; }

private:
  IParticleEmitter* targetEmitter_ = nullptr;
  Engine::Vector3 center_;   // 中心座標
  Engine::Vector3 halfSize_; // 発生範囲(AABB)
  int count_;        // 発生する数
  float frequency_;  // 発生間隔
  float frequencyTime_ = 0.0f;

  Engine::Vector3 baseVelocity_{};
  Engine::Vector3 velocityRand_{};

  float lifeMin_;
  float lifeMax_;

  Engine::Vector4 color_ = Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
  Engine::Vector3 baseScale_{1.0f, 1.0f, 1.0f};
  Engine::Vector3 scaleRandom_{};
  Engine::Vector3 baseRotate_{};
  Engine::Vector3 rotateRandom_{};
  Engine::Vector3 scaleVelocity_{};
  bool isConverge_ = false;
};

} // namespace Engine