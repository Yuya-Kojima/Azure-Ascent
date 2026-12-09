#include "CollapseSimulation.h"
#include "Math/MathUtil.h"
#include <algorithm>

void CollapseSimulation::Start(const BondGraph &graph, const Matrix4x4 &frame) {
  graph_ = graph;
  frame_ = frame;
  frameRotation_ = MakeRotationFromMatrix(frame);
  clusters_.clear();
  clusterOfNode_.assign(graph_.GetNodes().size(), -1);
  memberOfNode_.assign(graph_.GetNodes().size(), 0);
  maxStressRatio_ = 0.0f;
  isStressDirty_ = true;
  UpdateIslands();
}

void CollapseSimulation::SolveStress(const StepSettings &settings) {
  // 計算に入れるのは動かない破片だけ。重力はワールドの向きなので、graph_ の座標に直して渡す
  std::vector<bool> isNodeActive(clusterOfNode_.size());
  for (size_t i = 0; i < clusterOfNode_.size(); ++i) {
    isNodeActive[i] = clusterOfNode_[i] < 0;
  }
  const Vector3 localGravity = RotateVector(Conjugate(frameRotation_), settings.gravity);
  stressSolver_.Solve(graph_, isNodeActive, localGravity, settings.limits);
}

void CollapseSimulation::UpdateIslands() {
  const std::vector<BondGraph::Node> &nodes = graph_.GetNodes();
  std::vector<RigidCluster> nextClusters;
  std::vector<int> nextClusterOfNode(nodes.size(), -1);
  std::vector<int> nextMemberOfNode(nodes.size(), 0);

  for (const BondGraph::Island &island : graph_.FindIslands()) {
    // 根元とつながった島は動かない
    if (island.isAnchored) {
      continue;
    }

    // 島は分かれるだけなので、同じ塊の破片の数が変わっていなければ、その塊のまま
    const int parent = clusterOfNode_[island.nodes.front()];
    const int nextIndex = static_cast<int>(nextClusters.size());
    if (parent >= 0 && clusters_[parent].GetNodes().size() == island.nodes.size()) {
      nextClusters.push_back(clusters_[parent]);
    } else {
      // 破片の今の位置と向きから新しい塊を作り、分かれる前の塊の動きを引き継ぐ
      std::vector<RigidCluster::Member> members;
      Quaternion orientation = frameRotation_;
      for (int node : island.nodes) {
        RigidCluster::Member member;
        member.node = node;
        GetNodePose(node, member.position, orientation);
        member.mass = nodes[node].mass;
        member.radius = nodes[node].radius;
        members.push_back(member);
      }
      RigidCluster cluster;
      cluster.Build(members, orientation);
      if (parent >= 0) {
        const RigidCluster &from = clusters_[parent];
        cluster.SetVelocity(from.GetVelocityAt(cluster.GetPosition()), from.GetAngularVelocity());
      }
      nextClusters.push_back(std::move(cluster));
    }

    // 塊の中の番号は、塊が持つ破片の並び順
    const std::vector<int> &clusterNodes = nextClusters.back().GetNodes();
    for (size_t k = 0; k < clusterNodes.size(); ++k) {
      nextClusterOfNode[clusterNodes[k]] = nextIndex;
      nextMemberOfNode[clusterNodes[k]] = static_cast<int>(k);
    }
  }

  clusters_ = std::move(nextClusters);
  clusterOfNode_ = std::move(nextClusterOfNode);
  memberOfNode_ = std::move(nextMemberOfNode);
}

void CollapseSimulation::ApplyImpulseToNode(int node, const Vector3 &impulse) {
  const int cluster = clusterOfNode_[node];
  if (cluster < 0) {
    return;
  }
  clusters_[cluster].ApplyImpulse(clusters_[cluster].GetMemberPosition(memberOfNode_[node]), impulse);
}

void CollapseSimulation::Step(const StepSettings &settings) {
  // 1. つながりが切れたか、重力・限界が変わったときだけ、動かない島の負担を求め直す（動かない破片は動かないので、変わらなければ答えも同じ）
  const bool isSameLoad = settings.gravity.x == solvedSettings_.gravity.x &&
                          settings.gravity.y == solvedSettings_.gravity.y &&
                          settings.gravity.z == solvedSettings_.gravity.z &&
                          settings.limits.tension == solvedSettings_.limits.tension &&
                          settings.limits.compression == solvedSettings_.limits.compression &&
                          settings.limits.shear == solvedSettings_.limits.shear;
  if (isStressDirty_ || !isSameLoad) {
    SolveStress(settings);
    solvedSettings_ = settings;
    isStressDirty_ = false;
  }

  // 2. 限界を超えたつながりを切る
  maxStressRatio_ = 0.0f;
  bool isBroken = false;
  const std::vector<BondGraph::Bond> &bonds = graph_.GetBonds();
  for (size_t b = 0; b < bonds.size(); ++b) {
    if (bonds[b].isBroken) {
      continue;
    }
    const float ratio = stressSolver_.GetStress(static_cast<int>(b)).ratio;
    maxStressRatio_ = (std::max)(maxStressRatio_, ratio);
    if (ratio > 1.0f) {
      BreakBond(static_cast<int>(b));
      isBroken = true;
    }
  }

  // 3. 切れたら島を数え直す（根元から離れた島が新しい塊になる）
  if (isBroken) {
    UpdateIslands();
  }

  // 4. 塊を動かす
  for (RigidCluster &cluster : clusters_) {
    cluster.Integrate(settings.gravity, settings.deltaTime);
  }
}

void CollapseSimulation::GetNodePose(int node, Vector3 &position, Quaternion &orientation) const {
  const int cluster = clusterOfNode_[node];
  if (cluster < 0) {
    // 動かない破片は、最初に置いた位置と向きのまま
    position = TransformPoint(graph_.GetNodes()[node].position, frame_);
    orientation = frameRotation_;
    return;
  }
  position = clusters_[cluster].GetMemberPosition(memberOfNode_[node]);
  orientation = clusters_[cluster].GetOrientation();
}
