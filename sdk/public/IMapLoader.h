// sdk/public/IMapLoader.h
#pragma once
#include "MapData.h"

class IFileSystem;

class IMapLoader {
public:
    virtual ~IMapLoader() = default;

    // Optional: attach IFileSystem so paths can resolve relative to gameRoot
    virtual void SetFileSystem(IFileSystem* fs) = 0;

    // Loads a compiled .bvh map file into outData
    virtual bool LoadMapBVH(const char* filename, MapData& outData) = 0;
};
