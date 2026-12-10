#pragma once
#include "Core/Dx12Core.h"

namespace Engine {

class ModelRenderer {

public:
  /// <summary>
  /// 初期化
  /// </summary>
  void Initialize(Engine::Dx12Core *dx12Core);

  Engine::Dx12Core *GetDx12Core() const { return dx12Core_; }

private:
  Engine::Dx12Core *dx12Core_;
};

} // namespace Engine