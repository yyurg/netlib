#pragma once

#include <time.h>

#include "netlib.h"

#define LOG_TYPE_GROUP \
LOG_FAC(KQUEUE) \
LOG_FAC(EPOLL) \
LOG_FAC(TIMER) \
LOG_FAC(DNS) \
LOG_FAC(CURL) \
LOG_FAC(TCP) \
LOG_FAC(UDP) \
LOG_FAC(HTTP) \


#define LOG_LEVEL_GROUP \
LOG_FAC(DEBUG) \
LOG_FAC(INFO) \
LOG_FAC(WARN) \
LOG_FAC(ERROR) \
LOG_FAC(FATAL) \


#define LOG_FAC(f) f,
enum class LogType
{
    LOG_TYPE_GROUP
    COUNT
};

enum class LogLevel
{
    LOG_LEVEL_GROUP
    COUNT
};
#undef LOG_FAC


#define LOG_FAC(f) #f,
inline char const * GetLogTypeName(LogType i)
{
    static char const * s_apcszName[] = 
    {
        LOG_TYPE_GROUP
        ""
    };

    return s_apcszName[static_cast<int>(i)];
}

inline char const * GetLogLevelName(LogLevel i)
{
    static char const * s_apcszName[] = 
    {
        LOG_LEVEL_GROUP
        ""
    };

    return s_apcszName[static_cast<int>(i)];
}
#undef LOG_FAC

#undef LOG_TYPE_GROUP
#undef LOG_LEVEL_GROUP

struct Logger
{
    void * m_pvCtx;
    PrintLogFuncPtr m_pfnPrintLog;
    uint64_t m_ui64Flags;

    Logger();
};

extern Logger g_oLogger;

#define LOG(level, type, pattern, ...) \
do \
{ \
    if (((g_oLogger.m_ui64Flags >> static_cast<int>(type)) & 0x01) == 0) break; \
    struct tm t; \
    time_t ts = time(nullptr); \
    gmtime_r(&ts, &t); \
    g_oLogger.m_pfnPrintLog(g_oLogger.m_pvCtx, "%04d-%02d-%02dT%02d:%02d:%02d\t%s\t%s\t%s:%d\t" pattern "\n", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, GetLogTypeName(type), GetLogLevelName(level), __FILE__, __LINE__, ##__VA_ARGS__); \
} \
while (false)

#if ENABLE_DEBUG_LOG

#define DEBUG(type, pattern, ...) LOG(LogLevel::DEBUG, type, pattern, ##__VA_ARGS__)
#define INFO(type, pattern, ...) LOG(LogLevel::INFO, type, pattern, ##__VA_ARGS__)
#define WARN(type, pattern, ...) LOG(LogLevel::WARN, type, pattern, ##__VA_ARGS__)
#define ERROR(type, pattern, ...) LOG(LogLevel::ERROR, type, pattern, ##__VA_ARGS__)
#define FATAL(type, pattern, ...) LOG(LogLevel::FATAL, type, pattern, ##__VA_ARGS__)

#elif ENABLE_INFO_LOG

#define DEBUG(type, pattern, ...)
#define INFO(type, pattern, ...) LOG(LogLevel::INFO, type, pattern, ##__VA_ARGS__)
#define WARN(type, pattern, ...) LOG(LogLevel::WARN, type, pattern, ##__VA_ARGS__)
#define ERROR(type, pattern, ...) LOG(LogLevel::ERROR, type, pattern, ##__VA_ARGS__)
#define FATAL(type, pattern, ...) LOG(LogLevel::FATAL, type, pattern, ##__VA_ARGS__)

#elif ENABLE_WARN_LOG

#define DEBUG(type, pattern, ...)
#define INFO(type, pattern, ...)
#define WARN(type, pattern, ...) LOG(LogLevel::WARN, type, pattern, ##__VA_ARGS__)
#define ERROR(type, pattern, ...) LOG(LogLevel::ERROR, type, pattern, ##__VA_ARGS__)
#define FATAL(type, pattern, ...) LOG(LogLevel::FATAL, type, pattern, ##__VA_ARGS__)

#elif ENABLE_ERROR_LOG

#define DEBUG(type, pattern, ...)
#define INFO(type, pattern, ...)
#define WARN(type, pattern, ...)
#define ERROR(type, pattern, ...) LOG(LogLevel::ERROR, type, pattern, ##__VA_ARGS__)
#define FATAL(type, pattern, ...) LOG(LogLevel::FATAL, type, pattern, ##__VA_ARGS__)

#elif ENABLE_FATAL_LOG

#define DEBUG(type, pattern, ...)
#define INFO(type, pattern, ...)
#define WARN(type, pattern, ...)
#define ERROR(type, pattern, ...)
#define FATAL(type, pattern, ...) LOG(LogLevel::FATAL, type, pattern, ##__VA_ARGS__)

#else

#define DEBUG(type, pattern, ...)
#define INFO(type, pattern, ...)
#define WARN(type, pattern, ...)
#define ERROR(type, pattern, ...)
#define FATAL(type, pattern, ...)

#endif