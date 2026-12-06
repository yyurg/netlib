
#include "Task.h"

static void QueueTask(void *, void * pvTask, HandleTaskFuncPtr pfnHandleTask)
{
    pfnHandleTask(pvTask);
}

Distributer::Distributer()
{
    m_pvCtx = nullptr;
    m_pfnQueueTask = &QueueTask;
}

Distributer g_oDistributer;


//////////////////////////////////////////////////
//
// NetLib Interface
//
//////////////////////////////////////////////////

extern "C" void netlib_set_queue_task_callback(void * pvCtx, QueueTaskFuncPtr pfnQueueTask)
{
    g_oDistributer.m_pvCtx = pvCtx;
    g_oDistributer.m_pfnQueueTask = pfnQueueTask;
}