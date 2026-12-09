#include "Actor/DestructibleStructure.h"
#include "../../externals/nlohmann/json.hpp"
#include "Core/GameTime.h"
#include "Effect/CollapseSimulation.h"
#include "Effect/FractureCache.h"
#include "Effect/FracturePieceSet.h"
#include "Effect/MeshFracture.h"
#include "Math/MathUtil.h"
#include "Render/Object3d/Object3d.h"
#include "Render/Renderer/LineRenderer.h"
#ifdef USE_IMGUI
#include <imgui.h>
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <numbers>
#include <unordered_map>
#include <utility>

namespace {
const char *kConfigPath = "resources/config/StructureConfig.json";
const std::string kBoxModelPath = "__builtin_box";           // エンジン組み込みの一辺 1 の箱
constexpr Vector4 kBodyColor = {0.12f, 0.125f, 0.14f, 1.0f}; // 本体の色（区間 2 の塔と同じ濃い灰）
constexpr Vector4 kCoreColor = {1.0f, 0.2f, 0.2f, 1.0f};     // 芯の色（ふだんの敵と同じ赤）
constexpr float kOnFaceEpsilon = 1e-3f; // 箱の面の上とみなす距離（m）
constexpr float kMinBondArea = 0.01f;   // つながりとみなす面積の下限（m²。辺や角で触れているだけの組を除く）

// デバッグの線の色
constexpr Vector4 kBondInBoxColor = {0.3f, 0.8f, 1.0f, 1.0f};      // 箱の中のつながり（水色）
constexpr Vector4 kBondBetweenBoxColor = {1.0f, 0.9f, 0.2f, 1.0f}; // 箱どうしのつながり（黄）
constexpr Vector4 kBondAnchorColor = {0.3f, 1.0f, 0.3f, 1.0f};     // 根元とのつながり（緑）
constexpr Vector4 kBondNoStressColor = {1.0f, 1.0f, 1.0f, 1.0f};   // 負担 0 のつながり（白）
constexpr Vector4 kBondOverloadColor = {1.0f, 0.1f, 0.1f, 1.0f};   // 負担が限界のつながり（赤）

// 負担の割合（0〜1）で白 → 赤に混ぜた色
Vector4 StressColor(float ratio) {
  const float t = std::clamp(ratio, 0.0f, 1.0f);
  return {kBondNoStressColor.x + (kBondOverloadColor.x - kBondNoStressColor.x) * t,
          kBondNoStressColor.y + (kBondOverloadColor.y - kBondNoStressColor.y) * t,
          kBondNoStressColor.z + (kBondOverloadColor.z - kBondNoStressColor.z) * t, 1.0f};
}

// 箱の面の上にある、破片の外側の三角形 1 つ（建物の中の座標）
struct FaceTriangle {
  int node = 0;
  Vector3 corners[3];
};

// 成分ごとのかけ算
Vector3 MultiplyEach(const Vector3 &a, const Vector3 &b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

// 軸の番号（0: x, 1: y, 2: z）の成分
float Component(const Vector3 &v, int axis) { return axis == 0 ? v.x : (axis == 1 ? v.y : v.z); }

// 軸の番号の向きの長さ 1 のベクトル
Vector3 AxisVector(int axis) {
  return {axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f};
}

/// <summary>
/// 同じ平面に乗った 2 つの三角形が重なる部分の面積と中心を求める
/// 三角形 a を、三角形 b の 3 本の辺を通り平面に垂直な面で順に切り、b の内側だけ残す
/// </summary>
/// <param name="planeNormal">2 つの三角形が乗る平面の法線</param>
/// <returns>重なりがあれば true</returns>
bool OverlapTriangles(const FaceTriangle &a, const FaceTriangle &b, const Vector3 &planeNormal,
                      float &outArea, Vector3 &outCenter) {
  std::vector<Model::VertexData> polygon(3);
  for (int i = 0; i < 3; ++i) {
    polygon[i].position = {a.corners[i].x, a.corners[i].y, a.corners[i].z, 1.0f};
    polygon[i].normal = planeNormal;
  }
  for (int e = 0; e < 3; ++e) {
    const Vector3 &start = b.corners[e];
    const Vector3 &end = b.corners[(e + 1) % 3];
    const Vector3 &opposite = b.corners[(e + 2) % 3];
    MeshFracture::Plane edgePlane = MeshFracture::MakePlane(Cross(planeNormal, end - start), start);
    // 残った頂点の側が表になるようにそろえる
    if (MeshFracture::SignedDistance(edgePlane, opposite) < 0.0f) {
      edgePlane = MeshFracture::FlipPlane(edgePlane);
    }
    polygon = MeshFracture::ClipPolygon(polygon, edgePlane);
    if (polygon.size() < 3) {
      return false;
    }
  }

  // 残った凸多角形を扇形に分け、面積と、面積で重み付けした重心を求める
  const Vector3 origin = {polygon[0].position.x, polygon[0].position.y, polygon[0].position.z};
  float area = 0.0f;
  Vector3 weighted = {0.0f, 0.0f, 0.0f};
  for (size_t i = 1; i + 1 < polygon.size(); ++i) {
    const Vector3 p1 = {polygon[i].position.x, polygon[i].position.y, polygon[i].position.z};
    const Vector3 p2 = {polygon[i + 1].position.x, polygon[i + 1].position.y,
                        polygon[i + 1].position.z};
    const float triangleArea = Length(Cross(p1 - origin, p2 - origin)) * 0.5f;
    area += triangleArea;
    weighted += (origin + p1 + p2) * (triangleArea / 3.0f);
  }
  if (area <= kMinBondArea) {
    return false;
  }
  outArea = area;
  outCenter = weighted * (1.0f / area);
  return true;
}

/// <summary>
/// 名前ごとの形。前（+z）を見る人に芯が見える
/// </summary>
const std::unordered_map<std::string, DestructibleStructure::Shape> &GetShapes() {
  using Role = EnemyPart::Role;
  static const std::unordered_map<std::string, DestructibleStructure::Shape> kShapes = {
      // 仮の形: 下から細くなる 4 段の箱（高さ 116 m）。芯は下から 2 段目の前の面に 3 個まとめる
      {"Proto",
       {{{{0.0f, 14.0f, 0.0f}, {14.0f, 14.0f, 14.0f}},
         {{0.0f, 44.0f, 0.0f}, {14.0f, 16.0f, 14.0f}},
         {{0.0f, 78.0f, 0.0f}, {10.0f, 18.0f, 10.0f}},
         {{0.0f, 106.0f, 0.0f}, {6.0f, 10.0f, 6.0f}}},
        {{Role::StructureCore, {-6.0f, 32.0f, 15.0f}, {3.0f, 3.0f, 3.0f}, kCoreColor},
         {Role::StructureCore, {6.0f, 32.0f, 15.0f}, {3.0f, 3.0f, 3.0f}, kCoreColor},
         {Role::StructureCore, {0.0f, 46.0f, 15.0f}, {3.0f, 3.0f, 3.0f}, kCoreColor}}}},
  };
  return kShapes;
}
} // namespace

//=======================
// 状態
//=======================

/// <summary>
/// 状態の基底クラス。毎フレームの動きと次の状態を決め、建物の今の様子に答える
/// </summary>
class DestructibleStructure::State {
public:
  explicit State(DestructibleStructure &structure) : structure_(structure) {}
  virtual ~State() = default;

