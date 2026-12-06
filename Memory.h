#pragma once

#include <cstring>     // std::memcpy, std::memmove
#include <utility>     // std::forward, std::move
#include <type_traits> // std::is_trivially_copyable, etc.
#include <new>         // operator new

#include "netlib.h"

template <typename T>
struct is_trivially_relocatable : std::is_trivially_copyable<T> {};

template <typename T>
inline constexpr bool is_trivially_relocatable_v = is_trivially_relocatable<T>::value;

#define DECLARE_TRIVIALLY_RELOCATABLE(Type) \
    template <> struct is_trivially_relocatable<Type> : std::true_type {}

struct Allocator
{
    AllocateFuncPtr m_pfnAllocate;
    DeallocateFuncPtr m_pfnDeallocate;

    Allocator();

    void * allocate(size_t stBytes) const
    {
        return m_pfnAllocate(stBytes);
    }

    void deallocate(void * pvMem) const
    {
        m_pfnDeallocate(pvMem);
    }
};

struct Pool
{
    void * m_pvCtx;
    AcquireFuncPtr m_pfnAcquire;
    RecycleFuncPtr m_pfnRecycle;

    Pool();

    void * acquire(size_t stBytes) const
    {
        return m_pfnAcquire(m_pvCtx, stBytes);
    }

    void recycle(void * pvMem) const
    {
        m_pfnRecycle(m_pvCtx, pvMem);
    }
};

extern Allocator g_oAllocator;
/*
inline void * operator new(size_t, void * pvMem) noexcept
{
    return pvMem;
}
*/

template <typename T, typename... Args>
inline T * construct(void * p, Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>)
{
    return ::new (p) T(std::forward<Args>(args)...);
}

template <typename T> requires (std::is_destructible_v<T> && !std::is_trivially_destructible_v<T>)
inline void * destroy(T * p) noexcept(std::is_nothrow_destructible_v<T>)
{
    p->~T();
    return p;
}

template <typename T> requires (std::is_trivially_destructible_v<T>)
inline void * destroy(T * p) noexcept
{
    return p;
}

template <typename T> requires (std::is_destructible_v<T> && !std::is_trivially_destructible_v<T>)
inline void * destroy(T * p, size_t c) noexcept(std::is_nothrow_destructible_v<T>)
{
    while (c > 0)
    {
        --c;
        destroy(p + c);
    }

    return p;
}

template <typename T> requires (std::is_trivially_destructible_v<T>)
inline void * destroy(T * p, size_t c) noexcept
{
    (void)c;
    return p;
}

template <typename T> requires (is_trivially_relocatable_v<T>)
inline void relocate(T * p1, T * p2) noexcept
{
    std::memcpy(static_cast<void *>(p1), static_cast<const void *>(p2), sizeof(T));
}

template <typename T> requires (!is_trivially_relocatable_v<T> && std::is_move_constructible_v<T>)
inline void relocate(T * p1, T * p2) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_destructible_v<T>)
{
    ::new (static_cast<void *>(p1)) T(std::move(*p2));
    destroy(p2);
}

template <typename T> requires (is_trivially_relocatable_v<T>)
inline void relocate(T * p1, T * p2, size_t c) noexcept
{
    std::memmove(static_cast<void *>(p1), static_cast<const void *>(p2), sizeof(T) * c);
}

template <typename T> requires (!is_trivially_relocatable_v<T> && std::is_move_constructible_v<T>)
inline void relocate(T * p1, T * p2, size_t c) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_destructible_v<T>)
{
    if (p1 < p2)
    {
        for (size_t i = 0; i < c; ++i)
        {
            relocate(p1 + i, p2 + i);
        }
    }
    else if (p1 > p2)
    {
        while (c > 0)
        {
            --c;
            relocate(p1 + c, p2 + c);
        }
    }
}

template <typename T, size_t N>
constexpr size_t countof(T const (&)[N]) noexcept
{
    return N;
}