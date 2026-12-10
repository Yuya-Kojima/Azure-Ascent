#pragma once

#include "Math/Vector3.h"
#include "Math/Quaternion.h"
#include <vector>
#include <map>
#include <string>

namespace Engine {

template <typename tValue>
struct Keyframe {
	float time;
	tValue value;
};

using KeyframeVector3 = Keyframe<Engine::Vector3>;
using KeyframeQuaternion = Keyframe<Engine::Quaternion>;

template<typename tValue>
struct AnimationCurve {
	std::vector<Keyframe<tValue>> keyframes;
};

struct NodeAnimation {
	AnimationCurve<Engine::Vector3> translate;
	AnimationCurve<Engine::Quaternion> rotate;
	AnimationCurve<Engine::Vector3> scale;
};

struct Animation {
	float duration = 0.0f; // アニメーション全体の尺 (単位は秒)。0 はアニメーションなし
	// NodeAnimationの集合。Node名でひけるようにしておく
	std::map<std::string, NodeAnimation> nodeAnimations;
};

} // namespace Engine