#include "WeaponSystem.h"
#include "World.h"
#include "Weapon.h"
#include <algorithm>

void WeaponSystem::RegisterWeapon(uint32_t id, std::unique_ptr<IWeapon> weapon) {
    m_weapons[id] = std::move(weapon);
}

void WeaponSystem::SwitchTo(uint32_t id, World& world) {
    if (id == m_current) return;
    if (IWeapon* old = Current()) old->OnHolster(world);
    m_current = id;
    world.GetWeaponState().currentWeaponId = id;
}

void WeaponSystem::Update(World& world, Entity* owner, float dt) {
    auto& ws = world.GetWeaponState();
    if (ws.fireCooldown > 0.0f)
        ws.fireCooldown = std::max(0.0f, ws.fireCooldown - dt);
    if (IWeapon* cur = Current()) cur->Update(world, owner, dt);
}

IWeapon* WeaponSystem::Current() {
    auto it = m_weapons.find(m_current);
    return it != m_weapons.end() ? it->second.get() : nullptr;
}
const IWeapon* WeaponSystem::Current() const {
    auto it = m_weapons.find(m_current);
    return it != m_weapons.end() ? it->second.get() : nullptr;
}
const char* WeaponSystem::GetCurrentViewModelPath() const {
    const IWeapon* cur = Current();
    return cur ? cur->GetViewModelPath() : "";
}
// GetCurrentFireSound / GetCurrentReloadSound 同理