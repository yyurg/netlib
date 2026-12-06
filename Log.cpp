
#include <stdio.h> // fprintf
#include <stdarg.h> // va_list
#include <string.h> // strcasecmp

#include "Log.h"

static void PrintLog(void * pvCtx, char const * pcszFormat, ...)
{
    va_list v;
    va_start(v, pcszFormat);

    FILE * pFile = static_cast<FILE *>(pvCtx);
    flockfile(pFile);
    vfprintf(pFile, pcszFormat, v);
    funlockfile(pFile);

    va_end(v);
}

Logger::Logger()
{
    m_pvCtx = stdout;
    m_pfnPrintLog = &PrintLog;
    m_ui64Flags = 0;
}

Logger g_oLogger;


//////////////////////////////////////////////////
//
// NetLib Interface
//
//////////////////////////////////////////////////

extern "C" void netlib_enable_log(char const * pcszType, ...)
{
    va_list v;
    va_start(v, pcszType);

    // enable config log
    g_oLogger.m_ui64Flags = 0;
    while (pcszType != nullptr)
    {
        for (int i = 0; i < static_cast<int>(LogType::COUNT); ++i)
        {
            if (strcasecmp(pcszType, GetLogTypeName(static_cast<LogType>(i))) == 0)
            {
                g_oLogger.m_ui64Flags |= (1ULL << i);
                break;
            }
        }

        pcszType = va_arg(v, char const *);
    }

    va_end(v);
}

extern "C" void netlib_disable_log(char const * pcszType, ...)
{
    va_list v;
    va_start(v, pcszType);

    // disable config log
    g_oLogger.m_ui64Flags = -1;
    while (pcszType != nullptr)
    {
        for (int i = 0; i < static_cast<int>(LogType::COUNT); ++i)
        {
            if (strcasecmp(pcszType, GetLogTypeName(static_cast<LogType>(i))) == 0)
            {
                g_oLogger.m_ui64Flags &= ~(1ULL << i);
                break;
            }
        }

        pcszType = va_arg(v, char const *);
    }

    va_end(v);
}

extern "C" void netlib_set_print_log_callback(void * pvCtx, PrintLogFuncPtr pfnPrintLog)
{
    g_oLogger.m_pvCtx = pvCtx;
    g_oLogger.m_pfnPrintLog = pfnPrintLog;
}