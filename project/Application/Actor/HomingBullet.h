#pragma once
#include "Core/GameTime.h"
#include "Framework/ActorRef.h"
#include "Actor/PlayerConfig.h"
#include "Framework/BaseActor.h"
#include "Math/Vector3.h"
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include "Score/VolleyTicket.h"

namespace Engine { class Object3d; }
namespace Engine { class Object3dRenderer; }
namespace Engine { class SphereCollider; }
namespace Engine { class Collider; }
class RailCamera;

// ロックオン弾: 始まり P0・ふくらみ P1・終わり P2（狙った敵の今の位置）を通る 2 次ベジェを、決めた秒でなぞって当たる
// P0・P1 はカメラの構図から見た位置で持ち、毎フレーム今の構図の上に置き直す
class HomingBullet : public Engine::BaseActor {
public:
  HomingBullet();
  ~HomingBullet() override;

  /// <summary>
  /// ロックオン弾の初期化
  /// </summary>
  /// <param name="renderer">3D描画用レンダラー</param>
  /// <param name="camera">P0・P1 を置く構図を持つカメラ</param>
  /// <param name="localStart">始まり P0 の、構図から見た位置（右・上・前の m）</param>
  /// <param name="localBulge">ふくらみ P1 の、構図から見た位置（右・上・前の m）</param>
  /// <param name="target">狙う敵（いなければ、P0 から P1 の向きへ同じだけ進んだ所で散る）</param>
  /// <param name="flightSeconds">撃ってから届くまでの秒</param>
  /// <param name="config">ダメージ・見た目（撃つ自機が持つ値）</param>
  void Initialize(Engine::Object3dRenderer* renderer, const RailCamera* camera, const Engine::Vector3& localStart,
                  const Engine::Vector3& localBulge, Engine::BaseActor* target, float flightSeconds,
                  const HomingShotConfig& config);

  // 弾が消えたとき（着弾・散ったとき）のコールバックを設定
  void SetOnDestroyCallback(std::function<void(Engine::BaseActor*)> callback) {
    onDestroyCallback_ = std::move(callback);
  }

  // この弾の射撃の券（当たった・着いた・迎撃した・消えたときに返る）
  void SetVolleyTicket(VolleyTicket ticket) { volleyTicket_ = std::move(ticket); }

  void Update() override;
  void Draw3D() override;

  void OnCollision(Engine::Collider* other) override;

  Engine::BaseActor* GetTarget() const { return target_.Get(); }

private:
  // 入れ物へしまう前に、消えたことを知らせ、当たり判定を外し、射撃のチケットを返す
  void OnReturnToPool() override;

  std::unique_ptr<Engine::Object3d> object3d_;
  std::unique_ptr<Engine::SphereCollider> collider_;
  Engine::ActorRef<Engine::BaseActor> target_;
  Engine::ActorRef<Engine::BaseActor> originalTarget_;
  HomingShotConfig config_; // ダメージ・見た目

  // ベジェの点と進み具合
  const RailCamera* camera_ = nullptr;
  Engine::Vector3 localStart_ = {0.0f, 0.0f, 0.0f}; // P0（構図から見た位置）
  Engine::Vector3 localBulge_ = {0.0f, 0.0f, 0.0f}; // P1（構図から見た位置）
  Engine::Vector3 endPoint_ = {0.0f, 0.0f, 0.0f};   // P2（ワールド。敵がいる間は毎フレーム敵の位置で読み直す）
  float flightSeconds_ = 0.45f;             // 撃ってから届くまでの秒
  float elapsedSeconds_ = 0.0f;             // 撃ってからの秒
  static constexpr float kFrameTime_ = Engine::kFixedDeltaTime; // 1 フレームの秒数

  Engine::Object3dRenderer* renderer_ = nullptr;

  // レーザートレイル（リボン軌跡）用パラメータ
  std::vector<Engine::Vector3> trailHistory_;
  static constexpr size_t kMaxTrailPoints = 35; // トレイル履歴の保持フレーム数（約0.6秒分）

  // 消滅時コールバック
  std::function<void(Engine::BaseActor*)> onDestroyCallback_;

  // 射撃の券。返さないまま弾が消えたときは、メンバの破棄で返る
  VolleyTicket volleyTicket_;

  // ベジェの s（0〜1）の所のワールド位置
  Engine::Vector3 CalcPosition(float s) const;

  // 弾のモデルを進む向きへ回す
  void FaceDirection(const Engine::Vector3& direction);

  // 終わりの点に着いた: 敵がいればダメージを与え、着弾の演出を出して消える
  void Arrive();
};
