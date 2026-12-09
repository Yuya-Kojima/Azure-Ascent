#include "StressSolver.h"
#include <algorithm>
#include <cmath>

namespace {
// 材料の固さ（コンクリート）。引っ張ったときの縦の固さ（ヤング率）と、ずらしたときの固さ（せん断弾性係数）（Pa）
constexpr double kYoungModulus = 30.0e9;
constexpr double kShearModulus = 12.5e9;
// 面を同じ面積の正方形（一辺 a）とみなしたときの係数
// 曲がりにくさ（断面二次モーメント）＝ a⁴ / 12、ねじれにくさ（ねじり定数）＝ 0.141 × a⁴
constexpr double kBendingInertiaRate = 1.0 / 12.0;
constexpr double kTorsionConstantRate = 0.141;
// 回す力 → 端の応力: 曲げ ＝ 曲げる力 ÷ (a³ / 6)、ねじり ＝ ねじる力 ÷ (0.208 × a³)
constexpr double kBendingModulusRate = 1.0 / 6.0;
constexpr double kTorsionModulusRate = 0.208;

struct Vector3d {
  double x, y, z;
};
Vector3d ToDouble(const Vector3 &v) { return {v.x, v.y, v.z}; }
Vector3d Subtract(const Vector3d &a, const Vector3d &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double DotD(const Vector3d &a, const Vector3d &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double LengthD(const Vector3d &v) { return std::sqrt(DotD(v, v)); }

// 回転 θ で点 r（重心からの位置）が動く量 θ × r に sign を掛けたものを、行列 × θ の形にした行列
void SetRotationToPointColumns(double (&block)[3][3], const Vector3d &r, double sign) {
  // θ × r ＝ (θy rz − θz ry, θz rx − θx rz, θx ry − θy rx)
  block[0][0] = 0.0;
  block[0][1] = sign * r.z;
  block[0][2] = -sign * r.y;
  block[1][0] = -sign * r.z;
  block[1][1] = 0.0;
  block[1][2] = sign * r.x;
  block[2][0] = sign * r.y;
  block[2][1] = -sign * r.x;
  block[2][2] = 0.0;
}
} // namespace

const StressSolver::BondStress &StressSolver::GetStress(int bond) const {
  static const BondStress kNoStress{};
  if (bond < 0 || bond >= static_cast<int>(stresses_.size())) {
    return kNoStress;
  }
  return stresses_[bond];
}

bool StressSolver::IsBondActive(const BondGraph::Bond &bond, const std::vector<bool> &isNodeActive) {
  return !bond.isBroken && isNodeActive[bond.nodeA] &&
         (bond.nodeB == BondGraph::kAnchor || isNodeActive[bond.nodeB]);
}

StressSolver::BondJacobian StressSolver::MakeBondJacobian(const BondGraph &graph, const BondGraph::Bond &bond) {
  // 面の中心 c での B の A に対するずれ ＝ (B の移動 ＋ B の回転 × rB) − (A の移動 ＋ A の回転 × rA)
  // 向きのずれ ＝ B の回転 − A の回転
  // 列の並び: A の移動 3・A の回転 3・B の移動 3・B の回転 3
  const std::vector<BondGraph::Node> &nodes = graph.GetNodes();
  BondJacobian jacobian{};
  const Vector3d center = ToDouble(bond.center);

  double block[3][3];
  const Vector3d rA = Subtract(center, ToDouble(nodes[bond.nodeA].position));
  SetRotationToPointColumns(block, rA, -1.0);
  for (int row = 0; row < 3; ++row) {
    jacobian[row][row] = -1.0;
    jacobian[3 + row][3 + row] = -1.0;
    for (int column = 0; column < 3; ++column) {
      jacobian[row][3 + column] = block[row][column];
    }
  }
  if (bond.nodeB == BondGraph::kAnchor) {
    return jacobian;
  }

  const Vector3d rB = Subtract(center, ToDouble(nodes[bond.nodeB].position));
  SetRotationToPointColumns(block, rB, 1.0);
  for (int row = 0; row < 3; ++row) {
    jacobian[row][kNodeDof + row] = 1.0;
    jacobian[3 + row][kNodeDof + 3 + row] = 1.0;
    for (int column = 0; column < 3; ++column) {
      jacobian[row][kNodeDof + 3 + column] = block[row][column];
    }
  }
  return jacobian;
}

StressSolver::SpringStiffness StressSolver::MakeSpringStiffness(const BondGraph &graph,
                                                                const BondGraph::Bond &bond) {
  // ばねの長さ ＝ A の重心 → 面の中心 → B の重心。根元は、面の向こうにも同じ長さがあるとみなす
  const std::vector<BondGraph::Node> &nodes = graph.GetNodes();
  const Vector3d center = ToDouble(bond.center);
  const double lengthA = LengthD(Subtract(center, ToDouble(nodes[bond.nodeA].position)));
  const double lengthB = (bond.nodeB == BondGraph::kAnchor)
                             ? lengthA
                             : LengthD(Subtract(center, ToDouble(nodes[bond.nodeB].position)));
  const double length = lengthA + lengthB;

  // 硬さ ＝ 材料の固さ × 面の大きさ ÷ 長さ
  const double area = bond.area;
  const double side4 = area * area; // a⁴
  const double axial = kYoungModulus * area / length;                             // 面の向きに伸び縮み
  const double sliding = kShearModulus * area / length;                           // 面に沿ってずれる
  const double bending = kYoungModulus * kBendingInertiaRate * side4 / length;    // 曲がる
  const double twisting = kShearModulus * kTorsionConstantRate * side4 / length;  // ねじれる

  // 面の向き n の成分は n nᵀ、面に沿う成分は (単位行列 − n nᵀ) で取り出す
  const double normal[3] = {bond.normal.x, bond.normal.y, bond.normal.z};
  SpringStiffness stiffness{};
  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 3; ++column) {
      const double alongNormal = normal[row] * normal[column];
      const double acrossNormal = (row == column ? 1.0 : 0.0) - alongNormal;
      stiffness[row][column] = axial * alongNormal + sliding * acrossNormal;
      stiffness[3 + row][3 + column] = twisting * alongNormal + bending * acrossNormal;
    }
  }
  return stiffness;
}

