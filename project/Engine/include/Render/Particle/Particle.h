#pragma once
#include "Math/Transform.h"
#include "Math/Vector3.h"
#include <random>

namespace Engine {

struct Particle {
  Engine::Transform transform;
  Engine::Vector3 velocity;
  Engine::Vector4 color;
  float lifeTime;
  float currentTime;
};

// Compute Shader用（GPUパーティクル用）の構造体。Particle.CS.hlsl と同じ並び
struct ParticleCS {
  Engine::Vector3 translate;
  float weight; // 重さ
  Engine::Vector3 scale;
  float padding2;
  Engine::Vector3 rotate;
  float lifeTime;
  Engine::Vector3 velocity;
  float currentTime;
  Engine::Vector4 color; // 今の色
  Engine::Vector3 scaleVelocity;
  float scaleEndRate; // 寿命の終わりの大きさの倍率
  Engine::Vector3 startScale; // 生まれたときの大きさ
  float fadeStart; // 薄くなり始める寿命の割合（0〜1）
  Engine::Vector3 colorStart; // 生まれたときの色
  float padding4;
  Engine::Vector3 colorEnd; // 寿命の終わりの色
  float padding5;
  Engine::Vector3 rotateVelocity; // 回る速さ（ラジアン/秒）
  float padding6;
};

struct Emitter {
  Engine::Transform transform; // エミッターのtransform
  uint32_t count;      // 発生する数
  float frequency;     // 発生頻度
  float frequencyTime;
};

// GPU Particle用のエミッター構造体
struct EmitterSphere {
  Engine::Vector3 translate;   // 位置
  float radius;        // 射出半径
  uint32_t count;      // 射出数
  float frequency;     // 射出間隔
  float frequencyTime; // 射出間隔調整用時間
  uint32_t emit;       // 射出許可
};

} // namespace Engine