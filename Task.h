#pragma once

#include "netlib.h"

struct Distributer
{
    void * m_pvCtx;
    QueueTaskFuncPtr m_pfnQueueTask;

    Distributer();

    void queue(void * pvTask, HandleTaskFuncPtr pfnHandleTask)
    {
        m_pfnQueueTask(m_pvCtx, pvTask, pfnHandleTask);
    }
};

extern Distributer g_oDistributer;

inline void QueueTask(void * pvTask, HandleTaskFuncPtr pfnHandleTask)
{
    g_oDistributer.queue(pvTask, pfnHandleTask);
}