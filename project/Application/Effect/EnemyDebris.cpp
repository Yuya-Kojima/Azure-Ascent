#include "EnemyDebris.h"
#include "Core/GameTime.h"
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include "Render/Renderer/Object3dRenderer.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr int kDebrisPieceCount = 6;
constexpr float kPieceScaleRatio = 0.175f;
constexpr float kMinBrightness = 0.85f;
constexpr float kMaxBrightness = 1.25f;
constexpr float kMinScaleJitter = 0.7f;
constexpr float kMaxScaleJitter = 1.3f;
constexpr float kMinInitialVelY = -0.2f;
constexpr float kMaxInitialVelY = 1.3f;
constexpr float kMinInitialSpeed = 12.0f;
constexpr float kMaxInitialSpeed = 28.0f;
constexpr float kMaxAngularSpeed = 12.0f;
constexpr float kFadeOutSeconds = 0.15f;
constexpr float kGravity = -35.0f;
constexpr float kHorizontalDrag = 0.96f;
} // namespace

EnemyDebris::EnemyDebris(Engine::Object3dRenderer *renderer, const Engine::Vector3 &centerPos,
                         const Engine::Vector3 &enemyScale, const Engine::Vector4 &color) {
  if (!renderer) {
    return;
  }

  pieces_.reserve(kDebrisPieceCount);

  // 破片の基本サイズ
  Engine::Vector3 pieceBaseScale = {
      enemyScale.x * kPieceScaleRatio,
      enemyScale.y * kPieceScaleRatio,
      enemyScale.z * kPieceScaleRatio
  };

  for (int i = 0; i < kDebrisPieceCount; ++i) {
    Piece piece;
    piece.model = std::make_unique<Engine::Object3d>();
    piece.model->Initialize(renderer);
    piece.model->SetModel("__builtin_box"); // 汎用ボックスメッシュ

    // 敵のカラーをベースに、破片ごとにわずかな明度差をつけて立体感を出す
    float brightness = Engine::RandomFloat(kMinBrightness, kMaxBrightness);
    Engine::Vector4 pieceColor = {
        (std::min)(color.x * brightness, 1.0f),
        (std::min)(color.y * brightness, 1.0f),
        (std::min)(color.z * brightness, 1.0f),
        1.0f
    };
    piece.model->SetColor(pieceColor);

    // 少しバラつかせた破片サイズ
    float scaleJitter = Engine::RandomFloat(kMinScaleJitter, kMaxScaleJitter);
    piece.baseScale = {
        pieceBaseScale.x * scaleJitter,
        pieceBaseScale.y * scaleJitter,
        pieceBaseScale.z * scaleJitter
    };
    piece.position = centerPos;

    // 放射状のランダム初速（爆発的に四方に弾け飛ぶ）
    float vx = Engine::RandomFloat(-1.0f, 1.0f);
    float vy = Engine::RandomFloat(kMinInitialVelY, kMaxInitialVelY); // やや上向き
    float vz = Engine::RandomFloat(-1.0f, 1.0f);
    float speed = Engine::RandomFloat(kMinInitialSpeed, kMaxInitialSpeed); // 12 〜 28 m/s
    piece.velocity = {vx * speed, vy * speed, vz * speed};

    // ランダムな回転角と回転速度（激しくタンブリング）
    piece.rotation = {
        Engine::RandomFloat(0.0f, Engine::kTwoPi),
        Engine::RandomFloat(0.0f, Engine::kTwoPi),
        Engine::RandomFloat(0.0f, Engine::kTwoPi)
    };
    piece.angularVelocity = {
        Engine::RandomFloat(-kMaxAngularSpeed, kMaxAngularSpeed),
        Engine::RandomFloat(-kMaxAngularSpeed, kMaxAngularSpeed),
        Engine::RandomFloat(-kMaxAngularSpeed, kMaxAngularSpeed)
    };

    // 生成直後の初フレームでワールド原点(0,0,0)に描画されないよう、即座に敵の位置で初期行列を確定
    piece.model->SetTranslation(piece.position);
    piece.model->SetRotation(piece.rotation);
    piece.model->SetScale(piece.baseScale);
    piece.model->Update();

    pieces_.push_back(std::move(piece));
  }
}

void EnemyDebris::Initialize() {
  // 初期化時は特になし
}

void EnemyDebris::Update() {
  const float dt = Engine::kFixedDeltaTime;
  lifeTimer_ -= dt;
  if (lifeTimer_ <= 0.0f) {
    Destroy();
    return;
  }

  // 終盤（残り0.15秒以下）で縮小フェードアウト
  float scaleFactor = 1.0f;
  if (lifeTimer_ < kFadeOutSeconds) {
    scaleFactor = lifeTimer_ / kFadeOutSeconds;
  }

  for (auto &piece : pieces_) {
    // 物理移動（初速＋空気抵抗＋重力）
    piece.velocity.y += kGravity * dt;
    piece.velocity.x *= kHorizontalDrag;
    piece.velocity.z *= kHorizontalDrag;

    piece.position.x += piece.velocity.x * dt;
    piece.position.y += piece.velocity.y * dt;
    piece.position.z += piece.velocity.z * dt;

    // 回転
    piece.rotation.x += piece.angularVelocity.x * dt;
    piece.rotation.y += piece.angularVelocity.y * dt;
    piece.rotation.z += piece.angularVelocity.z * dt;

    if (piece.model) {
      piece.model->SetTranslation(piece.position);
      piece.model->SetRotation(piece.rotation);
      piece.model->SetScale({
          piece.baseScale.x * scaleFactor,
          piece.baseScale.y * scaleFactor,
          piece.baseScale.z * scaleFactor
      });
      piece.model->Update();
    }
  }
}

void EnemyDebris::Draw3D() {
  for (auto &piece : pieces_) {
    if (piece.model) {
      piece.model->Draw();
    }
  }
}