bool StressSolver::SolveSymmetric(std::vector<double> &matrix, std::vector<double> &rhs, int size) {
  // 行列 ＝ L Lᵀ（L は下三角）に分け、L y ＝ rhs、Lᵀ x ＝ y を順に解く。L は matrix の下半分に上書きする
  double *m = matrix.data();
  for (int column = 0; column < size; ++column) {
    double diagonal = m[column * size + column];
    for (int k = 0; k < column; ++k) {
      diagonal -= m[column * size + k] * m[column * size + k];
    }
    if (diagonal <= 0.0) {
      return false;
    }
    diagonal = std::sqrt(diagonal);
    m[column * size + column] = diagonal;
    for (int row = column + 1; row < size; ++row) {
      double value = m[row * size + column];
      for (int k = 0; k < column; ++k) {
        value -= m[row * size + k] * m[column * size + k];
      }
      m[row * size + column] = value / diagonal;
    }
  }
  double *x = rhs.data();
  for (int row = 0; row < size; ++row) {
    double value = x[row];
    for (int k = 0; k < row; ++k) {
      value -= m[row * size + k] * x[k];
    }
    x[row] = value / m[row * size + row];
  }
  for (int row = size - 1; row >= 0; --row) {
    double value = x[row];
    for (int k = row + 1; k < size; ++k) {
      value -= m[k * size + row] * x[k];
    }
    x[row] = value / m[row * size + row];
  }
  return true;
}

