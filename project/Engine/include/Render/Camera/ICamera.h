#pragma once
#include "Math/MathUtil.h"

class ICamera {
public:
  virtual ~ICamera() = default;

  virtual const Matrix4x4 &GetViewMatrix() const = 0;
  virtual const Matrix4x4 &GetProjectionMatrix() const = 0;
  virtual const Matrix4x4 &GetViewProjectionMatrix() const = 0;

  virtual Vector3 GetTranslate() const = 0;

  // カメラのワールドでの位置と各軸の向き
  struct WorldAxes {
      Vector3 position;
      Vector3 right;
      Vector3 up;
      Vector3 forward;

      // position から右・上・前の向きへ local だけ動かした位置
      Vector3 ToWorld(const Vector3 &local) const {
          return position + right * local.x + up * local.y + forward * local.z;
      }
      // world が position から右・上・前の向きへどれだけ離れているか（3 つの向きが直交している前提）
      Vector3 ToLocal(const Vector3 &world) const {
          const Vector3 diff = world - position;
          return {Dot(diff, right), Dot(diff, up), Dot(diff, forward)};
      }
  };

  // ビュー行列の逆行列から、カメラの位置と各軸の向きを取り出す
  WorldAxes GetWorldAxes() const {
      Matrix4x4 invView = Inverse(GetViewMatrix());
      return {{invView.m[3][0], invView.m[3][1], invView.m[3][2]},
              {invView.m[0][0], invView.m[0][1], invView.m[0][2]},
              {invView.m[1][0], invView.m[1][1], invView.m[1][2]},
              {invView.m[2][0], invView.m[2][1], invView.m[2][2]}};
  }
  Vector3 GetRight() const { return GetWorldAxes().right; }
  Vector3 GetUp() const { return GetWorldAxes().up; }
  Vector3 GetForward() const { return GetWorldAxes().forward; }
};
