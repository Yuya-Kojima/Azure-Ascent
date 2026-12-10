#include "Particle/BillboardParticleEmitter.h"
#include "Particle/ParticleManager.h"
#include "Math/MathUtil.h"

namespace Engine {

void BillboardParticleEmitter::Initialize(const std::string& textureFilePath,
                                          uint32_t maxParticles) {
    BaseInitialize(textureFilePath, maxParticles);
    CreateVertexBuffer(MakeQuadVertices());
}

void BillboardParticleEmitter::Update(const Engine::Matrix4x4& viewMatrix, const Engine::Matrix4x4& projectionMatrix) {
    Engine::Matrix4x4 cameraMatrix = Engine::Inverse(viewMatrix);
    Engine::Matrix4x4 billboardMatrix = cameraMatrix;
    billboardMatrix.m[3][0] = 0;
    billboardMatrix.m[3][1] = 0;
    billboardMatrix.m[3][2] = 0;
    billboardMatrix.m[0][3] = 0.0f;
    billboardMatrix.m[1][3] = 0.0f;
    billboardMatrix.m[2][3] = 0.0f;
    billboardMatrix.m[3][3] = 1.0f;

    auto pm = ParticleManager::GetInstance();
    if (pm->GetPerViewData()) {
        pm->GetPerViewData()->viewProjection = Engine::Multiply(viewMatrix, projectionMatrix);
        pm->GetPerViewData()->billboardMatrix = billboardMatrix;
        pm->GetPerViewData()->cameraPosition = {cameraMatrix.m[3][0], cameraMatrix.m[3][1], cameraMatrix.m[3][2]};
    }
}

} // namespace Engine