#include "RigidCluster.h"
#include "Math/MathUtil.h"
#include <cmath>

namespace {
// 破片 1 つの、自分の重心まわりの慣性の係数（中身の詰まった球: 2/5 × 重さ × 半径²）
constexpr float kSphereInertiaRate = 2.0f / 5.0f;

// クォータニオンを長さ 1 に直す
Quaternion NormalizeQuaternion(const Quaternion &q) {
  const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return {q.x / length, q.y / length, q.z / length, q.w / length};
}
} // namespace

void RigidCluster::Build(const std::vector<Member> &members, const Quaternion &orientation) {
  nodes_.clear();
  localOffsets_.clear();
  orientation_ = orientation;
  velocity_ = {0.0f, 0.0f, 0.0f};
  angularVelocity_ = {0.0f, 0.0f, 0.0f};

  // 1. 重さの合計と重心（重さで重み付けした位置の平均）
  mass_ = 0.0f;
  Vector3 weighted = {0.0f, 0.0f, 0.0f};
  for (const Member &member : members) {
    mass_ += member.mass;
    weighted += member.position * member.mass;
  }
  position_ = weighted * (1.0f / mass_);

  // 2. 破片ごとの重心からの位置を、塊の中の座標（塊の向きを戻した向き）で持つ
  // 3. 慣性: 破片ごとに「重心から離れた所の重さ」m × (|r|² × 単位行列 − r rᵀ) と、球としての自分の慣性を足す
  Matrix3x3 inertia{};
  const Quaternion toLocal = Conjugate(orientation_);
  for (const Member &member : members) {
    const Vector3 r = RotateVector(toLocal, member.position - position_);
    nodes_.push_back(member.node);
    localOffsets_.push_back(r);
    const float r2 = Dot(r, r);
    const float self = kSphereInertiaRate * member.mass * member.radius * member.radius;
    const float rv[3] = {r.x, r.y, r.z};
    for (int row = 0; row < 3; ++row) {
      for (int column = 0; column < 3; ++column) {
        const float identity = (row == column) ? 1.0f : 0.0f;
        inertia.m[row][column] += member.mass * (r2 * identity - rv[row] * rv[column]) + self * identity;
      }
    }
  }
  inverseInertia_ = Inverse(inertia);
}

void RigidCluster::SetVelocity(const Vector3 &velocity, const Vector3 &angularVelocity) {
  velocity_ = velocity;
  angularVelocity_ = angularVelocity;
}

void RigidCluster::ApplyImpulse(const Vector3 &point, const Vector3 &impulse) {
  // 重心の速さは 撃力 ÷ 重さ だけ変わる
  velocity_ += impulse * (1.0f / mass_);
  // 回る速さは 慣性の逆行列 × (重心からの位置 × 撃力) だけ変わる。慣性は塊の中の座標なので、行き来させる
  const Vector3 angularImpulse = Cross(point - position_, impulse);
  const Vector3 localChange = Multiply(inverseInertia_, RotateVector(Conjugate(orientation_), angularImpulse));
  angularVelocity_ += RotateVector(orientation_, localChange);
}

float RigidCluster::GetInverseMassAt(const Vector3 &point, const Vector3 &direction) const {
  // 向き d に 1 押すと、重心の速さは d ÷ 重さ、回る速さは 慣性の逆行列 × (r × d) だけ変わる
  // その点の d の向きの速さの変わり ＝ 1 ÷ 重さ ＋ d・((慣性の逆行列 × (r × d)) × r)
  const Vector3 r = point - position_;
  const Vector3 localTorque = RotateVector(Conjugate(orientation_), Cross(r, direction));
  const Vector3 angularChange = RotateVector(orientation_, Multiply(inverseInertia_, localTorque));
  return 1.0f / mass_ + Dot(direction, Cross(angularChange, r));
}

void RigidCluster::Integrate(const Vector3 &gravity, float deltaTime) {
  velocity_ += gravity * deltaTime;
  position_ += velocity_ * deltaTime;

  // 向き: q を 1/2 × (回る速さ, 0) × q × 時間 だけ進め、長さを 1 に戻す
  const Quaternion spin = {angularVelocity_.x, angularVelocity_.y, angularVelocity_.z, 0.0f};
  const Quaternion change = Multiply(spin, orientation_);
  const float half = 0.5f * deltaTime;
  orientation_ = NormalizeQuaternion({orientation_.x + change.x * half, orientation_.y + change.y * half,
                                      orientation_.z + change.z * half, orientation_.w + change.w * half});
}

Vector3 RigidCluster::GetVelocityAt(const Vector3 &point) const {
  return velocity_ + Cross(angularVelocity_, point - position_);
}

Vector3 RigidCluster::GetMemberPosition(size_t k) const {
  return position_ + RotateVector(orientation_, localOffsets_[k]);
}
