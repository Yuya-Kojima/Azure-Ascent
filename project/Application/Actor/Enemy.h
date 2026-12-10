#pragma once
#include "Actor/ILockOnHittable.h"
#include "Actor/IPlayerBulletHittable.h"
#include "Actor/IPlayerContact.h"
#include "Framework/BaseActor.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <functional>
#include <memory>
#include <utility>

#include "Render/Object3d/Object3d.h"
namespace Engine { class SphereCollider; }
class EnemyLights;
class RailCamera;
namespace Engine { class IParticleEmitter; }
namespace Engine { class ParticleEmitter; }
class Player;
#include "Behavior/IEnemyBehavior.h"
#include "Score/VolleyId.h"

enum class MoveType {
  Straight,
  Parallel,
  SineWave,
  Stationary,
  Fighter,
  Meteor,
  Strafe,
  Turret
};

class Enemy : public Engine::BaseActor,
              public ILockOnHittable,
              public IPlayerBulletHittable,
              public IPlayerContact {
public:
  Enemy();
  ~Enemy() override;

  void Initialize() override;
  void Update() override;
  void UpdateTransform() override;
  void Draw3D() override;

  // 今ぶつかったら自機にダメージを与えるか（倒された後は与えない）
  bool CanHitPlayer() const override { return !IsDead(); }
  // 自機に当たった。自分も自爆する
  void OnHitPlayer() override;

  // ロックオンできるか（振る舞いがあれば振る舞いが決める）
  bool CanBeLockedOn() const override {
    if (behavior_) {
      return behavior_->CanBeLockedOn();
    }
    return true;
  }

  // 自機の弾が当たった: 射撃番号を覚えてからダメージを受ける
  void OnPlayerBulletHit(int damage, int volleyId) override {
    SetLastHitVolley(volleyId);
    TakeDamage(damage);
  }

  // 画面の外でカメラの後ろに取り残されたときに消えるか
  virtual bool CanDespawnBehindCamera() const { return true; }

  // 画面内に映っているかどうかの判定（マージン付き）
  bool IsInScreen(float margin = 0.0f) const;
  // 画面の外（余白 kLeaveScreenMargin_ の外）に kLeaveScreenTime_ 秒以上続けているか
  bool HasLeftScreen() const { return offScreenTime_ >= kLeaveScreenTime_; }

  // 表示用の3Dモデルを外から渡してセットする
  virtual void SetModel(std::unique_ptr<Engine::Object3d> model) {
    model_ = std::move(model);
  }
  Engine::Object3d *GetModel() const { return model_.get(); }
  void SetBaseColor(const Engine::Vector4 &color) { baseColor_ = color; }
  const Engine::Vector4 &GetBaseColor() const { return baseColor_; }

  // 被弾したときに体を塗る色
  void SetHitFlashColor(const Engine::Vector4 &color) { hitFlashColor_ = color; }
  const Engine::Vector4 &GetHitFlashColor() const { return hitFlashColor_; }

  // ふちの光（体と、撃破時の破片にかける）。intensity = 0 でなし
  // モデルを渡した後（SetModel の後）に呼ぶこと
  void SetRimLight(const Engine::Vector3 &color, float intensity, float power);

  // 鏡面反射（ライトの白いハイライト）の倍率（体と、撃破時の破片にかける）。0 でなし
  // モデルを渡した後（SetModel の後）に呼ぶこと
  void SetSpecularScale(float scale);

  // 光る部品（目・推進器など）。体のモデルを親にするので、SetModel の後に渡すこと
  void SetLights(std::unique_ptr<EnemyLights> lights);
  EnemyLights *GetLights() const { return lights_.get(); }

  // true なら、動き方（Behavior）が決めた向きの後で、体の前（+Z）を自機へ向け直す
  void SetFacePlayer(bool facePlayer) { facePlayer_ = facePlayer; }

  Engine::SphereCollider *GetCollider() const { return collider_.get(); }

  // 移動方向・軌道のセッター/ゲッター
  void SetMoveDirection(const Engine::Vector3 &dir) { moveDirection_ = dir; }
  const Engine::Vector3 &GetMoveDirection() const { return moveDirection_; }
  void SetMoveType(MoveType type) { moveType_ = type; }
  MoveType GetMoveType() const { return moveType_; }
  void SetBehavior(std::unique_ptr<IEnemyBehavior> behavior) {
    behavior_ = std::move(behavior);
  }

  void SetCamera(const RailCamera *camera) { camera_ = camera; }
  const RailCamera *GetCamera() const { return camera_; }

  // ベースとなるカメラベクトル（RailCamera等の揺れを無視した純粋な空間軸）
  const Engine::Vector3 &GetBasePosition() const { return basePos_; }
  const Engine::Vector3 &GetBaseForward() const { return baseForward_; }
  const Engine::Vector3 &GetBaseRight() const { return baseRight_; }
  const Engine::Vector3 &GetBaseUp() const { return baseUp_; }
  // 基準の位置から、基準の右・上・前の向きへ offset だけ動かした位置
  Engine::Vector3 BaseToWorld(const Engine::Vector3 &offset) const {
    return basePos_ + baseRight_ * offset.x + baseUp_ * offset.y + baseForward_ * offset.z;
  }
  void SetSpawnOffset(const Engine::Vector3 &offset) { spawnOffset_ = offset; }
  const Engine::Vector3 &GetSpawnOffset() const { return spawnOffset_; }
  float GetAliveTime() const { return aliveTime_; }
  void SetPlayer(const Player *player) { player_ = player; }
  const Player *GetPlayer() const { return player_; }

  // ステータスのゲッター/セッター
  int GetHP() const { return hp_; }
  void SetHP(int hp) { hp_ = hp; }
  float GetSpeed() const { return speed_; }
  void SetSpeed(float speed) { speed_ = speed; }

  // ダメージを受ける処理
  virtual void TakeDamage(int damage, bool isSelfDestruct = false);

  // 死亡時のコールバック設定（boolは自爆かどうか）
  void SetOnDestroyedCallback(std::function<void(bool)> cb) {
    onDestroyedCallback_ = std::move(cb);
  }

  std::function<void(bool)> GetOnDestroyedCallback() const {
    return onDestroyedCallback_;
  }

  // 最後に当たった自機の弾の射撃番号（ロックオンの一斉射撃でなければ kNoVolleyId）
  void SetLastHitVolley(int volleyId) { lastHitVolley_ = volleyId; }
  int GetLastHitVolley() const { return lastHitVolley_; }

protected:
  // 体力を減らして被弾の点滅を始める（撃破の判定はしない）
  void ApplyDamage(int damage);
  // 被弾の点滅を frames フレームの長さで始める
  void StartHitFlash(int frames) { hitFlashTimer_ = frames; }
  // 点滅中なら残りを 1 フレーム減らして true を返す（このフレームを被弾の色で塗るか）
  bool TickHitFlash();
  bool IsHitFlashing() const { return hitFlashTimer_ > 0; }
  // 生きている時間を 1 フレーム進める・0 に戻す
  void AdvanceAliveTime();
  void ResetAliveTime() { aliveTime_ = 0.0f; }
  // 当たり判定の半径・有効かどうか（当たり判定がなければ何もしない）
  void SetColliderRadius(float radius);
  void SetColliderEnabled(bool isEnabled);
  // 撃破の知らせ（SetOnDestroyedCallback で渡された関数）を呼ぶ
  void NotifyDestroyed(bool isSelfDestruct);

private:
  // 体の前（+Z）を自機の位置へ向ける（左右の向きと上下の傾き）
  void FacePlayer();

  static constexpr int kHitFlashFrames_ = 5; // 被弾したときに点滅するフレーム数

  std::unique_ptr<Engine::Object3d> model_;
  std::unique_ptr<Engine::SphereCollider> collider_;
  // 光る部品（ない敵は nullptr）。model_ を親にするので、model_ より後に宣言して先に破棄する
  std::unique_ptr<EnemyLights> lights_;

  int hp_ = 3;          // 体力
  float speed_ = 0.5f;  // 移動速度
  Engine::Vector3 moveDirection_ = {
      0.0f, 0.0f,
      -1.0f}; // 進行方向ベクトル（デフォルトはワールドZマイナス方向）
  MoveType moveType_ = MoveType::Straight;
  std::unique_ptr<IEnemyBehavior> behavior_;
  const RailCamera *camera_ = nullptr;
  const Player *player_ = nullptr;
  bool facePlayer_ = false; // 動き方の向きの後で、自機へ向け直すか
  static constexpr float kLeaveScreenMargin_ = 50.0f; // 画面の外とみなす余白（ピクセル）
  static constexpr float kLeaveScreenTime_ = 1.0f;    // 画面から去ったとみなす、画面の外に続けている時間（秒）
  float offScreenTime_ = 0.0f;                        // 画面の外に続けている時間（秒）
  Engine::Vector3 spawnOffset_ = {0.0f, 0.0f, 0.0f};
  float aliveTime_ = 0.0f;

  // 直前の1フレームで動いた量（撃破時に、破片へ勢いを引き継ぐために保存しておく）
  // CalculateVelocityForCollision は呼ぶたびに前の位置を上書きするので、撃破時に呼び直すと 0 になる
  Engine::Vector3 frameMovement_ = {0.0f, 0.0f, 0.0f};

  // 毎フレーム更新される基準座標群
  Engine::Vector3 basePos_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 baseForward_ = {0.0f, 0.0f, 1.0f};
  Engine::Vector3 baseRight_ = {1.0f, 0.0f, 0.0f};
  Engine::Vector3 baseUp_ = {0.0f, 1.0f, 0.0f};

  // --- 演出用パラメータ ---
  int hitFlashTimer_ = 0;                        // 被弾時の点滅タイマー
  Engine::Vector4 baseColor_ = {1.0f, 1.0f, 1.0f, 1.0f}; // 基本色
  Engine::Vector4 hitFlashColor_ = {1.0f, 0.0f, 0.0f, 1.0f}; // 被弾時の色

  // ふちの光（撃破時の破片に引き継ぐために持っておく）
  Engine::Vector3 rimColor_ = {0.0f, 0.0f, 0.0f};
  float rimIntensity_ = 0.0f;
  float rimPower_ = 3.0f;
  // 鏡面反射の倍率（撃破時の破片に引き継ぐために持っておく）
  float specularScale_ = 1.0f;

  std::function<void(bool)> onDestroyedCallback_ = nullptr;

  int lastHitVolley_ = kNoVolleyId;
};
