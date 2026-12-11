#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>

#include "Weapon.h"

class World;
class Entity;

// 通用武器调度器。libbase 实现，hl2game 往里注册具体武器。
class WeaponSystem {
public:
    void RegisterWeapon(uint32_t id, std::unique_ptr<IWeapon> weapon);
    void SwitchTo(uint32_t id, World& world);
    void Update(World& world, Entity* owner, float dt);

    IWeapon*       Current();
    const IWeapon* Current() const;
    uint32_t       CurrentId() const { return m_current; }

    // 供 hl2game 读当前武器的 view model / 音效路径
    const char* GetCurrentViewModelPath() const;
    const char* GetCurrentFireSound() const;
    const char* GetCurrentReloadSound() const;

private:
    std::unordered_map<uint32_t, std::unique_ptr<IWeapon>> m_weapons;
    uint32_t m_current = 0;
};