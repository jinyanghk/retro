// games/hl2/func_brush.h
#pragma once
#include "Entity.h"

class func_brush : public Entity {
public:
    void Spawn(World& world, const EntitySpawnData& data) override;
    void AcceptInput(World& world, const std::string& inputName,
                     Entity* activator, const std::string& param) override;

    // brush 实体没有磁盘模型；*N 是 BSP 内嵌 brush model 索引，不是 assimp 路径
    std::string GetRenderModel() const override { return ""; }

private:
    void ApplySolid(World& world);
    bool m_solid = true;   // 当前物理是否参与碰撞
    // m_bodyId 复用 Entity 基类的 protected 成员
};