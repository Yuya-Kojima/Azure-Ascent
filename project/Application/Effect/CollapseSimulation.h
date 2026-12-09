#pragma once
#include "Effect/BondGraph.h"
#include "Effect/RigidCluster.h"
#include "Effect/StressSolver.h"
#include "Math/Matrix4x4.h"
#include "Math/Quaternion.h"
#include "Math/Vector3.h"
#include <vector>

/// <summary>
/// 崩れの計算の窓口
/// 破片とつながり（BondGraph）を受け取り、根元とつながった島は動かさず、それ以外の島を 1 つずつ塊（RigidCluster）にして動かす
/// つながりが切れたら動かない島のつながりの負担を求め直し（StressSolver）、限界を超えたつながりを切って島を数え直す
/// 何の破片か（建物の箱など）は知らない
/// </summary>
class CollapseSimulation {
public:
  // 1 ステップの決まり
  struct StepSettings {
    Vector3 gravity = {0.0f, -9.8f, 0.0f}; // 重力加速度（ワールド）
    float deltaTime = 1.0f / 60.0f;        // 1 ステップの秒数
    StressSolver::Limits limits;           // つながりの限界
  };

  /// <summary>
  /// 計算を始める。つながりのグラフを写して持ち、今の島から塊を作る
  /// </summary>
  /// <param name="graph">破片とつながり（frame の中の座標）</param>
  /// <param name="frame">graph の座標 → ワールド（回転と位置だけ）</param>
  void Start(const BondGraph &graph, const Matrix4x4 &frame);

  /// <summary>
  /// つながりを切る（島の数え直しは UpdateIslands でまとめて行う）
  /// </summary>
  void BreakBond(int bond) {
    graph_.BreakBond(bond);
    isStressDirty_ = true;
  }

  /// <summary>
  /// 島を数え直し、分かれた島を新しい塊にする。新しい塊は、分かれる前の塊のその位置での速さと回る速さを引き継ぐ
  /// </summary>
  void UpdateIslands();

  /// <summary>
  /// 破片の重心を、ある強さで一瞬押す（その破片が入っている塊が動く。動かない破片なら何もしない）
  /// </summary>
  void ApplyImpulseToNode(int node, const Vector3 &impulse);

  /// <summary>
  /// 1 ステップ進める。必要なら動かない島の負担を求め直し、限界を超えたつながりを切って島を数え直し、塊を動かす
  /// </summary>
  void Step(const StepSettings &settings);

  /// <summary>
  /// 破片の今の重心と向き（ワールド）
  /// </summary>
  void GetNodePose(int node, Vector3 &position, Quaternion &orientation) const;

  /// <summary>
  /// 破片が動いているか（根元とつながった島なら false）
  /// </summary>
  bool IsNodeMoving(int node) const { return clusterOfNode_[node] >= 0; }

  /// <summary>
  /// つながりの負担の、限界に対する割合（最後のステップの結果。動いている所のつながりは 0）
  /// </summary>
  float GetStressRatio(int bond) const { return stressSolver_.GetStress(bond).ratio; }

  /// <summary>
  /// 最後のステップの、負担の割合の最大（切る前）
  /// </summary>
  float GetMaxStressRatio() const { return maxStressRatio_; }

  const BondGraph &GetGraph() const { return graph_; }
  size_t GetClusterCount() const { return clusters_.size(); }

private:
  BondGraph graph_;                                  // 破片とつながり（frame_ の中の座標。切れたかもここに持つ）
  Matrix4x4 frame_{};                                // graph_ の座標 → ワールド
  Quaternion frameRotation_ = {0.0f, 0.0f, 0.0f, 1.0f}; // frame_ の回転
  std::vector<RigidCluster> clusters_;               // 動いている塊
  std::vector<int> clusterOfNode_;                   // 破片ごとの塊の番号（-1 なら根元とつながって動かない）
  std::vector<int> memberOfNode_;                    // 破片ごとの、塊の中での番号
  StressSolver stressSolver_;                        // 動かない島の負担の計算
  float maxStressRatio_ = 0.0f;                      // 最後のステップの負担の割合の最大
  bool isStressDirty_ = true;                        // つながりが切れて、負担を求め直す必要があるか
  StepSettings solvedSettings_{};                    // 最後に負担を求めたときの決まり

  /// <summary>
  /// 動かない島の負担を求める
  /// </summary>
  void SolveStress(const StepSettings &settings);
};
