#pragma once

#include <assert.h>     // assert
#include <stddef.h>     // size_t
#include <type_traits>  // std::remove_pointer_t
#include <utility>      // std::forward, std::move

#include "Memory.h"

template <typename T, typename N = T, size_t D = 2, auto Index = &std::remove_pointer_t<T>::m_stHeapIndex> requires (D == 2 || D == 4)
class BinaryHeap
{
public:
    BinaryHeap(BinaryHeap const & other) = delete;
    BinaryHeap & operator=(BinaryHeap const & other) = delete;

    BinaryHeap(BinaryHeap && other) noexcept
        : m_stSize(other.m_stSize)
        , m_stCapacity(other.m_stCapacity)
        , m_pData(other.m_pData)
    {
        other.m_stSize = 0;
        other.m_stCapacity = 0;
        other.m_pData = nullptr;
    }

    BinaryHeap & operator=(BinaryHeap && other) noexcept
    {
        if (this != &other)
        {
            if (m_pData != nullptr)
            {
                clear();
                g_oAllocator.deallocate(m_pData);
            }

            m_stSize = other.m_stSize;
            m_stCapacity = other.m_stCapacity;
            m_pData = other.m_pData;
            other.m_stSize = 0;
            other.m_stCapacity = 0;
            other.m_pData = nullptr;
        }

        return *this;
    }

    explicit BinaryHeap(size_t stCapacity = 16) noexcept : m_stSize(0), m_stCapacity(0), m_pData(nullptr)
    {
        if (stCapacity > 0 && stCapacity <= static_cast<size_t>(-1) / sizeof(T))
        {
            m_pData = static_cast<T *>(g_oAllocator.allocate(sizeof(T) * stCapacity));
            if (m_pData != nullptr)
            {
                m_stCapacity = stCapacity;
            }
        }
    }

    ~BinaryHeap() noexcept
    {
        if (m_pData != nullptr)
        {
            clear();
            g_oAllocator.deallocate(m_pData);
        }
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
        return m_stCapacity;
    }

    T & top() noexcept
    {
        return m_pData[0];
    }

    T const & top() const noexcept
    {
        return m_pData[0];
    }

    void clear() noexcept
    {
        if (m_stSize > 0)
        {
            destroy(m_pData, m_stSize);
            m_stSize = 0;
        }
    }

    template <typename... Args>
    bool push(Args&&... args)
    {
        if (m_stSize == m_stCapacity && !enlarge())
        {
            return false;
        }

        T * const pData = m_pData;
        size_t const hole = m_stSize;
        construct<T>(pData + hole, std::forward<Args>(args)...);
        ++m_stSize;

        if (hole > 0) [[likely]]
        {
            size_t const parent = (hole - 1) >> SHIFT;
            if (N::Greater(pData[parent], pData[hole]))
            {
                alignas(T) unsigned char buf[sizeof(T)];
                T * const pVal = reinterpret_cast<T *>(buf);
                relocate(pVal, pData + hole);

                relocate(pData + hole, pData + parent);
                UpdateIndex(pData[hole], hole);
                siftUp(parent, pVal);
                return true;
            }
        }

        UpdateIndex(pData[hole], hole);
        return true;
    }

    void pop()
    {
        T * const pData = m_pData;
        size_t const stSize = --m_stSize;
        destroy(pData);
        if (stSize == 0)
        {
            return;
        }

        if (stSize == 1)
        {
            relocate(pData, pData + 1);
            UpdateIndex(pData[0], 0);
            return;
        }

        alignas(T) unsigned char buf[sizeof(T)];
        T * const pVal = reinterpret_cast<T *>(buf);
        relocate(pVal, pData + stSize);

        siftDown(0, stSize, pVal);
    }

    void decrease(size_t stIndex)
    {
        if (stIndex == 0 || stIndex >= m_stSize)
        {
            return;
        }

        T * const pData = m_pData;
        size_t const parent = (stIndex - 1) >> SHIFT;
        if (N::Greater(pData[parent], pData[stIndex]))
        {
            alignas(T) unsigned char buf[sizeof(T)];
            T * const pVal = reinterpret_cast<T *>(buf);
            relocate(pVal, pData + stIndex);

            relocate(pData + stIndex, pData + parent);
            UpdateIndex(pData[stIndex], stIndex);
            siftUp(parent, pVal);
        }
    }

    void decrease(T const & val) requires (!std::is_pointer_v<T> && Index != nullptr)
    {
        decrease(val.*Index);
    }

    void decrease(T const & val) requires (std::is_pointer_v<T> && Index != nullptr)
    {
        decrease(val->*Index);
    }

