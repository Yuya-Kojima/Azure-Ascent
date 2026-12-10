#pragma once
#include "ICamera.h"
#include "Math/Matrix4x4.h"
#include "Math/Transform.h"

namespace Engine {

class GameCamera : public ICamera {

public:
  GameCamera();

  void Update();

  void SetRotate(const Engine::Vector3 &rotate) { transform_.rotate = rotate; }
  void SetTranslate(const Engine::Vector3 &translate) {
    transform_.translate = translate;
  }
  void SetFovY(float fovY) { fov_ = fovY; }
  float GetFovY() const { return fov_; }
  void SetAspectRatio(float aspect) { aspectRatio_ = aspect; }
  void SetNearClip(float nearClipValue) { nearClip_ = nearClipValue; }
  void SetFarClip(float farClipValue) { farClip_ = farClipValue; }

  const Engine::Matrix4x4 &GetWorldMatrix() const { return worldMatrix_; }
  const Engine::Matrix4x4 &GetViewMatrix() const override { return viewMatrix_; }
  const Engine::Matrix4x4 &GetProjectionMatrix() const override {
    return projectionMatrix_;
  }
  const Engine::Matrix4x4 &GetViewProjectionMatrix() const override {
    return viewProjectionMatrix_;
  }
  const Engine::Vector3 &GetRotate() const { return transform_.rotate; }
  Engine::Vector3 GetTranslate() const override { return transform_.translate; }

private:
  Engine::Transform transform_;
  Engine::Matrix4x4 worldMatrix_;
  Engine::Matrix4x4 viewMatrix_;

private:
  Engine::Matrix4x4 projectionMatrix_;
  float fov_;
  float aspectRatio_;
  float nearClip_;
  float farClip_;

private:
  Engine::Matrix4x4 viewProjectionMatrix_;
};

} // namespace Engine