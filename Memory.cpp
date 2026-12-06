
#include <stdlib.h> // malloc free 

#include "Memory.h"

Allocator g_oAllocator;

static void * Acquire(void *, size_t stBytes)
{
    return g_oAllocator.allocate(stBytes);
}

static void Recycle(void *, void * pvMem)
{
    g_oAllocator.deallocate(pvMem);
}

Allocator::Allocator()
{
    m_pfnAllocate = &malloc;
    m_pfnDeallocate = &free;
}

Pool::Pool()
{
    m_pvCtx = nullptr;
    m_pfnAcquire = &Acquire;
    m_pfnRecycle = &Recycle;
}


//////////////////////////////////////////////////
//
// NetLib Interface
//
//////////////////////////////////////////////////

extern "C" void netlib_set_default_allocator(AllocateFuncPtr pfnAllocate, DeallocateFuncPtr pfnDeallocate)
{
    g_oAllocator.m_pfnAllocate = pfnAllocate;
    g_oAllocator.m_pfnDeallocate = pfnDeallocate;
}