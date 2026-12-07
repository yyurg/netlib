#pragma once

#include <bit>           // std::bit_ceil
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <type_traits>
#include <utility>

#include "List.h" // SlistStack
#include "Memory.h"

template <typename T, typename N = T, T * T::* Next = &T::m_pNext>
class SlistTable
{
    using hash_code_t = std::decay_t<decltype(N::Hash(std::declval<T const *>()))>;
    using bucket_t = SlistStack<T, Next>;

    static_assert(sizeof(bucket_t) == sizeof(T *), "SlistStack must be pointer-sized");
    static_assert(std::is_trivially_destructible_v<bucket_t>, "SlistStack must be trivially destructible");

public: 
    SlistTable(SlistTable const & other) = delete;
    SlistTable(SlistTable && other) = delete;
    SlistTable & operator=(SlistTable const & other) = delete;
    SlistTable & operator=(SlistTable && other) = delete;

    explicit SlistTable(size_t stCapacity = 64) : m_stSize(0)
    {
        if (stCapacity < 16)
        {
            stCapacity = 16;
        }
        stCapacity = std::bit_ceil(stCapacity);
        m_stMask = stCapacity - 1;
        size_t const stBytes = sizeof(bucket_t) * stCapacity;
        m_pBuckets = static_cast<bucket_t *>(g_oAllocator.allocate(stBytes));
        assert(m_pBuckets != nullptr);
        ::memset(static_cast<void *>(m_pBuckets), 0, stBytes);
    }

    ~SlistTable() noexcept
    {
        g_oAllocator.deallocate(m_pBuckets);
    }

    constexpr T const * dirty() const
    {
        return nullptr;
    }

    bool empty() const noexcept
    {
        return m_stSize == 0;
    }

    size_t size() const noexcept
    {
        return m_stSize;
    }

    size_t capacity() const noexcept
    {
        return m_stMask + 1;
    }

    bucket_t & bucket(size_t i) noexcept
    {
        return m_pBuckets[i];
    }

    bucket_t const & bucket(size_t i) const noexcept
    {
        return m_pBuckets[i];
    }

    void clear() noexcept
    {
        if (m_stSize != 0)
        {
            m_stSize = 0;
            ::memset(static_cast<void *>(m_pBuckets), 0, sizeof(bucket_t) * (m_stMask + 1));
        }
    }

    void insert(T * pNode)
    {
        enlarge();
        m_pBuckets[GetIndex(N::Hash(pNode), m_stMask)].push(pNode);
        ++m_stSize;
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        size_t const i = GetIndex(hash, m_stMask);
        bucket_t * pBucket = m_pBuckets + i;
        for (T * pScan = pBucket->head(); pScan != pBucket->dirty(); pScan = pBucket->forward(pScan))
        {
            if (N::Match(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...))
            {
                N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                return pScan;
            }
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode != nullptr) [[likely]]
        {
            if (enlarge()) [[unlikely]]
            {
                pBucket = m_pBuckets + GetIndex(hash, m_stMask);
            }
            pBucket->push(pNode);
            ++m_stSize;
        }

        return pNode;
    }

    void remove(T * pNode) noexcept
    {
        bucket_t & bucket = m_pBuckets[GetIndex(N::Hash(pNode), m_stMask)];
        T * pScan = bucket.head();
        if (pScan == pNode) [[likely]]
        {
            bucket.pop();
            --m_stSize;
            return;
        }

        T * pPrev = pScan;
        pScan = pScan->*Next;
        while (pScan != pNode)
        {
            pPrev = pScan;
            pScan = pScan->*Next;
        }

        pPrev->*Next = pNode->*Next;
        --m_stSize;
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        bucket_t & bucket = m_pBuckets[GetIndex(N::Hash(args...), m_stMask)];
        T * pScan = bucket.head();
        if (pScan == bucket.dirty())
        {
            return nullptr;
        }

        if (N::Match(pScan, args...))
        {
            bucket.pop();
            --m_stSize;
            return pScan;
        }

        T * pPrev = pScan;
        for (pScan = bucket.forward(pScan); pScan != bucket.dirty(); pScan = bucket.forward(pScan))
        {
            if (N::Match(pScan, args...))
            {
                pPrev->*Next = pScan->*Next;
                --m_stSize;
                return pScan;
            }
            pPrev = pScan;
        }

        return nullptr;
    }

    template <typename... Args>
    T * search(Args const &... args) const
    {
        bucket_t const & bucket = m_pBuckets[GetIndex(N::Hash(args...), m_stMask)];
        for (T * pScan = bucket.head(); pScan != bucket.dirty(); pScan = bucket.forward(pScan))
        {
            if (N::Match(pScan, args...))
            {
                return pScan;
            }
        }

        return nullptr;
    }

    void resize(size_t stTarget = 64)
    {
        if (stTarget < 64)
        {
            stTarget = 64;
        }

        if (stTarget < m_stSize)
        {
            stTarget = m_stSize;
        }

        if (stTarget > (static_cast<size_t>(1) << (sizeof(size_t) * 8 - 1)))
        {
            return;
        }

        size_t stCapacity = std::bit_ceil(stTarget);
        if (stCapacity - 1 != m_stMask)
        {
            rehash(stCapacity);
        }
    }

private:
    bool enlarge()
    {
        if (m_stSize <= m_stMask) [[likely]]
        {
            return false;
        }

        size_t stCapacity = (m_stMask + 1) << 1;
        if (stCapacity > m_stMask) [[likely]]
        {
            return rehash(stCapacity);
        }

        return false;
    }

    bool rehash(size_t stCapacity)
    {
        size_t const stBytes = sizeof(bucket_t) * stCapacity;
        bucket_t * const pBuckets = static_cast<bucket_t *>(g_oAllocator.allocate(stBytes));
        if (pBuckets == nullptr) [[unlikely]]
        {
            return false;
        }

        ::memset(static_cast<void *>(pBuckets), 0, stBytes);

        size_t const stNewMask = stCapacity - 1;
        size_t stRemaining = m_stSize;
        bucket_t const * pOldBucket = m_pBuckets;

        while (stRemaining > 0)
        {
            T * pScan = pOldBucket->head();
            ++pOldBucket;
            while (pScan != nullptr)
            {
                T * const pNode = pScan;
                pScan = pScan->*Next;
#if defined(__GNUC__) || defined(__clang__)
                __builtin_prefetch(pScan, 1, 1);
#endif
                pBuckets[GetIndex(N::Hash(pNode), stNewMask)].push(pNode);
                --stRemaining;
            }
        }

        g_oAllocator.deallocate(m_pBuckets);
        m_pBuckets = pBuckets;
        m_stMask = stNewMask;
        return true;
    }

    static size_t GetIndex(hash_code_t hash, size_t stMask) noexcept
    {
        return static_cast<size_t>(hash) & stMask;
    }

private:
    size_t m_stSize;
    size_t m_stMask;
    bucket_t * m_pBuckets;
};