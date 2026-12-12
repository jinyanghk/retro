#include "Weapon.h"
#include "World.h"
#include "Entity.h"
#include "EngineContext.h"
#include "IPhysics.h"
#include "IAudio.h"

class weapon_pistol : public IWeapon {
public:
    void Update(World& world, Entity* owner, float dt) override {}
    void PrimaryFire(World& world, Entity* owner) override {
        PlayerState& p = world.GetPlayer();
        glm::vec3 eye = p.GetEyePos();
        glm::vec3 dir = p.GetForward();
        // ... FireHitscan 逻辑
    }
    const char* GetViewModelPath() const override { return "models/weapons/v_pistol_dx7.gltf"; }
    const char* GetFireSound()      const override { return "sound/weapons/pistol/pistol_fire2.wav"; }
    const char* GetReloadSound()    const override { return "sound/weapons/pistol/pistol_reload1.wav"; }
};