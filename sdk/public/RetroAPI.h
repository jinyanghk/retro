#pragma once
// 导出宏：RETRO_API 用于 DLL 导出的类/函数
// 消费方不需要定义任何宏，链接时自动 import

#if defined(_WIN32)
    #if defined(RETRO_EXPORT_DLL)
        #define RETRO_API __declspec(dllexport)
    #else
        #define RETRO_API __declspec(dllimport)
    #endif
    #define RETRO_CALL __cdecl
#else
    #if defined(RETRO_EXPORT_DLL)
        #define RETRO_API __attribute__((visibility("default")))
    #else
        #define RETRO_API
    #endif
    #define RETRO_CALL
#endif

// 跨 DLL 的纯 C 导出函数用这个
#define RETRO_EXTERN_C extern "C" RETRO_API

#if defined(_WIN32)
    #define RETRO_DLLIMPORT __declspec(dllimport)
#else
    #define RETRO_DLLIMPORT
#endif