void StressSolver::Solve(const BondGraph &graph, const std::vector<bool> &isNodeActive, const Vector3 &gravity,
                         const Limits &limits) {
  const std::vector<BondGraph::Node> &nodes = graph.GetNodes();
  const std::vector<BondGraph::Bond> &bonds = graph.GetBonds();
  stresses_.assign(bonds.size(), BondStress{});

  // 1. 計算に入る破片に、動きの番号を振る（破片 1 つに 6 つ）
  std::vector<int> firstDofOfNode(nodes.size(), -1);
  int dofCount = 0;
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (isNodeActive[i]) {
      firstDofOfNode[i] = dofCount;
      dofCount += kNodeDof;
    }
  }
  if (dofCount == 0) {
    return;
  }

  // 2. 全体の硬さの行列を作る: つながりごとに Jᵀ × ばねの硬さ × J を足す（J は両端の動き → ばねの伸び縮み）
  //    右辺は、破片ごとの重さ（重さ × 重力加速度）
  stiffnessMatrix_.assign(static_cast<size_t>(dofCount) * dofCount, 0.0);
  displacements_.assign(dofCount, 0.0);
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (firstDofOfNode[i] < 0) {
      continue;
    }
    displacements_[firstDofOfNode[i] + 0] = nodes[i].mass * gravity.x;
    displacements_[firstDofOfNode[i] + 1] = nodes[i].mass * gravity.y;
    displacements_[firstDofOfNode[i] + 2] = nodes[i].mass * gravity.z;
  }
  for (const BondGraph::Bond &bond : bonds) {
    if (!IsBondActive(bond, isNodeActive)) {
      continue;
    }
    const BondJacobian jacobian = MakeBondJacobian(graph, bond);
    const SpringStiffness stiffness = MakeSpringStiffness(graph, bond);
    int dofs[kBondDof];
    for (int k = 0; k < kNodeDof; ++k) {
      dofs[k] = firstDofOfNode[bond.nodeA] + k;
      dofs[kNodeDof + k] = (bond.nodeB == BondGraph::kAnchor) ? -1 : firstDofOfNode[bond.nodeB] + k;
    }
    // ばねの硬さ × J
    double stiffnessJacobian[kSpringDof][kBondDof] = {};
    for (int row = 0; row < kSpringDof; ++row) {
      for (int column = 0; column < kBondDof; ++column) {
        for (int k = 0; k < kSpringDof; ++k) {
          stiffnessJacobian[row][column] += stiffness[row][k] * jacobian[k][column];
        }
      }
    }
    // Jᵀ × (ばねの硬さ × J) を、両端の動きの番号の所に足す（根元の列は動かないので足さない）
    for (int p = 0; p < kBondDof; ++p) {
      if (dofs[p] < 0) {
        continue;
      }
      for (int q = 0; q < kBondDof; ++q) {
        if (dofs[q] < 0) {
          continue;
        }
        double value = 0.0;
        for (int k = 0; k < kSpringDof; ++k) {
          value += jacobian[k][p] * stiffnessJacobian[k][q];
        }
        stiffnessMatrix_[static_cast<size_t>(dofs[p]) * dofCount + dofs[q]] += value;
      }
    }
  }

  // 3. 硬さの行列 × 破片の動き ＝ 重さ を解く
  if (!SolveSymmetric(stiffnessMatrix_, displacements_, dofCount)) {
    return;
  }

  // 4. つながりごとに、ばねの伸び縮み（J × 両端の動き）× 硬さ ＝ 力と回す力
  //    力: 面の向き（A → B）に沿う分が正なら B が離れようとしている（引っ張り）、負なら押し込まれている（押しつぶし）。面に沿う分はずれ
  //    回す力: 面の向きに垂直な軸まわりは曲げ（面の片側が引っ張られ、反対側が押しつぶされる）、面の向きの軸まわりはねじり（ずれ）
  for (size_t b = 0; b < bonds.size(); ++b) {
    const BondGraph::Bond &bond = bonds[b];
    if (!IsBondActive(bond, isNodeActive)) {
      continue;
    }
    const BondJacobian jacobian = MakeBondJacobian(graph, bond);
    const SpringStiffness stiffness = MakeSpringStiffness(graph, bond);
    double motion[kBondDof] = {};
    for (int k = 0; k < kNodeDof; ++k) {
      motion[k] = displacements_[firstDofOfNode[bond.nodeA] + k];
      motion[kNodeDof + k] =
          (bond.nodeB == BondGraph::kAnchor) ? 0.0 : displacements_[firstDofOfNode[bond.nodeB] + k];
    }
    double stretch[kSpringDof] = {};
    for (int row = 0; row < kSpringDof; ++row) {
      for (int column = 0; column < kBondDof; ++column) {
        stretch[row] += jacobian[row][column] * motion[column];
      }
    }
    double load[kSpringDof] = {};
    for (int row = 0; row < kSpringDof; ++row) {
      for (int column = 0; column < kSpringDof; ++column) {
        load[row] += stiffness[row][column] * stretch[column];
      }
    }

    const Vector3d normal = ToDouble(bond.normal);
    const Vector3d force = {load[0], load[1], load[2]};
    const Vector3d moment = {load[3], load[4], load[5]};
    const double along = DotD(force, normal);
    const double twist = DotD(moment, normal);
    const Vector3d sliding = {force.x - normal.x * along, force.y - normal.y * along, force.z - normal.z * along};
    const Vector3d bend = {moment.x - normal.x * twist, moment.y - normal.y * twist, moment.z - normal.z * twist};

    const double area = bond.area;
    const double side = std::sqrt(area);
    const double sideCubed = side * side * side;
    const double bendingStress = LengthD(bend) / (kBendingModulusRate * sideCubed);
    const double torsionStress = std::abs(twist) / (kTorsionModulusRate * sideCubed);

    BondStress &stress = stresses_[b];
    stress.tension = static_cast<float>((std::max)(along / area + bendingStress, 0.0));
    stress.compression = static_cast<float>((std::max)(-along / area + bendingStress, 0.0));
    stress.shear = static_cast<float>(LengthD(sliding) / area + torsionStress);
    stress.ratio = (std::max)({stress.tension / limits.tension, stress.compression / limits.compression,
                               stress.shear / limits.shear});
  }
}
