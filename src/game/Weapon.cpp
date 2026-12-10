#include "Weapon.h"
#include "World.h"
#include "Entity.h"
#include "Physics.h"
#include "Audio.h"

#include <algorithm>

void ReleaseHeldObject(WeaponState& weapon, World& world) {
    if (!weapon.heldBodyId.IsInvalid()) {
        SetBodyGravityFactor(weapon.heldBodyId, 1.0f);
        weapon.heldBodyId = JPH::BodyID();
    }
    weapon.heldEntityId = 0;
}

static void FireHitscan(World& world, const glm::vec3& eyePos, const glm::vec3& viewDir, 
                        float damage, float impulse, const std::string& fireSound) {
    // 👈 根据路径播放声音
    if (!fireSound.empty()) {
        Play3DByPath(fireSound, eyePos, 0.5f);
    }

    WorldRaycastHit hit = world.Raycast(eyePos, viewDir, 4000.0f);
    if (hit.hit) {
        if (hit.entity) {
            printf("[Hit] Entity: %s, BodyID: %u\n", hit.entity->GetClassname().c_str(), hit.bodyId.GetIndex());
            hit.entity->TakeDamage(world, damage, nullptr, viewDir * impulse);
        } else {
            printf("[Hit] Hit a Body (no entity), BodyID: %u\n", hit.bodyId.GetIndex()); // 👈 看看是不是打到了刚体，但没对应实体
        }
    } else {
        printf("[Hit] Missed everything.\n");
    }
}

static void UpdateGravityGun(WeaponState& weapon, World& world, const glm::vec3& eyePos, const glm::vec3& viewDir,
                             bool primaryJustPressed, bool secondaryJustPressed, float dt) {
    // Validate currently held entity still exists
    Entity* heldEnt = (weapon.heldEntityId != 0) ? world.GetEntityById(weapon.heldEntityId) : nullptr;
    if (!heldEnt || heldEnt->IsPendingKill() || !heldEnt->HasBody()) {
        if (weapon.heldEntityId != 0) {
            ReleaseHeldObject(weapon, world);
        }
    }

    // Secondary Fire (Right Click): Grab or Drop
    if (secondaryJustPressed) {
        if (heldEnt) {
            ReleaseHeldObject(weapon, world);
            return;
        }

        WorldRaycastHit hit = world.Raycast(eyePos, viewDir, 100.0f);
        if (hit.hit && hit.entity && hit.entity->CanBePickedUp()) {
            weapon.heldEntityId = hit.entity->GetId();
            weapon.heldBodyId = hit.entity->GetBodyId();
            weapon.holdDistance = std::clamp(hit.distance, 65.0f, 120.0f);
            SetBodyGravityFactor(weapon.heldBodyId, 0.0f);
        }
        return;
    }

    // Primary Fire (Left Click): Punt held object OR blast target in front
    if (primaryJustPressed) {
        if (heldEnt) {
            JPH::BodyID body = heldEnt->GetBodyId();
            ReleaseHeldObject(weapon, world);
            glm::vec3 launchVel = viewDir * 1400.0f;
            SetBodyVelocity(body, launchVel.x, launchVel.y, launchVel.z);
            heldEnt->TakeDamage(world, 25.0f, nullptr, launchVel);
            weapon.fireCooldown = 0.25f;
            return;
        }

        WorldRaycastHit hit = world.Raycast(eyePos, viewDir, 380.0f);
        if (hit.hit && hit.entity) {
            glm::vec3 puntForce = viewDir * 1100.0f + glm::vec3(0.0f, 180.0f, 0.0f);
            hit.entity->TakeDamage(world, 20.0f, nullptr, puntForce);
            weapon.fireCooldown = 0.35f;
        }
        return;
    }

    // Smooth spring-velocity pull while holding an object
    if (heldEnt && !weapon.heldBodyId.IsInvalid()) {
        glm::vec3 targetPos = eyePos + viewDir * weapon.holdDistance;
        glm::vec3 currentPos = heldEnt->GetPosition();
        glm::vec3 pullVel = (targetPos - currentPos) * 14.0f;
        SetBodyVelocity(weapon.heldBodyId, pullVel.x, pullVel.y, pullVel.z);
    }
}

void UpdateWeapon(WeaponState& weapon, World& world, const glm::vec3& eyePos, const glm::vec3& viewDir,
                  bool primaryPressed, bool primaryJustPressed, bool secondaryJustPressed, float dt) {
    if (weapon.fireCooldown > 0.0f) {
        weapon.fireCooldown = std::max(0.0f, weapon.fireCooldown - dt);
    }

    if (weapon.current == WeaponType::GravityGun) {
        UpdateGravityGun(weapon, world, eyePos, viewDir, primaryJustPressed, secondaryJustPressed, dt);
        return;
    }

    // Drop held Gravity Gun object if player switched weapons
    if (weapon.heldEntityId != 0) {
        ReleaseHeldObject(weapon, world);
    }

    if (weapon.fireCooldown > 0.0f) return;

    if (primaryJustPressed) {
        const auto& data = GetWeaponViewTable().at((int)weapon.current);
        FireHitscan(world, eyePos, viewDir, 25.0f, 350.0f, data.fireSound); // 👈 传进去
        weapon.fireCooldown = 0.18f;
    }
}

const std::unordered_map<int, WeaponViewData>& GetWeaponViewTable() {
    static std::unordered_map<int, WeaponViewData> table = {
        // 手枪 (ID = 0)
        { 0, { glm::vec3(0.0f, 0.0f, 0.1f), glm::vec3(0.0f, -180.0f, 0.0f), glm::vec3(0.02f), "models/weapons/v_pistol_dx7.gltf", "sound/weapons/pistol/pistol_fire2.wav", "sound/weapons/pistol/pistol_reload1.wav" } }, 
        
        // 霰弹枪 (ID = 1)
        { 1, { glm::vec3(0.0f, 0.0f, 0.1f), glm::vec3(0.0f, -180.0f, 0.0f), glm::vec3(0.02f), "models/weapons/v_crossbow.gltf", "sound/weapons/crossbow/fire1.wav", "sound/weapons/crossbow/reload1.wav" } }, 
        
        // 👈 重力枪 (ID = 2) 填入你调好的数据
        { 2, { glm::vec3(0.0f, 0.0f, 0.1f), glm::vec3(0.0f, -180.0f, 0.0f), glm::vec3(0.02f), "models/weapons/v_physcannon.gltf", "sound/weapons/physcannon/physcannon_dryfire.wav", "sound/weapons/physcannon/physcannon_pickup.wav" } } 
    };
    return table;
}