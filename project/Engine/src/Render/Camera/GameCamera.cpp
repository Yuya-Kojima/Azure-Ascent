#include "Camera/GameCamera.h"
#include "Math/MathUtil.h"
#include "Core/WindowSystem.h"

namespace Engine {

GameCamera::GameCamera()
	: transform({ {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -10.0f} }),
	fov(0.45f), aspectRatio(float(Engine::WindowSystem::kClientWidth) /
		float(Engine::WindowSystem::kClientHeight)),
	nearClip(0.1f), farClip(1000.0f),
	worldMatrix(Engine::MakeAffineMatrix(transform.scale, transform.rotate,
		transform.translate)),
	viewMatrix(Engine::Inverse(worldMatrix)),
	projectionMatrix(
		Engine::MakePerspectiveFovMatrix(fov, aspectRatio, nearClip, farClip)),
	viewProjectionMatrix(Engine::Multiply(viewMatrix, projectionMatrix)) {
}

void GameCamera::Update() {

	worldMatrix =
		Engine::MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);

	viewMatrix = Engine::Inverse(worldMatrix);

	projectionMatrix =
		Engine::MakePerspectiveFovMatrix(fov, aspectRatio, nearClip, farClip);

	viewProjectionMatrix = Engine::Multiply(viewMatrix, projectionMatrix);
}

} // namespace Engine