#pragma once
#include "Actor/IClearedByBoss.h"
#include "Actor/ILockOnHittable.h"
#include "Actor/IPlayerBulletHittable.h"
#include "Actor/IPlayerContact.h"
#include "Framework/BaseActor.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include <string>
#include <memory>
#include <vector>

class Player;
namespace Engine { class Object3d; }
namespace Engine { class Object3dRenderer; }
namespace Engine { class SphereCollider; }

enum class EnemyBulletType {
  NormalDestructible, // 通常ショットで破壊可能
  LockOnDestructible, // ロックオン可能
  Indestructible      // 破壊不可
};

class EnemyBullet : public Engine::BaseActor,
                    public ILockOnHittable,
                    public IPlayerBulletHittable,
                    public IPlayerContact,
                    public IClearedByBoss {
public:
  /// <summary>
  /// 弾 1 種類ぶんの見た目と強さ
  /// </summary>
  struct Look {
    Engine::Vector3 scale;              // 見た目の大きさ（ロックオンで壊せる弾は結晶の大きさ）
    Engine::Vector4 color;              // 色（自己発光）
    float colliderRadius;       // 当たりの半径（m）
    int hp;                     // 壊れるまでの HP
    Engine::Vector4 explodeColor;       // 壊れたときの爆発の色

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("scale", scale);
      visit("color", color);
      visit("colliderRadius", colliderRadius);
      visit("hp", hp);
      visit("explodeColor", explodeColor);
    }
  };

  /// <summary>
  /// 敵の弾の調整値（resources/config/EnemyBulletConfig.json）。すべての敵の弾で共有する
  /// </summary>
  struct Config {
    Look normal = {{1.8f, 1.8f, 1.8f}, {4.0f, 1.8f, 0.2f, 1.0f}, 1.4f, 1, {1.0f, 0.5f, 0.0f, 1.0f}};       // 通常ショットで壊せる弾
    Look lockOn = {{2.6f, 2.6f, 3.8f}, {0.8f, 3.5f, 6.0f, 1.0f}, 2.2f, 1, {0.2f, 0.8f, 1.0f, 1.0f}};       // ロックオンで壊せる結晶
    Look indestructible = {{3.5f, 3.5f, 3.5f}, {2.0f, 0.6f, 6.0f, 1.0f}, 2.8f, 9999, {0.0f, 0.0f, 1.0f, 1.0f}}; // 壊せない弾
    int lifeFrames = 1800;               // 撃ってから必ず消えるフレーム数
    float despawnDistance = 300.0f;      // 自機からこの距離より離れたら消える（m）
    // ロックオンで壊せる弾（誘導弾）の動き
    int missileHoldFrames = 15;          // 撃ち出す前に止まってためるフレーム数
    float missileBrake = 0.85f;          // 展開中に 1 フレームごとに速さに掛ける割合
    float missileFall = 0.01f;           // 展開中に 1 フレームごとに下へ足す速さ（m/フレーム）
    float missileBurstSpeed = 2.0f;      // 撃ち出したときの速さ（m/フレーム）
    float missileSpeed = 1.2f;           // 自機を追うときの速さ（m/フレーム）
    float missileStartHoming = 0.02f;    // 撃ち出したときの、自機へ向きを寄せる割合
    float missileHomingGain = 0.008f;    // 1 フレームごとに、向きを寄せる割合に足す量
    float missileMaxHoming = 0.12f;      // 向きを寄せる割合のいちばん大きな値
    float missileGiveUpDistance = 40.0f; // 自機とすれ違ったとき、この距離より近ければ追うのをやめる（m）
    Engine::Vector4 missileMuzzleColor = {1.0f, 1.0f, 1.0f, 1.0f}; // 撃ち出したときの輪の色
    float missileSpinSpeed = 0.2f;       // 結晶が回る速さ（rad/フレーム）
    float trailHeadWidth = 2.6f;         // 軌跡の弾のすぐ後ろの太さ（m）
    float trailTailWidth = 0.3f;         // 軌跡の末尾の太さ（m）
    Engine::Vector3 trailColor = {0.6f, 2.8f, 5.5f}; // 軌跡の色（末尾へ向かって透明にする）

    template <class Visitor> void Visit(Visitor &&visit) {
      normal.Visit([&visit](const std::string &key, auto &value) { visit("normal." + key, value); });
      lockOn.Visit([&visit](const std::string &key, auto &value) { visit("lockOn." + key, value); });
      indestructible.Visit([&visit](const std::string &key, auto &value) { visit("indestructible." + key, value); });
      visit("lifeFrames", lifeFrames);
      visit("despawnDistance", despawnDistance);
      visit("missileHoldFrames", missileHoldFrames);
      visit("missileBrake", missileBrake);
      visit("missileFall", missileFall);
      visit("missileBurstSpeed", missileBurstSpeed);
      visit("missileSpeed", missileSpeed);
      visit("missileStartHoming", missileStartHoming);
      visit("missileHomingGain", missileHomingGain);
      visit("missileMaxHoming", missileMaxHoming);
      visit("missileGiveUpDistance", missileGiveUpDistance);
      visit("missileMuzzleColor", missileMuzzleColor);
      visit("missileSpinSpeed", missileSpinSpeed);
      visit("trailHeadWidth", trailHeadWidth);
      visit("trailTailWidth", trailTailWidth);
      visit("trailColor", trailColor);
    }
  };

  /// <summary>
  /// 調整値をファイルから読む（これから撃つ弾から効く）
  /// </summary>
  static void LoadConfig();

  /// <summary>
  /// 調整値の ImGui（保存・読み直しのボタンつき）
  /// </summary>
  static void DrawConfigImGui();

  EnemyBullet();
  ~EnemyBullet() override;

  void Initialize(Engine::Object3dRenderer* renderer, const Engine::Vector3& startPos, const Engine::Vector3& velocity, const Player* player, EnemyBulletType type = EnemyBulletType::NormalDestructible);

  /// <summary>
  /// 入れ物から弾を 1 発取り出して撃つ（ActorManager に登録する）
  /// </summary>
  /// <param name="swarmWaitFrames">誘導弾が展開してから撃ち出されるまでのフレーム数（誘導弾のときだけ使う）</param>
  static void Spawn(const Engine::Vector3& startPos, const Engine::Vector3& velocity, const Player* player,
                    EnemyBulletType type = EnemyBulletType::NormalDestructible, int swarmWaitFrames = 0);
  
  void Update() override;
  void Draw3D() override;
  void Explode(); // 破壊エフェクトを伴って消滅する

  // 今ぶつかったら自機にダメージを与えるか（壊れた後は与えない）
  bool CanHitPlayer() const override { return !isDead_; }
  // 自機に当たった。弾は消える
  void OnHitPlayer() override { isDead_ = true; }

  // ロックオンできるのは、ロックオン可能弾（ボスのミサイルなど）だけ
  bool CanBeLockedOn() const override { return type_ == EnemyBulletType::LockOnDestructible; }
  // 自機の弾が当たった: ダメージを受け、HP が尽きたら壊れる（破壊不可弾は壊れない）
  void OnPlayerBulletHit(int damage, int volleyId) override;

  // ボスの形態変化が始まった: その場で消える
  void OnBossTransition() override { isDead_ = true; }
  // ボスが撃破された: 誘爆して消える
  void OnBossDefeated() override { Explode(); }

  EnemyBulletType GetBulletType() const { return type_; }
  void SetBulletType(EnemyBulletType type) { type_ = type; }
  void SetSwarmWait(int frames) { swarmWaitFrames_ = frames; }

