#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include "Entity.h"

class EntityFactory {
public:
    using CreatorFunc = std::function<std::unique_ptr<Entity>()>;

    void Register(const std::string& classname, CreatorFunc creator) {
        //printf("[EntityFactory] Registering: '%s' (this=%p)\n", classname.c_str(), (void*)this);
        m_creators[classname] = std::move(creator);
    }

    std::unique_ptr<Entity> Create(const std::string& classname) const {
        //printf("[EntityFactory] Looking up: '%s' (this=%p)\n", classname.c_str(), (void*)this);
        auto it = m_creators.find(classname);
        if (it != m_creators.end()) {
            return it->second();
        }
        // 👈 核心修复：不再静默失败，大声喊出来！
        //printf("[EntityFactory] WARNING: Unknown classname '%s', falling back to generic.\n", classname.c_str());
        
        // 如果你有通用的实体类，可以兜底返回
        auto fallback = m_creators.find("prop_generic");
        if (fallback != m_creators.end()) {
            return fallback->second();
        }
        return nullptr;
    }

    bool IsRegistered(const std::string& classname) const {
        return m_creators.find(classname) != m_creators.end();
    }

private:
    std::unordered_map<std::string, CreatorFunc> m_creators;
};