  /// <summary>
  /// この状態に入ったときの準備
  /// </summary>
  virtual void Enter() {}

  /// <summary>
  /// 毎フレームの更新。次の状態へ移るなら、その状態を返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<State> Update() { return nullptr; }

  /// <summary>
  /// 芯を全部壊された。次の状態へ移るなら、その状態を返す（このままなら nullptr）
  /// </summary>
  virtual std::unique_ptr<State> OnAllCoresDestroyed() { return nullptr; }

  /// <summary>
  /// 立っているか（箱を全部描き、ロックの陰になる）
  /// </summary>
  virtual bool IsStanding() const { return false; }

protected:
  DestructibleStructure &GetStructure() const { return structure_; }

private:
  DestructibleStructure &structure_;
};

/// <summary>
/// 動かない破片だけが残る
/// </summary>
class DestructibleStructure::FinishedState : public DestructibleStructure::State {
public:
  using State::State;
};

/// <summary>
/// 崩れの計算を進める。動いている破片を描く秒数が過ぎたら終わりへ
/// </summary>
class DestructibleStructure::CollapsingState : public DestructibleStructure::State {
public:
  using State::State;

  void Enter() override { GetStructure().BeginCollapse(); }

  std::unique_ptr<State> Update() override {
    if (GetStructure().UpdateCollapse()) {
      return std::make_unique<FinishedState>(GetStructure());
    }
    return nullptr;
  }
};

/// <summary>
/// 立っている。芯が全部壊れたら崩れるへ
/// </summary>
class DestructibleStructure::StandingState : public DestructibleStructure::State {
public:
  using State::State;

