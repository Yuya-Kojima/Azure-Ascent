#pragma once
#include "Effect/BondGraph.h"
#include "Math/Vector3.h"
#include <array>
#include <vector>

/// <summary>
/// 動かない破片（根元とつながった島）のつながりにかかる負担を求める
/// つながりを、面の大きさに応じた硬さのばねとみなす（面が大きいほど硬く、多く支える）
/// 重さで破片がどれだけ動くか（移動と回転）を、全部のばねの釣り合いからまとめて解き（変位法）、
/// ばねの伸び縮み × 硬さ ＝ つながりにかかる力と回す力 を求める
/// 面を同じ面積の正方形とみなし、面の向きに沿う力と曲げを端の引っ張り・押しつぶしに、面に沿う力とねじりをずれに直して、限界と比べる
/// </summary>
class StressSolver {
public:
  // 限界（Pa ＝ N/m²）
  struct Limits {
    float tension = 1.0e6f;     // 引っ張り
    float compression = 1.0e7f; // 押しつぶし
    float shear = 1.0e6f;       // ずれ
  };

  // つながり 1 本の負担（Pa）
  struct BondStress {
    float tension = 0.0f;
    float compression = 0.0f;
    float shear = 0.0f;
    float ratio = 0.0f; // 3 つのうち、限界に対して一番大きい割合（1 を超えたら切れる）
  };

  /// <summary>
  /// 負担を求める
  /// </summary>
  /// <param name="graph">破片とつながり（切れたつながりは数えない）</param>
  /// <param name="isNodeActive">破片ごとの、計算に入れるか（動かない破片なら true）</param>
  /// <param name="gravity">重力加速度（graph の座標）</param>
  /// <param name="limits">限界</param>
  void Solve(const BondGraph &graph, const std::vector<bool> &isNodeActive, const Vector3 &gravity,
             const Limits &limits);

  /// <summary>
  /// つながりの負担（最後の Solve の結果。計算に入れなかったつながりと、まだ Solve していないときは 0）
  /// </summary>
  const BondStress &GetStress(int bond) const;

private:
  // 破片 1 つの動きの数（移動 x, y, z と回転 x, y, z）
  static constexpr int kNodeDof = 6;
  // つながり 1 本のばねの伸び縮みの数（面の点のずれ x, y, z と、向きのずれ x, y, z）
  static constexpr int kSpringDof = 6;
  // つながり 1 本にかかわる動きの数（A の 6 つと B の 6 つ）
  static constexpr int kBondDof = kNodeDof * 2;

  // 両端の動き（A の移動・回転、B の移動・回転）→ ばねの伸び縮み の行列
  using BondJacobian = std::array<std::array<double, kBondDof>, kSpringDof>;
  // ばねの伸び縮み → ばねの力と回す力 の行列（ばねの硬さ）
  using SpringStiffness = std::array<std::array<double, kSpringDof>, kSpringDof>;

  /// <summary>
  /// つながりが計算に入るか（切れていない・両端が計算に入る破片か根元）
  /// </summary>
  static bool IsBondActive(const BondGraph::Bond &bond, const std::vector<bool> &isNodeActive);

  /// <summary>
  /// 両端の動きから、面の中心での B の A に対するずれ（移動）と、向きのずれ（回転）を求める行列を作る。根元側の列は 0
  /// </summary>
  static BondJacobian MakeBondJacobian(const BondGraph &graph, const BondGraph::Bond &bond);

  /// <summary>
  /// つながりのばねの硬さを作る。面の向きに伸び縮みする硬さ・面に沿ってずれる硬さ・曲がる硬さ・ねじれる硬さ
  /// </summary>
  static SpringStiffness MakeSpringStiffness(const BondGraph &graph, const BondGraph::Bond &bond);

  /// <summary>
  /// 対称で正定値の行列の連立方程式 matrix × x ＝ rhs を解き、答えを rhs に入れる（コレスキー分解）。解けなければ false
  /// </summary>
  static bool SolveSymmetric(std::vector<double> &matrix, std::vector<double> &rhs, int size);

  std::vector<BondStress> stresses_;
  std::vector<double> stiffnessMatrix_; // 全体の硬さの行列（計算に入る破片の動きの数 × 動きの数）
  std::vector<double> displacements_;   // 重さ → 解いた後は破片ごとの動き
};