    bool erase(size_t stIndex)
    {
        if (stIndex >= m_stSize)
        {
            return false;
        }

        if (stIndex == 0)
        {
            pop();
            return true;
        }

        T * const pData = m_pData;
        size_t const stSize = --m_stSize;
        destroy(pData + stIndex);
        if (stIndex == stSize)
        {
            return true;
        }

        alignas(T) unsigned char buf[sizeof(T)];
        T * const pVal = reinterpret_cast<T *>(buf);
        relocate(pVal, pData + stSize);

        size_t const parent = (stIndex - 1) >> SHIFT;
        if (N::Greater(pData[parent], *pVal))
        {
            relocate(pData + stIndex, pData + parent);
            UpdateIndex(pData[stIndex], stIndex);
            siftUp(parent, pVal);
        }
        else
        {
            siftDown(stIndex, stSize, pVal);
        }

        return true;
    }

    bool erase(T const & val) requires (!std::is_pointer_v<T> && Index != nullptr)
    {
        return erase(val.*Index);
    }

    bool erase(T const & val) requires (std::is_pointer_v<T> && Index != nullptr)
    {
        return erase(val->*Index);
    }

private:
    static constexpr size_t SHIFT = (D == 4) ? 2 : 1;

    static void UpdateIndex(T & item, size_t stIndex) noexcept requires (!std::is_pointer_v<T> && Index != nullptr)
    {
        item.*Index = stIndex;
    }

    static void UpdateIndex(T & item, size_t stIndex) noexcept requires (std::is_pointer_v<T> && Index != nullptr)
    {
        item->*Index = stIndex;
    }

    static void UpdateIndex(T &, size_t) noexcept requires (Index == nullptr)
    {

    }

    void siftUp(size_t hole, T * const pVal)
    {
        T * const pData = m_pData;
        while (hole > 0)
        {
            size_t const parent = (hole - 1) >> SHIFT;
            if (!N::Greater(pData[parent], *pVal))
            {
                break;
            }

            relocate(pData + hole, pData + parent);
            UpdateIndex(pData[hole], hole);
            hole = parent;
        }

        relocate(pData + hole, pVal);
        UpdateIndex(pData[hole], hole);
    }

    void siftDown(size_t hole, size_t stSize, T * const pVal) requires (D == 2)
    {
        T * const pData = m_pData;
        size_t const doubleChildLimit = (stSize - 1) >> 1;
        while (hole < doubleChildLimit)
        {
            size_t child = (hole << 1) + 1;
            T * pChild = pData + child;
            if (N::Greater(pChild[0], pChild[1]))
            {
                ++child;
                ++pChild;
            }

            relocate(pData + hole, pChild);
            UpdateIndex(pData[hole], hole);
            hole = child;
        }

        if ((stSize & 1) == 0 && hole == (stSize >> 1) - 1)
        {
            size_t const child = (hole << 1) + 1;
            relocate(pData + hole, pData + child);
            UpdateIndex(pData[hole], hole);
            hole = child;
        }

        siftUp(hole, pVal);
    }

    void siftDown(size_t hole, size_t stSize, T * const pVal) requires (D == 4)
    {
        T * const pData = m_pData;
        size_t const fullChildLimit = (stSize - 1) >> 2;
        while (hole < fullChildLimit)
        {
            size_t const child = (hole << 2) + 1;
            T * const pChild = pData + child;

            size_t const offset01 = N::Greater(pChild[0], pChild[1]) ? 1 : 0;
            size_t const offset23 = N::Greater(pChild[2], pChild[3]) ? 3 : 2;
            size_t const bestOffset = N::Greater(pChild[offset01], pChild[offset23]) ? offset23 : offset01;
            size_t const best = child + bestOffset;

            relocate(pData + hole, pChild + bestOffset);
            UpdateIndex(pData[hole], hole);
            hole = best;
        }

        size_t const child = (hole << 2) + 1;
        if (child < stSize)
        {
            T * const pChild = pData + child;
            size_t bestOffset = 0;
            size_t const remain = stSize - child;
            if (remain > 1 && N::Greater(pChild[0], pChild[1]))
            {
                bestOffset = 1;
            }
            if (remain > 2 && N::Greater(pChild[bestOffset], pChild[2]))
            {
                bestOffset = 2;
            }

            relocate(pData + hole, pChild + bestOffset);
            UpdateIndex(pData[hole], hole);
            hole = child + bestOffset;
        }

        siftUp(hole, pVal);
    }

    bool enlarge()
    {
        size_t stCapacity = m_stCapacity == 0 ? 16 : (m_stCapacity << 1);
        if (stCapacity <= m_stCapacity || stCapacity > static_cast<size_t>(-1) / sizeof(T))
        {
            return false;
        }

        T * pNew = static_cast<T *>(g_oAllocator.allocate(sizeof(T) * stCapacity));
        if (pNew == nullptr)
        {
            return false;
        }

        if (m_pData != nullptr)
        {
            relocate(pNew, m_pData, m_stSize);
            g_oAllocator.deallocate(m_pData);
        }

        m_pData = pNew;
        m_stCapacity = stCapacity;
        return true;
    }

private:
    size_t m_stSize;
    size_t m_stCapacity;
    T * m_pData;
};