  std::unique_ptr<State> OnAllCoresDestroyed() override {
    return std::make_unique<CollapsingState>(GetStructure());
  }

  bool IsStanding() const override { return true; }
};

DestructibleStructure::DestructibleStructure() : state_(std::make_unique<StandingState>(*this)) {}
DestructibleStructure::~DestructibleStructure() = default;

bool DestructibleStructure::HasShape(const std::string &shapeName) {
  return GetShapes().contains(shapeName);
}

void DestructibleStructure::Initialize(Object3dRenderer *renderer, const Object3d *anchor,
                                       const std::string &shapeName) {
  renderer_ = renderer;
  LoadConfig(config_);
  anchor_ = anchor;
  shapeName_ = shapeName;
  shape_ = &GetShapes().at(shapeName);
  parts_.assign(shape_->cores.size(), nullptr);
  aliveParts_ = 0;

  root_ = std::make_unique<Object3d>();
  root_->Initialize(renderer);
  boxes_.clear();
  for (const Box &b : shape_->boxes) {
    auto obj = std::make_unique<Object3d>();
    obj->Initialize(renderer);
    obj->SetModel(kBoxModelPath);
    obj->SetTranslation(b.center);
    obj->SetScale(b.halfSize * 2.0f);
    obj->SetColor(kBodyColor);
    obj->SetSpecularScale(0.0f);
    obj->SetParent(root_.get());
    boxes_.push_back(std::move(obj));
  }

  // 崩れで箱を割る形を作っておく（同じ箱のモデル・同じ数なら作成済みなので何もしない）
  // 割った形から、破片どうしのつながりを作る
  bondGraph_.Clear();
  nodeBoxes_.clear();
  nodePieces_.clear();
  pieceSet_ = nullptr;
  if (!boxes_.empty()) {
    FractureCache::GetInstance()->Prebuild(boxes_.front()->GetModel(), config_.chunkSeedCount);
    pieceSet_ = FractureCache::GetInstance()->Find(boxes_.front()->GetModel(), config_.chunkSeedCount);
    if (pieceSet_) {
      BuildBondGraph(*pieceSet_);
    }
  }

  state_ = std::make_unique<StandingState>(*this);
  collapse_.reset();
  pieceViews_.clear();
  collapseTime_ = 0.0f;
  UpdateTransform();
}

void DestructibleStructure::Update() {
  UpdateTransform();
  if (std::unique_ptr<State> next = state_->Update()) {
    ChangeState(std::move(next));
  }
}

void DestructibleStructure::ChangeState(std::unique_ptr<State> next) {
  state_ = std::move(next);
  state_->Enter();
}

void DestructibleStructure::UpdateTransform() {
  // 置き場所の大きさは使わず、位置と向きだけを読む
  const Vector3 position = anchor_->GetTranslation();
  const Vector3 rotation = anchor_->GetRotation();
  root_->SetTranslation(position);
  root_->SetRotation(rotation);
  frame_ = MakeAffineMatrix(Vector3{1.0f, 1.0f, 1.0f}, rotation, position);

  root_->Update();
  for (auto &box : boxes_) {
    box->Update();
  }
}

void DestructibleStructure::Draw() {
  // 立っている間は箱を描く
  if (state_->IsStanding()) {
    for (auto &box : boxes_) {
      box->Draw();
    }
    return;
  }
  // 崩れ始めたら破片を描く。動いている破片は描く秒数が過ぎたら描かない
  const bool drawsMoving = collapseTime_ < config_.chunkLifetime;
  for (size_t node = 0; node < pieceViews_.size(); ++node) {
    if (!drawsMoving && collapse_->IsNodeMoving(static_cast<int>(node))) {
      continue;
    }
    pieceViews_[node].outer->Draw();
    if (pieceViews_[node].cap) {
      pieceViews_[node].cap->Draw();
    }
  }
}

void DestructibleStructure::AppendOccluders(std::vector<Matrix4x4> &worldToBoxes) const {
  if (!state_->IsStanding()) {
    return;
  }
  // 箱のモデルは -0.5〜0.5 の立方体なので、箱のワールド行列の逆のあとに 2 倍して -1〜1 にそろえる
  const Matrix4x4 toUnitCube = MakeScaleMatrix({2.0f, 2.0f, 2.0f});
  for (const Box &b : shape_->boxes) {
    const Matrix4x4 boxWorld = Multiply(
        MakeAffineMatrix(b.halfSize * 2.0f, Vector3{0.0f, 0.0f, 0.0f}, b.center), frame_);
    worldToBoxes.push_back(Multiply(Inverse(boxWorld), toUnitCube));
  }
}

void DestructibleStructure::SetPart(int index, EnemyPart *part) {
  if (index < 0 || index >= static_cast<int>(parts_.size())) {
    return;
  }
  if (!parts_[index] && part) {
    aliveParts_++;
  }
  parts_[index] = part;
}

Vector3 DestructibleStructure::GetPartRotation(int) const { return anchor_->GetRotation(); }

void DestructibleStructure::OnPartDestroyed(int index) {
  if (index < 0 || index >= static_cast<int>(parts_.size()) || !parts_[index]) {
    return;
  }
  parts_[index] = nullptr;
  aliveParts_--;

  // 全部壊れたら、今の状態に知らせ、次の状態が返ってきたら入れ替える
  if (aliveParts_ <= 0) {
    if (std::unique_ptr<State> next = state_->OnAllCoresDestroyed()) {
      ChangeState(std::move(next));
    }
  }
}

void DestructibleStructure::BuildBondGraph(const FracturePieceSet &pieceSet) {
  const std::vector<FracturePieceSet::Piece> &pieces = pieceSet.GetPieces();
  const std::vector<Box> &boxes = shape_->boxes;
  constexpr float kFourThirdsPi = 4.0f / 3.0f * std::numbers::pi_v<float>;

  // 1. 破片: 箱ごとに、形セットの破片を箱の大きさに伸ばして置く（箱のモデルは一辺 1 なので、大きさ ＝ 半分の大きさ × 2）
  std::vector<int> firstNodeOfBox(boxes.size());
  for (size_t b = 0; b < boxes.size(); ++b) {
    const Vector3 size = boxes[b].halfSize * 2.0f;
    const float volumeScale = size.x * size.y * size.z;
    firstNodeOfBox[b] = static_cast<int>(bondGraph_.GetNodes().size());
    for (const FracturePieceSet::Piece &piece : pieces) {
      BondGraph::Node node;
      node.position = boxes[b].center + MultiplyEach(piece.centroid, size);
      const float volume = piece.volume * volumeScale;
      node.mass = volume * config_.density;
      node.radius = std::cbrt(volume / kFourThirdsPi);
      bondGraph_.AddNode(node);
      nodeBoxes_.push_back(static_cast<int>(b));
      nodePieces_.push_back(static_cast<int>(&piece - pieces.data()));
    }
  }

  // 2. 箱の中: 割るときに記録した共有する面を、箱の大きさに伸ばす（同じ面を 2 回足さないよう、番号の小さい側から）
  //    伸ばすと面の向きは「大きさで割ってから長さ 1 に直す」、面積は「体積の倍率 × 割った向きの長さ」倍になる
  for (size_t b = 0; b < boxes.size(); ++b) {
    const Vector3 size = boxes[b].halfSize * 2.0f;
    const float volumeScale = size.x * size.y * size.z;
    for (size_t p = 0; p < pieces.size(); ++p) {
      for (const FracturePieceSet::SharedFace &face : pieces[p].sharedFaces) {
        if (face.otherPiece <= static_cast<int>(p)) {
          continue;
        }
        const Vector3 dividedNormal = {face.normal.x / size.x, face.normal.y / size.y,
                                       face.normal.z / size.z};
        const float dividedLength = Length(dividedNormal);
        BondGraph::Bond bond;
        bond.nodeA = firstNodeOfBox[b] + static_cast<int>(p);
        bond.nodeB = firstNodeOfBox[b] + face.otherPiece;
        bond.center = boxes[b].center + MultiplyEach(face.center, size);
        bond.normal = dividedNormal * (1.0f / dividedLength);
        bond.area = face.area * volumeScale * dividedLength;
        if (bond.area <= kMinBondArea) {
          continue;
        }
        bondGraph_.AddBond(bond);
      }
    }
  }

  // 箱の 1 つの面（軸 axis の座標が coord の平面）に乗っている、破片の外側の三角形を集める
  auto collectFace = [&](size_t b, int axis, float coord) {
    std::vector<FaceTriangle> result;
    const Vector3 size = boxes[b].halfSize * 2.0f;
    for (size_t p = 0; p < pieces.size(); ++p) {
      const Model::ModelData &data = pieces[p].model->GetModelData();
      for (size_t i = 0; i + 2 < data.indices.size(); i += 3) {
        FaceTriangle triangle;
        triangle.node = firstNodeOfBox[b] + static_cast<int>(p);
        bool isOnFace = true;
        for (int k = 0; k < 3; ++k) {
          // 形セットの頂点は破片の重心からの位置なので、重心を足して元のモデルの座標にしてから伸ばす
          const Vector4 &v = data.vertices[data.indices[i + k]].position;
          triangle.corners[k] =
              boxes[b].center + MultiplyEach(Vector3{v.x, v.y, v.z} + pieces[p].centroid, size);
          isOnFace = isOnFace && std::abs(Component(triangle.corners[k], axis) - coord) < kOnFaceEpsilon;
        }
        if (isOnFace) {
          result.push_back(triangle);
        }
      }
    }
    return result;
  };

  // 3. 箱どうし: 箱 A の面と箱 B の面がくっついていたら、両方の三角形の重なりで破片どうしを結ぶ
  for (size_t a = 0; a < boxes.size(); ++a) {
    for (size_t b = a + 1; b < boxes.size(); ++b) {
      for (int axis = 0; axis < 3; ++axis) {
        // ほかの 2 軸で重なっていなければ、くっつく面はない
        bool overlapsOtherAxes = true;
        for (int other = 0; other < 3; ++other) {
          if (other != axis) {
            overlapsOtherAxes = overlapsOtherAxes &&
                                std::abs(Component(boxes[a].center, other) - Component(boxes[b].center, other)) <
                                    Component(boxes[a].halfSize, other) + Component(boxes[b].halfSize, other);
          }
        }
        if (!overlapsOtherAxes) {
          continue;
        }
        for (float sign : {1.0f, -1.0f}) {
          // A の +側（sign が負なら -側）の面と、B の反対側の面が同じ座標か
          const float faceA = Component(boxes[a].center, axis) + sign * Component(boxes[a].halfSize, axis);
          const float faceB = Component(boxes[b].center, axis) - sign * Component(boxes[b].halfSize, axis);
          if (std::abs(faceA - faceB) > kOnFaceEpsilon) {
            continue;
          }
          const Vector3 normal = AxisVector(axis) * sign; // A → B
          const std::vector<FaceTriangle> trianglesA = collectFace(a, axis, faceA);
          const std::vector<FaceTriangle> trianglesB = collectFace(b, axis, faceA);

          // 破片の組ごとに、重なった面積と「中心 × 面積」を足す
          std::map<std::pair<int, int>, std::pair<float, Vector3>> sums;
          for (const FaceTriangle &ta : trianglesA) {
            for (const FaceTriangle &tb : trianglesB) {
              float area = 0.0f;
              Vector3 center{};
              if (OverlapTriangles(ta, tb, normal, area, center)) {
                auto &sum = sums[{ta.node, tb.node}];
                sum.first += area;
                sum.second += center * area;
              }
            }
          }
          for (const auto &[nodes, sum] : sums) {
            BondGraph::Bond bond;
            bond.nodeA = nodes.first;
            bond.nodeB = nodes.second;
            bond.center = sum.second * (1.0f / sum.first);
            bond.normal = normal;
            bond.area = sum.first;
            bondGraph_.AddBond(bond);
          }
        }
      }
    }
  }

  // 4. 根元: 一番下の面に乗っている破片を、面積の分だけ固定と結ぶ
  float bottom = 0.0f;
  for (size_t b = 0; b < boxes.size(); ++b) {
    const float boxBottom = boxes[b].center.y - boxes[b].halfSize.y;
    bottom = (b == 0) ? boxBottom : (std::min)(bottom, boxBottom);
  }
  for (size_t b = 0; b < boxes.size(); ++b) {
    if (std::abs(boxes[b].center.y - boxes[b].halfSize.y - bottom) > kOnFaceEpsilon) {
      continue;
    }
    std::map<int, std::pair<float, Vector3>> sums;
    for (const FaceTriangle &triangle : collectFace(b, 1, bottom)) {
      const float area = Length(Cross(triangle.corners[1] - triangle.corners[0],
                                      triangle.corners[2] - triangle.corners[0])) * 0.5f;
      const Vector3 center = (triangle.corners[0] + triangle.corners[1] + triangle.corners[2]) * (1.0f / 3.0f);
      auto &sum = sums[triangle.node];
      sum.first += area;
      sum.second += center * area;
    }
    for (const auto &[node, sum] : sums) {
      if (sum.first <= kMinBondArea) {
        continue;
      }
      BondGraph::Bond bond;
      bond.nodeA = node;
      bond.nodeB = BondGraph::kAnchor;
      bond.center = sum.second * (1.0f / sum.first);
      bond.normal = {0.0f, -1.0f, 0.0f};
      bond.area = sum.first;
      bondGraph_.AddBond(bond);
    }
  }
}

void DestructibleStructure::DrawDebugBonds(LineRenderer &lines) const {
  // 崩れ始めたら、切れていないつながりを今の破片の位置で描く。動かない所は負担の割合で 白 → 赤
  if (collapse_) {
    const BondGraph &graph = collapse_->GetGraph();
    for (const BondGraph::Bond &bond : graph.GetBonds()) {
      if (bond.isBroken) {
        continue;
      }
      Vector3 a{};
      Quaternion orientation{};
      collapse_->GetNodePose(bond.nodeA, a, orientation);
      if (bond.nodeB == BondGraph::kAnchor) {
        const int bondIndex = static_cast<int>(&bond - graph.GetBonds().data());
        lines.DrawLine(a, TransformPoint(bond.center, frame_), StressColor(collapse_->GetStressRatio(bondIndex)));
        continue;
      }
      Vector3 b{};
      collapse_->GetNodePose(bond.nodeB, b, orientation);
      const int bondIndex = static_cast<int>(&bond - graph.GetBonds().data());
      const Vector4 color = !collapse_->IsNodeMoving(bond.nodeA) ? StressColor(collapse_->GetStressRatio(bondIndex))
                            : nodeBoxes_[bond.nodeA] == nodeBoxes_[bond.nodeB] ? kBondInBoxColor
                                                                                : kBondBetweenBoxColor;
      lines.DrawLine(a, b, color);
    }
    return;
  }

  const std::vector<BondGraph::Node> &nodes = bondGraph_.GetNodes();
  for (const BondGraph::Bond &bond : bondGraph_.GetBonds()) {
    const Vector3 a = TransformPoint(nodes[bond.nodeA].position, frame_);
    const Vector3 center = TransformPoint(bond.center, frame_);
    if (bond.nodeB == BondGraph::kAnchor) {
      lines.DrawLine(a, center, kBondAnchorColor);
      continue;
    }
    const Vector3 b = TransformPoint(nodes[bond.nodeB].position, frame_);
    const Vector4 &color =
        nodeBoxes_[bond.nodeA] == nodeBoxes_[bond.nodeB] ? kBondInBoxColor : kBondBetweenBoxColor;
    lines.DrawLine(a, center, color);
    lines.DrawLine(center, b, color);
  }
}

void DestructibleStructure::BeginCollapse() {
  collapseTime_ = 0.0f;
  lastStepMilliseconds_ = 0.0f;
  maxStepMilliseconds_ = 0.0f;
  if (!pieceSet_ || bondGraph_.GetNodes().empty()) {
    return;
  }
  collapse_ = std::make_unique<CollapseSimulation>();
  collapse_->Start(bondGraph_, frame_);

  // 重心が芯の近くにある破片は、つながりを全部切る（芯と一緒に壊れた所）
  const std::vector<BondGraph::Node> &nodes = bondGraph_.GetNodes();
  for (int node = 0; node < static_cast<int>(nodes.size()); ++node) {
    for (const EnemyPart::Spec &core : shape_->cores) {
      if (Length(nodes[node].position - core.localPosition) > config_.coreBreakRadius) {
        continue;
      }
      for (int bond : bondGraph_.GetBondsOfNode(node)) {
        collapse_->BreakBond(bond);
      }
      break;
    }
  }
  collapse_->UpdateIslands();

  // 破片ごとに、形セットの形を借りて、元の箱の大きさに伸ばした描く物を作る
  const std::vector<FracturePieceSet::Piece> &pieces = pieceSet_->GetPieces();
  pieceViews_.clear();
  pieceViews_.resize(nodes.size());
  for (size_t node = 0; node < nodes.size(); ++node) {
    const FracturePieceSet::Piece &piece = pieces[nodePieces_[node]];
    const Vector3 size = shape_->boxes[nodeBoxes_[node]].halfSize * 2.0f;
    auto makeObject = [&](Model *model) {
      auto object = std::make_unique<Object3d>();
      object->Initialize(renderer_);
      object->SetModel(model);
      object->SetScale(size);
      object->SetColor(kBodyColor);
      object->SetSpecularScale(0.0f);
      return object;
    };
    pieceViews_[node].outer = makeObject(piece.model.get());
    if (piece.capModel) {
      pieceViews_[node].cap = makeObject(piece.capModel.get());
    }
  }
  UpdatePieceViews();
}

bool DestructibleStructure::UpdateCollapse() {
  if (!collapse_) {
    return true;
  }
  const auto start = std::chrono::steady_clock::now();
  collapse_->Step(MakeStepSettings());
  const std::chrono::duration<float, std::milli> elapsed = std::chrono::steady_clock::now() - start;
  lastStepMilliseconds_ = elapsed.count();
  maxStepMilliseconds_ = (std::max)(maxStepMilliseconds_, lastStepMilliseconds_);
  UpdatePieceViews();
  collapseTime_ += kFixedDeltaTime;
  return collapseTime_ >= config_.chunkLifetime;
}

CollapseSimulation::StepSettings DestructibleStructure::MakeStepSettings() const {
  CollapseSimulation::StepSettings settings;
  settings.gravity = {0.0f, -kGravity_ * config_.gravityScale, 0.0f};
  settings.deltaTime = kFixedDeltaTime;
  settings.limits.tension = config_.tensionLimit * kMegaPascal_;
  settings.limits.compression = config_.compressionLimit * kMegaPascal_;
  settings.limits.shear = config_.shearLimit * kMegaPascal_;
  return settings;
}

void DestructibleStructure::UpdatePieceViews() {
  for (size_t node = 0; node < pieceViews_.size(); ++node) {
    Vector3 position{};
    Quaternion orientation{};
    collapse_->GetNodePose(static_cast<int>(node), position, orientation);
    for (Object3d *object : {pieceViews_[node].outer.get(), pieceViews_[node].cap.get()}) {
      if (!object) {
        continue;
      }
      object->SetTranslation(position);
      object->SetRotationQuaternion(orientation);
      object->Update();
    }
  }
}

void DestructibleStructure::LoadConfig(Config &config) {
  std::ifstream file(kConfigPath);
  if (!file.is_open()) {
    return;
  }
  nlohmann::json root;
  try {
    file >> root;
  } catch (...) {
    return;
  }
  auto readFloat = [&root](const char *key, float &value) {
    if (root.contains(key)) {
      value = root[key].get<float>();
    }
  };
  auto readInt = [&root](const char *key, int &value) {
    if (root.contains(key)) {
      value = root[key].get<int>();
    }
  };
  readInt("chunkSeedCount", config.chunkSeedCount);
  readFloat("density", config.density);
  readFloat("gravityScale", config.gravityScale);
  readFloat("coreBreakRadius", config.coreBreakRadius);
  readFloat("tensionLimit", config.tensionLimit);
  readFloat("compressionLimit", config.compressionLimit);
  readFloat("shearLimit", config.shearLimit);
  readFloat("chunkLifetime", config.chunkLifetime);
}

void DestructibleStructure::SaveConfig(const Config &config) {
  nlohmann::json root;
  root["chunkSeedCount"] = config.chunkSeedCount;
  root["density"] = config.density;
  root["gravityScale"] = config.gravityScale;
  root["coreBreakRadius"] = config.coreBreakRadius;
  root["tensionLimit"] = config.tensionLimit;
  root["compressionLimit"] = config.compressionLimit;
  root["shearLimit"] = config.shearLimit;
  root["chunkLifetime"] = config.chunkLifetime;
  std::ofstream file(kConfigPath);
  if (file.is_open()) {
    file << std::setw(4) << root << std::endl;
  }
}

void DestructibleStructure::ExportBondGraph() const {
  // 一時フォルダに、破片・つながり・芯・設定値を 1 行ずつ書き出す（ゲームの外で崩れの計算を試すため）
  const std::filesystem::path path = std::filesystem::temp_directory_path() / ("bond_graph_" + shapeName_ + ".txt");
  std::ofstream file(path);
  if (!file) {
    return;
  }
  file << std::setprecision(9);
  const CollapseSimulation::StepSettings settings = MakeStepSettings();
  file << "settings " << settings.gravity.y << ' ' << settings.limits.tension << ' ' << settings.limits.compression
       << ' ' << settings.limits.shear << ' ' << config_.coreBreakRadius << '\n';
  for (const BondGraph::Node &node : bondGraph_.GetNodes()) {
    file << "node " << node.position.x << ' ' << node.position.y << ' ' << node.position.z << ' ' << node.mass << ' '
         << node.radius << '\n';
  }
  for (const BondGraph::Bond &bond : bondGraph_.GetBonds()) {
    file << "bond " << bond.nodeA << ' ' << bond.nodeB << ' ' << bond.center.x << ' ' << bond.center.y << ' '
         << bond.center.z << ' ' << bond.normal.x << ' ' << bond.normal.y << ' ' << bond.normal.z << ' ' << bond.area
         << '\n';
  }
  for (const EnemyPart::Spec &core : shape_->cores) {
    file << "core " << core.localPosition.x << ' ' << core.localPosition.y << ' ' << core.localPosition.z << '\n';
  }
}

void DestructibleStructure::DrawImGui() {
#ifdef USE_IMGUI
  if (!ImGui::CollapsingHeader(shapeName_.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
    return;
  }
  // 崩れの計算の様子
  const int nodeCount = static_cast<int>(bondGraph_.GetNodes().size());
  int aliveBonds = 0;
  const BondGraph &graph = collapse_ ? collapse_->GetGraph() : bondGraph_;
  for (const BondGraph::Bond &bond : graph.GetBonds()) {
    aliveBonds += bond.isBroken ? 0 : 1;
  }
  ImGui::Text("破片 %d / つながり %d / %d 本", nodeCount, aliveBonds, static_cast<int>(graph.GetBonds().size()));
  if (collapse_) {
    ImGui::Text("塊 %d / 負担の割合の最大 %.2f", static_cast<int>(collapse_->GetClusterCount()),
                collapse_->GetMaxStressRatio());
    ImGui::Text("計算の時間 %.3f ms（最大 %.3f ms）", lastStepMilliseconds_, maxStepMilliseconds_);
  }

  // 調整値（すぐ効く。破片の数・密度は次の読み込みから）
  ImGui::DragFloat("重力の倍率", &config_.gravityScale, 0.05f, 0.1f, 20.0f);
  ImGui::DragFloat("芯の周りを切る半径 (m)", &config_.coreBreakRadius, 0.1f, 0.0f, 50.0f);
  ImGui::DragFloat("引っ張りの限界 (MPa)", &config_.tensionLimit, 0.01f, 0.01f, 100.0f);
  ImGui::DragFloat("押しつぶしの限界 (MPa)", &config_.compressionLimit, 0.1f, 0.01f, 1000.0f);
  ImGui::DragFloat("ずれの限界 (MPa)", &config_.shearLimit, 0.01f, 0.01f, 100.0f);
  ImGui::DragFloat("動く破片を描く秒数", &config_.chunkLifetime, 0.1f, 0.5f, 30.0f);
  if (ImGui::Button("Save Structure Config")) {
    SaveConfig(config_);
  }
  ImGui::SameLine();
  if (ImGui::Button("Export Bond Graph")) {
    ExportBondGraph();
  }
#endif // USE_IMGUI
}
