#pragma once

#include "BasePickup.h"
#include "World.h"
#include "PlayerState.h"
#include "WeaponSystem.h"
#include <algorithm>
#include <cstdint>

class WeaponPickup : public BasePickup {
protected:
    void ConfigureWeapon(const char* defaultModel, uint32_t weaponId, int ammoSlot, int bonusAmmo, int maxAmmo) {
        m_modelName      = defaultModel;
        m_halfExtents    = glm::vec3(12.0f, 6.0f, 12.0f);
        m_isWeaponPickup = true;
        m_weaponId       = weaponId;
        m_ammoSlot       = ammoSlot;
        m_bonusAmmo      = bonusAmmo;
        m_maxAmmo        = maxAmmo;
    }

    bool OnPickup(World& world) override {
        PlayerState* ps = world.GetPlayerState();
        if (!ps) return false;

        uint32_t bit = (1u << m_weaponId);
        bool alreadyOwned = (ps->ownedWeapons & bit) != 0;

        bool gaveAmmo = false;
        if (m_ammoSlot >= 0 && m_ammoSlot < 8 && m_bonusAmmo > 0) {
            if (ps->ammo[m_ammoSlot] < m_maxAmmo) {
                ps->ammo[m_ammoSlot] = std::min(m_maxAmmo, ps->ammo[m_ammoSlot] + m_bonusAmmo);
                gaveAmmo = true;
            }
        }

        if (!alreadyOwned) {
            ps->ownedWeapons |= bit;
            world.GetWeaponSystem().SwitchTo(m_weaponId, world);
            return true;
        }
        return gaveAmmo;
    }

private:
    uint32_t m_weaponId  = 0;
    int      m_ammoSlot  = -1;
    int      m_bonusAmmo = 0;
    int      m_maxAmmo   = 150;
};
