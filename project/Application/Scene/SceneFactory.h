#pragma once
#include "Scene/AbstractSceneFactory.h"
#include <memory>

class SceneFactory : public Engine::AbstractSceneFactory {

public:
  /// <summary>
  /// シーン生成
  /// </summary>
  /// <param name="sceneName"></param>
  /// <returns></returns>
  std::unique_ptr<Engine::BaseScene> CreateScene(const std::string &sceneName) override;
};
