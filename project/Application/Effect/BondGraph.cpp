#include "BondGraph.h"
#include <queue>

void BondGraph::Clear() {
  nodes_.clear();
  bonds_.clear();
  bondsOfNode_.clear();
}

int BondGraph::AddNode(const Node &node) {
  nodes_.push_back(node);
  bondsOfNode_.emplace_back();
  return static_cast<int>(nodes_.size()) - 1;
}

void BondGraph::AddBond(const Bond &bond) {
  const int index = static_cast<int>(bonds_.size());
  bonds_.push_back(bond);
  // 両端の破片から、このつながりをたどれるようにする（根元はたどらない）
  bondsOfNode_[bond.nodeA].push_back(index);
  if (bond.nodeB != kAnchor) {
    bondsOfNode_[bond.nodeB].push_back(index);
  }
}

std::vector<BondGraph::Island> BondGraph::FindIslands() const {
  std::vector<Island> islands;
  std::vector<bool> isVisited(nodes_.size(), false);
  for (int start = 0; start < static_cast<int>(nodes_.size()); ++start) {
    if (isVisited[start]) {
      continue;
    }
    // まだ島に入っていない破片から、切れていないつながりを順にたどる
    Island island;
    std::queue<int> pending;
    pending.push(start);
    isVisited[start] = true;
    while (!pending.empty()) {
      const int node = pending.front();
      pending.pop();
      island.nodes.push_back(node);
      for (int bondIndex : bondsOfNode_[node]) {
        const Bond &bond = bonds_[bondIndex];
        if (bond.isBroken) {
          continue;
        }
        if (bond.nodeB == kAnchor) {
          island.isAnchored = true;
          continue;
        }
        const int other = (bond.nodeA == node) ? bond.nodeB : bond.nodeA;
        if (!isVisited[other]) {
          isVisited[other] = true;
          pending.push(other);
        }
      }
    }
    islands.push_back(std::move(island));
  }
  return islands;
}
