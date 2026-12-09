#pragma once
#include "Math/Matrix3x3.h"
#include "Math/Quaternion.h"
#include "Math/Vector3.h"
#include <vector>

/// <summary>
/// つながった破片の集まり（塊）を 1 つの剛体として動かす
/// 重さと慣性は、破片を「その重心に置いた、同じ重さの小さな球」として足して求める
/// 向きはクォータニオンで持つ。破片の位置は「塊の重心からの位置」を塊の向きで回して求める
/// </summary>
class RigidCluster {
public:
  // 塊を作るときに渡す破片 1 つ
  struct Member {
    int node = 0;                          // 破片の番号
    Vector3 position = {0.0f, 0.0f, 0.0f}; // 今の重心（ワールド）
    float mass = 0.0f;                     // 重さ（kg）
    float radius = 0.0f;                   // 同じ体積の球の半径（m）
  };

  /// <summary>
  /// 破片の集まりから塊を作る（止まった状態）
  /// </summary>
  /// <param name="members">破片（1 つ以上）</param>
  /// <param name="orientation">破片の今の向き（同じ塊の破片はみな同じ向き）</param>
  void Build(const std::vector<Member> &members, const Quaternion &orientation);

  /// <summary>
  /// 速さと回る速さを決める
  /// </summary>
  void SetVelocity(const Vector3 &velocity, const Vector3 &angularVelocity);

  /// <summary>
  /// ある点を、ある強さで一瞬押す（撃力）。速さと回る速さが変わる
  /// </summary>
  /// <param name="point">押す点（ワールド）</param>
  /// <param name="impulse">撃力（kg·m/秒。向きが押す向き）</param>
  void ApplyImpulse(const Vector3 &point, const Vector3 &impulse);

  /// <summary>
  /// ある点をある向きに押したときの、押しにくさの逆数（1 ÷ 重さ ＋ 回りやすさの分）
  /// 撃力 ＝ 変えたい速さ ÷ この値 で、その点のその向きの速さを狙った分だけ変えられる
  /// </summary>
  /// <param name="point">押す点（ワールド）</param>
  /// <param name="direction">押す向き（長さ 1）</param>
  float GetInverseMassAt(const Vector3 &point, const Vector3 &direction) const;

  /// <summary>
  /// 速さを変えずに、位置だけをずらす
  /// </summary>
  void Translate(const Vector3 &offset) { position_ += offset; }

  /// <summary>
  /// 重力で 1 ステップ進める（半陰的オイラー法: 速さを先に変え、新しい速さで位置と向きを進める）
  /// </summary>
  void Integrate(const Vector3 &gravity, float deltaTime);

  /// <summary>
  /// ある点の今の速さ（重心の速さ ＋ 回る速さ × 重心からの位置）
  /// </summary>
  Vector3 GetVelocityAt(const Vector3 &point) const;

  /// <summary>
  /// k 番目の破片の今の重心（ワールド）
  /// </summary>
  Vector3 GetMemberPosition(size_t k) const;

  const std::vector<int> &GetNodes() const { return nodes_; }
  const Vector3 &GetPosition() const { return position_; }
  const Quaternion &GetOrientation() const { return orientation_; }
  const Vector3 &GetVelocity() const { return velocity_; }
  const Vector3 &GetAngularVelocity() const { return angularVelocity_; }
  float GetMass() const { return mass_; }

private:
  std::vector<int> nodes_;            // 破片の番号
  std::vector<Vector3> localOffsets_; // 破片ごとの、塊の重心からの位置（塊の中の座標）
  float mass_ = 0.0f;                 // 重さの合計（kg）
  Matrix3x3 inverseInertia_{};        // 慣性の逆行列（塊の中の座標）
  Vector3 position_ = {0.0f, 0.0f, 0.0f};        // 重心（ワールド）
  Quaternion orientation_ = {0.0f, 0.0f, 0.0f, 1.0f}; // 向き（塊の中 → ワールド）
  Vector3 velocity_ = {0.0f, 0.0f, 0.0f};        // 重心の速さ（m/秒）
  Vector3 angularVelocity_ = {0.0f, 0.0f, 0.0f}; // 回る速さ（ワールド。向きが軸、長さがラジアン/秒）
};
