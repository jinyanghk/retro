#pragma once

#include "EngineContext.h"
#include "IPlatform.h"

class IGame {
public:
    virtual ~IGame() = default;

    virtual bool Initialize(EngineContext* ctx) = 0;
    virtual void Update(float dt) = 0;
    virtual void Render() = 0;      // 只调 renderer->SubmitXXX
    virtual void Shutdown() = 0;
    virtual void OnEvent(const PlatformEvent& event) {}
};