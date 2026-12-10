#include "Spawn/EnemyPartBuilder.h"
#include "Object3d/Object3d.h"

std::vector<std::unique_ptr<EnemyPart>> BuildEnemyParts(IEnemyPartOwner &owner,
                                                        const std::string &modelPath,
                                                        const SpawnContext &context) {
  std::vector<std::unique_ptr<EnemyPart>> parts;
  const int count = owner.GetPartCount();
  parts.reserve(count);
  for (int i = 0; i < count; ++i) {
    const EnemyPart::Spec spec = owner.GetPartSpec(i);

    auto part = std::make_unique<EnemyPart>();
    part->Initialize();
    part->SetTag(Engine::ActorTag::Enemy);
    auto model = std::make_unique<Engine::Object3d>();
    model->Initialize(context.object3dRenderer);
    model->SetModel(modelPath);
    model->SetSpecularScale(0.0f);
    part->SetModel(std::move(model));
    part->SetBaseColor(spec.color);
    part->SetCamera(context.camera);
    part->SetPlayer(context.player);

    // 部品に持ち主を、持ち主に部品を教える
    part->Setup(&owner, i, spec.role, spec.localPosition, spec.halfSize);
    owner.SetPart(i, part.get());

    parts.push_back(std::move(part));
  }
  return parts;
}
