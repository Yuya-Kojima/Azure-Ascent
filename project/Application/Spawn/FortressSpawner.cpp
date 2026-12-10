#include "Spawn/FortressSpawner.h"
#include "Debug/Logger.h"
#include "Spawn/EnemyPartBuilder.h"
#include <cmath>
#include <optional>

namespace {
constexpr size_t kMinSplinePoints = 2;     // 道筋に必要な最少の点の数
constexpr float kDirectionEpsilon = 1e-6f; // 向きが 0 とみなす大きさのしきい値
} // namespace

SpawnResult FortressSpawner::Spawn(const SpawnEvent &ev,
                                   const SpawnContext &context) {
  SpawnResult result;
  auto spline = context.splines->find(ev.splineName);
  if (spline == context.splines->end() || spline->second.size() < kMinSplinePoints) {
    Engine::Logger::Log("[FortressSpawner] 浮かぶ砦の道筋が見つからない: " +
                ev.splineName + "\n");
    return result;
  }

  // 出し方の moveDirection が 0 でなければ、その向き（ワールド）に固定する
  std::optional<float> heading;
  if (std::abs(ev.moveDirection.x) + std::abs(ev.moveDirection.z) > kDirectionEpsilon) {
    heading = std::atan2(ev.moveDirection.x, ev.moveDirection.z);
  }

  auto fortress = std::make_unique<FloatingFortress>();
  fortress->Initialize(context.object3dRenderer, context.camera, spline->second,
                       ev.spawnTime, ev.splineDuration, heading);

  for (auto &part : BuildEnemyParts(*fortress, kPartModelPath_, context)) {
    // ふだんの敵と同じに、出た敵として数え、自機の弾で倒したときだけ撃破に数える
    context.countForScore(part.get(), ev.spawnTime);
    result.enemies.push_back(std::move(part));
  }
  result.fortress = std::move(fortress);
  return result;
}
