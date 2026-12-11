#pragma once

#include <cstdint>
#include <glm/glm.hpp>

struct EngineContext;
class World;
class Entity;

// 武器通用状态。具体武器逻辑在 hl2game 的 IWeapon 实现里。
struct WeaponState {
    uint32_t currentWeaponId = 0;   // 0=pistol 1=shotgun 2=gravitygun，hl2game 映射
    float    fireCooldown    = 0.0f;

    // 重力枪/抓取类武器通用状态
    uint32_t heldEntityId = 0;
    uint32_t heldBodyId   = 0;      // uint32_t，0=无效
    float    holdDistance = 0.0f;
};

// 武器接口：hl2game 的 weapon_pistol / weapon_physcannon 实现
class IWeapon {
public:
    virtual ~IWeapon() = default;

    virtual void Update(World& world, Entity* owner, float dt) = 0;
    virtual void PrimaryFire(World& world, Entity* owner) = 0;
    virtual void SecondaryFire(World& world, Entity* owner) {}
    virtual void OnHolster(World& world) {}

    virtual const char* GetViewModelPath() const = 0;
    virtual const char* GetFireSound() const = 0;
    virtual const char* GetReloadSound() const = 0;
};