private:
  // 入れ物へしまう前に、当たり判定を外す
  void OnReturnToPool() override;
  // 種類 type の見た目と強さ
  static const Look &GetLook(EnemyBulletType type);

  static Config config_; // すべての敵の弾で共有する調整値
  // 見た目と transform を direction（+Z が前）へ向ける。長さがほぼ 0 なら向きを変えない
  void FaceDirection(const Engine::Vector3 &direction);

  std::unique_ptr<Engine::Object3d> object3d_;
  std::unique_ptr<Engine::Object3d> crystalObject_; // 自転用子オブジェクト（進行軸と自転軸の分離）
  std::unique_ptr<Engine::SphereCollider> collider_;
  Engine::Vector3 velocity_ = {0.0f, 0.0f, 0.0f};
  float rollAngle_ = 0.0f; // 自転角（Roll軸）
  int lifeTimer_ = 0;
  int hp_ = 1;
  Engine::Object3dRenderer* renderer_ = nullptr;
  const Player* player_ = nullptr;
  EnemyBulletType type_ = EnemyBulletType::NormalDestructible;

  // 誘導弾用パラメータ
  float homingStrength_ = 0.0f;
  int aliveFrames_ = 0;
  int swarmWaitFrames_ = 0;

  // トレイル（リボン軌跡）用パラメータ
  std::vector<Engine::Vector3> trailHistory_;
  static constexpr size_t kMaxTrailPoints = 150; // 軌跡を保持するフレーム数（約2.5秒分）
};
