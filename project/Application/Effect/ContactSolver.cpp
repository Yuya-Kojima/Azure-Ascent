#include "ContactSolver.h"
#include "Math/MathUtil.h"
#include <algorithm>

namespace {
// これより短い長さは 0 とみなす（m、m/秒）
constexpr float kEpsilon = 1.0e-5f;
} // namespace

uint64_t ContactSolver::MakePairKey(int nodeA, int nodeB) {
  const uint32_t low = static_cast<uint32_t>((std::min)(nodeA, nodeB));
  const uint32_t high = static_cast<uint32_t>((std::max)(nodeA, nodeB));
  return (static_cast<uint64_t>(low) << 32) | high;
}

void ContactSolver::RememberOverlap(int nodeA, int nodeB, float overlap) {
  if (overlap > 0.0f) {
    allowedOverlaps_[MakePairKey(nodeA, nodeB)] = overlap;
  }
}

void ContactSolver::Solve(std::vector<RigidCluster> &clusters, std::vector<Sphere> &spheres,
                          const Settings &settings) {
  contactCount_ = 0;
  for (int iteration = 0; iteration < settings.iterations; ++iteration) {
    // 1. 動く球の中心を、塊の今の位置と向きから求め直す（前の回で位置を戻しているため）
    for (Sphere &sphere : spheres) {
      if (sphere.cluster != kStatic) {
        sphere.center = clusters[sphere.cluster].GetMemberPosition(sphere.member);
      }
    }

    // 2. 全部の組を調べる。動かないどうしと、同じ塊の中は当たらない
    for (size_t i = 0; i < spheres.size(); ++i) {
      for (size_t j = i + 1; j < spheres.size(); ++j) {
        const Sphere &a = spheres[i];
        const Sphere &b = spheres[j];
        if (a.cluster == b.cluster) {
          continue;
        }
        SolvePair(clusters, a, b, settings, iteration == 0);
      }
    }
  }
}

void ContactSolver::SolvePair(std::vector<RigidCluster> &clusters, const Sphere &a, const Sphere &b,
                              const Settings &settings, bool isFirstIteration) {
  // 1. 重なりを求める。離れていたら、覚えた重なりを忘れる
  const Vector3 offset = b.center - a.center;
  const float distance = Length(offset);
  const float overlap = a.radius + b.radius - distance;
  const uint64_t key = MakePairKey(a.node, b.node);
  if (overlap <= 0.0f) {
    allowedOverlaps_.erase(key);
    return;
  }

  // 2. 覚えた重なりは、離れた分だけ小さくする（一度離れた所へは戻れない）
  float allowed = 0.0f;
  if (auto found = allowedOverlaps_.find(key); found != allowedOverlaps_.end()) {
    found->second = (std::min)(found->second, overlap);
    allowed = found->second;
  }
  const float penetration = overlap - allowed;
  if (isFirstIteration) {
    ++contactCount_;
  }

  // 3. ぶつかった点と向き: A → B の向き n、重なりのまん中
  const Vector3 normal = (distance > kEpsilon) ? offset * (1.0f / distance) : Vector3{0.0f, 1.0f, 0.0f};
  const Vector3 point = a.center + normal * (a.radius - overlap * 0.5f);
  RigidCluster *clusterA = (a.cluster != kStatic) ? &clusters[a.cluster] : nullptr;
  RigidCluster *clusterB = (b.cluster != kStatic) ? &clusters[b.cluster] : nullptr;
  auto velocityAt = [&](const RigidCluster *cluster) {
    return cluster ? cluster->GetVelocityAt(point) : Vector3{0.0f, 0.0f, 0.0f};
  };
  auto inverseMassAt = [&](const RigidCluster *cluster, const Vector3 &direction) {
    return cluster ? cluster->GetInverseMassAt(point, direction) : 0.0f;
  };
  auto applyImpulse = [&](const Vector3 &impulse) {
    // B を impulse で押し、A を同じ強さで押し返す
    if (clusterB) {
      clusterB->ApplyImpulse(point, impulse);
    }
    if (clusterA) {
      clusterA->ApplyImpulse(point, -impulse);
    }
  };

  // 4. 近づいているなら、その点の n の向きの速さを消して少し跳ね返す撃力をかける
  //    撃力 ＝ −(1 ＋ 跳ね返り) × 近づく速さ ÷ 押しにくさの逆数の和
  const float normalInverseMass = inverseMassAt(clusterA, normal) + inverseMassAt(clusterB, normal);
  const float approach = Dot(velocityAt(clusterB) - velocityAt(clusterA), normal);
  if (approach < 0.0f && normalInverseMass > 0.0f) {
    const float normalImpulse = -(1.0f + settings.restitution) * approach / normalInverseMass;
    applyImpulse(normal * normalImpulse);

    // 5. こすれる向きの速さを止める撃力をかける。強さは押した撃力 × 摩擦 まで
    const Vector3 relative = velocityAt(clusterB) - velocityAt(clusterA);
    const Vector3 sliding = relative - normal * Dot(relative, normal);
    const float slidingSpeed = Length(sliding);
    if (slidingSpeed > kEpsilon) {
      const Vector3 tangent = sliding * (1.0f / slidingSpeed);
      const float tangentInverseMass = inverseMassAt(clusterA, tangent) + inverseMassAt(clusterB, tangent);
      if (tangentInverseMass > 0.0f) {
        const float frictionImpulse =
            (std::min)(slidingSpeed / tangentInverseMass, settings.friction * normalImpulse);
        applyImpulse(tangent * -frictionImpulse);
      }
    }
  }

  // 6. 許す分を超えた重なりを、重さの逆数の割合で分けて位置を戻す（軽い方が多く動く）
  const float correction = (std::max)(penetration - settings.allowance, 0.0f) * settings.correctionRate;
  const float weightA = clusterA ? 1.0f / clusterA->GetMass() : 0.0f;
  const float weightB = clusterB ? 1.0f / clusterB->GetMass() : 0.0f;
  const float weightSum = weightA + weightB;
  if (correction > 0.0f && weightSum > 0.0f) {
    if (clusterA) {
      clusterA->Translate(normal * (-correction * weightA / weightSum));
    }
    if (clusterB) {
      clusterB->Translate(normal * (correction * weightB / weightSum));
    }
  }
}
