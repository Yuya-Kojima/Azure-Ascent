#pragma once
#include "Actor/EnemyPart.h"
#include "Spawn/EnemySpawner.h"
#include <memory>
#include <string>
#include <vector>

/// <summary>
/// 持ち主が答える部品の決まりから部品を作り、部品と持ち主をお互いにつなぐ
/// 出た敵として数えるか・どの一覧に入れるかは、呼ぶ側が決める
/// </summary>
/// <param name="owner">部品を持つ大きな敵</param>
/// <param name="modelPath">部品のモデル</param>
/// <param name="context">カメラ・自機・描画係</param>
/// <returns>作った部品（番号の順）</returns>
std::vector<std::unique_ptr<EnemyPart>> BuildEnemyParts(IEnemyPartOwner &owner,
                                                        const std::string &modelPath,
                                                        const SpawnContext &context);
