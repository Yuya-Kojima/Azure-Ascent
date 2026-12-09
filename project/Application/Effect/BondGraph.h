#pragma once
#include "Math/Vector3.h"
#include <vector>

/// <summary>
/// 破片とつながりのグラフ
/// 破片（ノード）を、共有する面ごとに 1 本のつながり（ボンド）で結ぶ。相手が「固定」のつながりは根元
/// 何の破片か（建物の箱など）は知らず、位置・重さ・面だけを持つ
/// </summary>
class BondGraph {
public:
  // つながりの相手が根元（動かない外の世界）であることを表す番号
  static constexpr int kAnchor = -1;

  // 破片 1 つ
  struct Node {
    Vector3 position = {0.0f, 0.0f, 0.0f}; // 重心
    float mass = 0.0f;                     // 重さ（kg）
    float radius = 0.0f;                   // 同じ体積の球の半径（m）
  };

  // つながり 1 本（2 つの破片が共有する面）
  struct Bond {
    int nodeA = 0;                         // 破片 A の番号
    int nodeB = kAnchor;                   // 破片 B の番号（kAnchor なら根元）
    Vector3 center = {0.0f, 0.0f, 0.0f};   // 共有する面の中心
    Vector3 normal = {0.0f, 1.0f, 0.0f};   // A → B の向き（長さ1）
    float area = 0.0f;                     // 共有する面の面積（m²）
    bool isBroken = false;                 // 切れたか
  };

  // 島（切れていないつながりでたどれる破片の集まり）
  struct Island {
    std::vector<int> nodes;  // 破片の番号
    bool isAnchored = false; // 根元とつながっているか
  };

  /// <summary>
  /// 全部消す
  /// </summary>
  void Clear();

  /// <summary>
  /// 破片を足す
  /// </summary>
  /// <returns>足した破片の番号</returns>
  int AddNode(const Node &node);

  /// <summary>
  /// つながりを足す（破片を全部足してから呼ぶ）
  /// </summary>
  void AddBond(const Bond &bond);

  /// <summary>
  /// つながりを切る
  /// </summary>
  void BreakBond(int bond) { bonds_[bond].isBroken = true; }

  /// <summary>
  /// 島を全部数える（切れていないつながりを幅優先でたどる）
  /// </summary>
  std::vector<Island> FindIslands() const;

  const std::vector<Node> &GetNodes() const { return nodes_; }
  const std::vector<Bond> &GetBonds() const { return bonds_; }

  /// <summary>
  /// 破片につながっているつながりの番号の一覧
  /// </summary>
  const std::vector<int> &GetBondsOfNode(int node) const { return bondsOfNode_[node]; }

private:
  std::vector<Node> nodes_;
  std::vector<Bond> bonds_;
  std::vector<std::vector<int>> bondsOfNode_; // 破片ごとの、つながりの番号（nodes_ の順）
};
