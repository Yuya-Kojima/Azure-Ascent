#pragma once
#include "Effect/RigidCluster.h"
#include "Math/Vector3.h"
#include <cstdint>
#include <unordered_map>
#include <vector>

/// <summary>
/// 破片を球に見立てた当たり
/// 動く塊どうし・動く塊と動かない破片の球が重なったら、ぶつかった点を一瞬押して（撃力）近づく速さを消し、重なった分だけ位置を戻す
/// 押す点が塊の重心からずれていれば、塊は回り出す
/// 何の破片か（建物の箱など）は知らず、球と塊だけで動く
/// </summary>
class ContactSolver {
public:
  // 動かない破片を表す塊の番号
  static constexpr int kStatic = -1;

  // 当たりの決まり
  struct Settings {
    float restitution = 0.1f;   // 跳ね返り（0 で跳ねない、1 で同じ速さで跳ね返る）
    float friction = 0.5f;      // こすれる向きの速さを止める強さ（押す撃力に対する割合の上限）
    int iterations = 4;         // 探す → 押す → 戻す をくり返す回数
    float correctionRate = 0.5f; // 重なりのうち 1 回で戻す割合
    float allowance = 0.05f;    // 戻さずに許す重なり（m）
  };

  // 球 1 つ（破片 1 つ）
  struct Sphere {
    int node = 0;                        // 破片の番号
    int cluster = kStatic;               // 入っている塊の番号（kStatic なら動かない）
    int member = 0;                      // 塊の中での番号
    Vector3 center = {0.0f, 0.0f, 0.0f}; // 中心（ワールド。動く球は塊から求め直す）
    float radius = 0.0f;                 // 半径（m）
  };

  /// <summary>
  /// 覚えた重なりを全部消す
  /// </summary>
  void Clear() { allowedOverlaps_.clear(); }

  /// <summary>
  /// 2 つの破片の今の重なりを「ふつうの距離」として覚える（塊が分かれた瞬間に呼ぶ）
  /// 球はでこぼこな破片の置き換えなので、くっついていた破片どうしは初めから重なっている。覚えた分を超えた重なりだけを押し返す
  /// </summary>
  void RememberOverlap(int nodeA, int nodeB, float overlap);

  /// <summary>
  /// 当たりを解く。塊の速さ・回る速さ・位置が変わる
  /// </summary>
  /// <param name="clusters">動く塊</param>
  /// <param name="spheres">球（動かない球の中心は呼ぶ側が入れる）</param>
  /// <param name="settings">当たりの決まり</param>
  void Solve(std::vector<RigidCluster> &clusters, std::vector<Sphere> &spheres, const Settings &settings);

  /// <summary>
  /// 最後の Solve の 1 回目で重なっていた組の数
  /// </summary>
  int GetContactCount() const { return contactCount_; }

private:
  // 2 つの破片の番号から、組の鍵を作る（小さい番号を上位に）
  static uint64_t MakePairKey(int nodeA, int nodeB);

  /// <summary>
  /// 重なった 1 組を解く
  /// </summary>
  void SolvePair(std::vector<RigidCluster> &clusters, const Sphere &a, const Sphere &b, const Settings &settings,
                 bool isFirstIteration);

  std::unordered_map<uint64_t, float> allowedOverlaps_; // 組ごとの、押し返さずに許す重なり（m）
  int contactCount_ = 0;
};
