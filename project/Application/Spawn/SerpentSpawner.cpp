#include "Spawn/SerpentSpawner.h"
#include "Debug/Logger.h"
#include "Spawn/EnemyPartBuilder.h"

SpawnResult SerpentSpawner::Spawn(const SpawnEvent &ev,
                                  const SpawnContext &context) {
  SpawnResult result;
  auto spline = context.splines->find(ev.splineName);
  if (spline == context.splines->end() || spline->second.size() < 2) {
    Engine::Logger::Log("[SerpentSpawner] 大蛇の道筋が見つからない: " + ev.splineName +
                "\n");
    return result;
  }

  auto serpent = std::make_unique<MechSerpent>();
  serpent->Initialize(context.object3dRenderer, context.camera, context.player,
                      context.interceptCue, spline->second, ev.spawnTime,
                      ev.splineDuration, ev.serpent);

  for (auto &part : BuildEnemyParts(*serpent, kPartModelPath_, context)) {
    // ふだんの敵と同じに、出た敵として数え、自機の弾で倒したときだけ撃破に数える
    context.countForScore(part.get(), ev.spawnTime);
    result.enemies.push_back(std::move(part));
  }
  result.serpent = std::move(serpent);
  return result;
}
