#include "Camera/GameCamera.h"
#include "Math/MathUtil.h"
#include "Core/WindowSystem.h"

namespace Engine {

GameCamera::GameCamera()
	: transform_({ {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -10.0f} }),
	fov_(0.45f), aspectRatio_(float(Engine::WindowSystem::kClientWidth) /
		float(Engine::WindowSystem::kClientHeight)),
	nearClip_(0.1f), farClip_(1000.0f),
	worldMatrix_(Engine::MakeAffineMatrix(transform_.scale, transform_.rotate,
		transform_.translate)),
	viewMatrix_(Engine::Inverse(worldMatrix_)),
	projectionMatrix_(
		Engine::MakePerspectiveFovMatrix(fov_, aspectRatio_, nearClip_, farClip_)),
	viewProjectionMatrix_(Engine::Multiply(viewMatrix_, projectionMatrix_)) {
}

void GameCamera::Update() {

	worldMatrix_ =
		Engine::MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);

	viewMatrix_ = Engine::Inverse(worldMatrix_);

	projectionMatrix_ =
		Engine::MakePerspectiveFovMatrix(fov_, aspectRatio_, nearClip_, farClip_);

	viewProjectionMatrix_ = Engine::Multiply(viewMatrix_, projectionMatrix_);
}

} // namespace Engine