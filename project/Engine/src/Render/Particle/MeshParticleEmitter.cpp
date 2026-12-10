#include "Particle/MeshParticleEmitter.h"
#include "Particle/ParticleManager.h"
#include "Math/MathUtil.h"
#include "Render/Primitive/Ring.h"
#include "Render/Primitive/Sphere.h"
#include "Render/Primitive/Cylinder.h"
#include <cstring>

namespace Engine {

void MeshParticleEmitter::InitializeAsPlane(const std::string& textureFilePath) {
    BaseInitialize(textureFilePath, kDefaultMaxParticles);
    materialData_->isBillboard = 0;
    CreateVertexBuffer(MakeQuadVertices());
}

void MeshParticleEmitter::InitializeAsRing(const std::string& textureFilePath, 
    uint32_t divide, float outerRadius, float innerRadius) {
    BaseInitialize(textureFilePath, kDefaultMaxParticles);
    materialData_->isBillboard = 0;
    
    Ring ring;
    ring.Build(divide, outerRadius, innerRadius);
    CreateVertexBuffer(ring.GetVertices());
}

void MeshParticleEmitter::InitializeAsSphere(const std::string& textureFilePath, uint32_t divide, float radius) {
    BaseInitialize(textureFilePath, kDefaultMaxParticles);
    materialData_->isBillboard = 0;

    Sphere sphere;
    sphere.Build(divide, radius);
    CreateVertexBuffer(sphere.GetVertices());
}

void MeshParticleEmitter::InitializeAsCylinder(const std::string& textureFilePath, 
    uint32_t divide, float topRadius, float bottomRadius, float height) {
    BaseInitialize(textureFilePath, kDefaultMaxParticles);
    materialData_->isBillboard = 0;
    
    Cylinder cylinder;
    cylinder.Build(divide, topRadius, bottomRadius, height);
    CreateVertexBuffer(cylinder.GetVertices());
}

void MeshParticleEmitter::Update(const Engine::Matrix4x4& viewMatrix, const Engine::Matrix4x4& projectionMatrix) {
    auto pm = ParticleManager::GetInstance();
    if (pm->GetPerViewData()) {
        pm->GetPerViewData()->viewProjection = Engine::Multiply(viewMatrix, projectionMatrix);
        Engine::Matrix4x4 cameraMatrix = Engine::Inverse(viewMatrix);
        pm->GetPerViewData()->cameraPosition = {cameraMatrix.m[3][0], cameraMatrix.m[3][1], cameraMatrix.m[3][2]};
    }
}

} // namespace Engine