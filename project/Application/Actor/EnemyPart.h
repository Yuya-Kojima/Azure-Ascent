#pragma once
#include "Core/GameTime.h"
#include "Actor/Enemy.h"
#include "Math/Matrix4x4.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"

class IEnemyPartOwner;

/// <summary>
/// 持ち主に付いて動く部品の敵。持ち主の行列 × 自分の位置で毎フレーム置く
/// 画面の外やカメラの後ろでも消えず、持ち主と一緒に消える
/// </summary>
class EnemyPart : public Enemy {
public:
  // 部品の役
  enum class Role {
    Balloon,  // 気嚢
    Turret,   // 砲座（自機を撃つ）
    Thruster, // 推進器
    Core      // 大蛇の光る節（溜めの間だけ撃てる）
  };

  /// <summary>
  /// 部品の調整値（resources/config/EnemyPartConfig.json）。砦と大蛇のすべての部品で共有する
  /// </summary>
  struct Config {
    int hp = 1;                     // 壊れるまでの HP
    float fireInterval = 2.0f;      // 砲座が撃つ間隔（秒）
    float firstShotDelay = 1.0f;    // 撃ってよくなってから初めの 1 発までの秒数
    float maxShotDistance = 280.0f; // 撃つのは自機からこの距離より近いときだけ（m）
    float minFairDistance = 60.0f;  // 撃つのは自機よりこの距離以上前にいるときだけ（m）
    float bulletSpeed = 1.3f;       // 撃つ弾の速さ（m/フレーム）

    template <class Visitor> void Visit(Visitor &&visit) {
      visit("hp", hp);
      visit("fireInterval", fireInterval);
      visit("firstShotDelay", firstShotDelay);
      visit("maxShotDistance", maxShotDistance);
      visit("minFairDistance", minFairDistance);
      visit("bulletSpeed", bulletSpeed);
    }
  };

  /// <summary>
  /// 調整値をファイルから読む（これから出る部品から効く）
  /// </summary>
  static void LoadConfig();

  /// <summary>
  /// 調整値の ImGui（保存・読み直しのボタンつき）
  /// </summary>
  static void DrawConfigImGui();

  // 部品 1 個の決まり（役・持ち主の中の位置・半分の大きさ m・色）
  struct Spec {
    Role role;
    Engine::Vector3 localPosition;
    Engine::Vector3 halfSize;
    Engine::Vector4 color;
  };

  EnemyPart();
  ~EnemyPart() override;

  /// <summary>
  /// 持ち主・番号・役・持ち主の中の位置・半分の大きさを決める（Initialize のあとに呼ぶ）
  /// </summary>
  void Setup(IEnemyPartOwner *owner, int index, Role role,
             const Engine::Vector3 &localPosition, const Engine::Vector3 &halfSize);

  void Update() override;
  void TakeDamage(int damage, bool isSelfDestruct = false) override;
  bool CanBeLockedOn() const override { return IsActive(); }
  bool CanDespawnBehindCamera() const override { return false; }

  /// <summary>
  /// 持ち主から切り離して静かに消す（倒されたことにはしない）
  /// </summary>
  void Vanish();

  /// <summary>
  /// 大きさを Setup で決めた大きさの k 倍にする
  /// </summary>
  void SetPulseScale(float k) { transform_.scale = baseScale_ * k; }

  Role GetRole() const { return role_; }
  const Engine::Vector3 &GetLocalPosition() const { return localPosition_; }

private:
  /// <summary>
  /// 持ち主から見て今撃てるか
  /// </summary>
  bool IsActive() const;

  /// <summary>
  /// 砲座の役なら、撃ってよい間に自機の先回りの位置へ弾を撃つ
  /// </summary>
  void UpdateFire();

  static constexpr float kFrameTime_ = Engine::kFixedDeltaTime;       // 1 フレームの秒数
  static Config config_; // すべての部品で共有する調整値

  IEnemyPartOwner *owner_ = nullptr;
  int index_ = 0;
  Role role_ = Role::Balloon;
  Engine::Vector3 localPosition_ = {0.0f, 0.0f, 0.0f};
  Engine::Vector3 baseScale_ = {1.0f, 1.0f, 1.0f}; // Setup で決めた大きさ
  float fireTimer_ = 0.0f; // 撃ってよい間に進める時間（秒）
};

/// <summary>
/// 部品を持つ大きな敵。持つ部品の決まりを答え、部品の位置を決める行列を返し、部品が壊れたことを受け取る
/// </summary>
class IEnemyPartOwner {
public:
  virtual ~IEnemyPartOwner() = default;

  /// <summary>
  /// 持つ部品の数
  /// </summary>
  virtual int GetPartCount() const = 0;

  /// <summary>
  /// 部品 1 個の決まり
  /// </summary>
  /// <param name="index">部品の番号（0 〜 GetPartCount() - 1）</param>
  virtual EnemyPart::Spec GetPartSpec(int index) const = 0;

  /// <summary>
  /// 作った部品を受け取る
  /// </summary>
  /// <param name="index">部品の番号</param>
  /// <param name="part">部品（シーンの敵の一覧が持つ。持ち主は指すだけ）</param>
  virtual void SetPart(int index, EnemyPart *part) = 0;

  /// <summary>
  /// 部品の付く所の中の座標をワールド座標へ移す行列
  /// </summary>
  /// <param name="index">部品の番号</param>
  virtual const Engine::Matrix4x4 &GetPartFrame(int index) const = 0;

  /// <summary>
  /// 部品のモデルの向き（オイラー角）
  /// </summary>
  /// <param name="index">部品の番号</param>
  virtual Engine::Vector3 GetPartRotation(int index) const = 0;

  /// <summary>
  /// 撃つ役の部品が撃ってよいか
  /// </summary>
  virtual bool CanPartFire() const = 0;

  /// <summary>
  /// 部品が壊れた
  /// </summary>
  /// <param name="index">部品の番号</param>
  virtual void OnPartDestroyed(int index) = 0;

  /// <summary>
  /// 部品を今撃てるか（撃てない間はロックされず、弾も当たらない）
  /// </summary>
  /// <param name="index">部品の番号</param>
  virtual bool IsPartActive(int index) const {
    (void)index;
    return true;
  }
};
