#pragma once
#include "ICamera.h"
#include "Math/Matrix4x4.h"
#include "Math/Transform.h"

namespace Engine {

class GameCamera : public ICamera {

public:
  GameCamera();

  void Update();

  void SetRotate(const Engine::Vector3 &rotate) { transform.rotate = rotate; }
  void SetTranslate(const Engine::Vector3 &translate) {
    transform.translate = translate;
  }
  void SetFovY(float fovY) { fov = fovY; }
  float GetFovY() const { return fov; }
  void SetAspectRatio(float aspect) { aspectRatio = aspect; }
  void SetNearClip(float nearClipValue) { nearClip = nearClipValue; }
  void SetFarClip(float farClipValue) { farClip = farClipValue; }

  const Engine::Matrix4x4 &GetWorldMatrix() const { return worldMatrix; }
  const Engine::Matrix4x4 &GetViewMatrix() const override { return viewMatrix; }
  const Engine::Matrix4x4 &GetProjectionMatrix() const override {
    return projectionMatrix;
  }
  const Engine::Matrix4x4 &GetViewProjectionMatrix() const override {
    return viewProjectionMatrix;
  }
  const Engine::Vector3 &GetRotate() const { return transform.rotate; }
  Engine::Vector3 GetTranslate() const override { return transform.translate; }

private:
  Engine::Transform transform;
  Engine::Matrix4x4 worldMatrix;
  Engine::Matrix4x4 viewMatrix;

private:
  Engine::Matrix4x4 projectionMatrix;
  float fov;
  float aspectRatio;
  float nearClip;
  float farClip;

private:
  Engine::Matrix4x4 viewProjectionMatrix;
};

} // namespace Engine