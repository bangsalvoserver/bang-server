#ifndef __EXPORT_H__
#define __EXPORT_H__

#ifdef _WIN32
    #define BANG_EXPORT __declspec(dllexport)
    #ifdef BANG_BUILDING_HOST
        #define BANG_HOST_API __declspec(dllexport)
    #else
        #define BANG_HOST_API __declspec(dllimport)
    #endif
#else
    #define BANG_EXPORT
    #define BANG_HOST_API
#endif

#endif
