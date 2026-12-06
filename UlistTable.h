#pragma once

#include <bit>           // std::bit_ceil
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <type_traits>
#include <utility>

#include "Memory.h"

template <typename T, typename N = T, T * T::* Next = &T::m_pNext>
class UlistTable
{
    using hash_code_t = std::decay_t<decltype(N::Hash(std::declval<T const *>()))>;

public: 
    UlistTable(UlistTable const & other) = delete;
    UlistTable(UlistTable && other) = delete;
    UlistTable & operator=(UlistTable const & other) = delete;
    UlistTable & operator=(UlistTable && other) = delete;

    explicit UlistTable(size_t stCapacity = 64) : m_stSize(0)
    {
        if (stCapacity < 16)
        {
            stCapacity = 16;
        }
        stCapacity = std::bit_ceil(stCapacity);
        m_stMask = stCapacity - 1;
        size_t const stBytes = sizeof(T **) * stCapacity;
        m_appBuckets = static_cast<T ***>(g_oAllocator.allocate(stBytes));
        assert(m_appBuckets != nullptr);
        ::memset(m_appBuckets, 0, stBytes);
        resetList();
    }

    ~UlistTable() noexcept
    {
        g_oAllocator.deallocate(m_appBuckets);
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return m_pHead;
    }

    T * forward(T * pScan) const noexcept
    {
        return pScan->*Next;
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

    void insert(T * pNode)
    {
        enlarge();
        size_t const i = getIndex(N::Hash(pNode));
        insertInternal(i, m_appBuckets[i], pNode);
        ++m_stSize;
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        size_t i = getIndex(hash);
        T ** ppLink = m_appBuckets[i];
        if (ppLink != nullptr)
        {
            T * pScan = *ppLink;
            do
            {
                if (N::Match(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...))
                {
                    N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                    return pScan;
                }

                pScan = pScan->*Next;
            }
            while (pScan != nullptr && i == getIndex(N::Hash(pScan)));
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode != nullptr) [[likely]]
        {
            if (enlarge()) [[unlikely]]
            {
                i = getIndex(hash);
                ppLink = m_appBuckets[i];
            }
            insertInternal(i, ppLink, pNode);
            ++m_stSize;
        }

        return pNode;
    }

    void remove(T * pNode)
    {
        size_t const i = getIndex(N::Hash(pNode));
        T * const pNext = pNode->*Next;
#if defined(__GNUC__) || defined(__clang__)
        __builtin_prefetch(pNext, 0, 1);
#endif
        T ** const ppHead = m_appBuckets[i];
        T ** ppLink = ppHead;

        T * pScan = *ppLink;
        while (pScan != pNode)
        {
            ppLink = &(pScan->*Next);
            pScan = *ppLink;
        }

        removeInternal(i, ppHead, ppLink, pNext);
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        size_t const i = getIndex(N::Hash(args...));
        T ** const ppHead = m_appBuckets[i];
        if (ppHead != nullptr)
        {
            T ** ppLink = ppHead;
            T * pScan = *ppLink;
            do
            {
                T * const pNext = pScan->*Next;
                if (N::Match(pScan, args...))
                {
                    removeInternal(i, ppHead, ppLink, pNext);
                    return pScan;
                }

                ppLink = &(pScan->*Next);
                pScan = pNext;
            }
            while (pScan != nullptr && i == getIndex(N::Hash(pScan)));
        }

        return nullptr;
    }

    template <typename... Args>
    T * search(Args const &... args) const
    {
        size_t const i = getIndex(N::Hash(args...));
        T ** const ppLink = m_appBuckets[i];
        if (ppLink != nullptr)
        {
            T * pScan = *ppLink;
            do
            {
                if (N::Match(pScan, args...))
                {
                    return pScan;
                }

                pScan = pScan->*Next;
            }
            while (pScan != nullptr && i == getIndex(N::Hash(pScan)));
        }

        return nullptr;
    }

    T * flush() noexcept
    {
        if (m_stSize == 0)
        {
            return nullptr;
        }

        T * pScan = m_pHead;
        m_stSize = 0;
        ::memset(m_appBuckets, 0, sizeof(T **) * (m_stMask + 1));
        resetList();
        return pScan;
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
        if (stCapacity != m_stMask + 1)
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

    void insertInternal(size_t i, T ** ppLink, T * pNode) noexcept
    {
        if (ppLink == nullptr)
        {
            m_appBuckets[i] = ppLink = m_ppTail;
            m_ppTail = &(pNode->*Next);
        }

        pNode->*Next = *ppLink;
        *ppLink = pNode;
    }

    void removeInternal(size_t i, T ** ppHead, T ** ppLink, T * pNext) noexcept
    {
        --m_stSize;

        *ppLink = pNext;
        if (pNext == nullptr) [[unlikely]]
        {
            if (ppLink == ppHead)
            {
                m_appBuckets[i] = nullptr;
            }

            m_ppTail = ppLink;
            return;
        }

        size_t const j = getIndex(N::Hash(pNext));
        if (i != j)
        {
            if (ppLink == ppHead)
            {
                m_appBuckets[i] = nullptr;
            }

            m_appBuckets[j] = ppLink;
        }
    }

    void resetList() noexcept
    {
        m_pHead = nullptr;
        m_ppTail = &m_pHead;
    }

    size_t getIndex(hash_code_t hash) const noexcept
    {
        return static_cast<size_t>(hash) & m_stMask;
    }

    bool rehash(size_t stCapacity)
    {
        size_t const stBytes = sizeof(T **) * stCapacity;
        T *** const appBuckets = static_cast<T ***>(g_oAllocator.allocate(stBytes));
        if (appBuckets == nullptr) [[unlikely]]
        {
            return false;
        }

        g_oAllocator.deallocate(m_appBuckets);
        size_t const stNewMask = stCapacity - 1;
        m_stMask = stNewMask;
        m_appBuckets = appBuckets;
        ::memset(appBuckets, 0, stBytes);

        if (m_stSize == 0)
        {
            return true;
        }

        T * pScan = m_pHead;
        m_pHead = nullptr;
        T ** ppTail = &m_pHead;

        do 
        {
            T * const pNode = pScan;
            pScan = pScan->*Next;
#if defined(__GNUC__) || defined(__clang__)
            __builtin_prefetch(pScan, 1, 1);
#endif
            size_t const i = static_cast<size_t>(N::Hash(pNode)) & stNewMask;
            T ** ppLink = appBuckets[i];
            if (ppLink == nullptr)
            {
                appBuckets[i] = ppLink = ppTail;
                ppTail = &(pNode->*Next);
            }
            pNode->*Next = *ppLink;
            *ppLink = pNode;
        }
        while (pScan != nullptr);

        m_ppTail = ppTail;
        return true;
    }

private: 
    size_t m_stSize;
    size_t m_stMask;
    T *** m_appBuckets;
    T * m_pHead;
    T ** m_ppTail;
};