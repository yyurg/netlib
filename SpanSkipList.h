#pragma once

#include <assert.h>  // assert
#include <stddef.h>  // size_t
#include <stdint.h>  // uintptr_t
#include <utility>   // std::forward

template <typename T>
struct SpanSkipListLevel
{
    T * m_pNext;
    union
    {
        T * m_pPrev;
        uintptr_t m_stSpan;
    };
};

template <typename T>
struct SpanSkipListNode
{
    size_t m_stLength;
    SpanSkipListLevel<T> m_aLevels[0];
};

template <typename T, typename N = T, size_t H = 64, SpanSkipListNode<T> T::* Node = &T::m_oSpanSkipListNode>
class SpanSkipList
{
public:
    SpanSkipList(SpanSkipList const & other) = delete;
    SpanSkipList & operator=(SpanSkipList const & other) = delete;

    SpanSkipList(SpanSkipList && other) noexcept
        : m_stSize(other.m_stSize)
        , m_stLength(other.m_stLength)
    {
        for (size_t i = 0; i < H; ++i)
        {
            m_aLevels[i] = other.m_aLevels[i];
        }

        other.clear();
    }

    SpanSkipList & operator=(SpanSkipList && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_stLength = other.m_stLength;
            for (size_t i = 0; i < H; ++i)
            {
                m_aLevels[i] = other.m_aLevels[i];
            }

            other.clear();
        }

        return *this;
    }

    SpanSkipList() noexcept
    {
        clear();
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return min();
    }

    T * tail() const noexcept
    {
        return max();
    }

    T * min() const noexcept
    {
        return m_aLevels->m_pNext;
    }

    T * max() const noexcept
    {
        return m_aLevels->m_pPrev;
    }

    T * forward(T * pScan) const noexcept
    {
        return (pScan->*Node).m_aLevels->m_pNext;
    }

    T * backward(T * pScan) const noexcept
    {
        return (pScan->*Node).m_aLevels->m_pPrev;
    }

    bool empty() const noexcept
    {
        return m_stSize == 0;
    }

    size_t size() const noexcept
    {
        return m_stSize;
    }

    void clear() noexcept
    {
        m_stSize = 0;
        m_stLength = 1;
        ::memset(m_aLevels, 0, H * sizeof(SpanSkipListLevel<T>));
    }

    void insert(T * pNode)
    {
        size_t i = m_stLength;
        size_t astRank[H + 1];
        SpanSkipListNode<T> * apUpdate[H];
        SpanSkipListNode<T> * pDirty = &m_oDirty;
        SpanSkipListNode<T> * pPrev = pDirty;
        T * pScan;
        astRank[i] = 0;
        while (i-- > 1)
        {
            astRank[i] = astRank[i + 1];
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != nullptr)
            {
                if (N::Compare(pScan, pNode) > 0)
                {
                    break;
                }

                astRank[i] += pPrev->m_aLevels[i].m_stSpan;
                pPrev = &(pScan->*Node);
            }

            apUpdate[i] = pPrev;
        }

        size_t stRank = astRank[1];
        while ((pScan = pPrev->m_aLevels->m_pNext) != nullptr)
        {
            if (N::Compare(pScan, pNode) > 0)
            {
                break;
            }

            ++stRank;
            pPrev = &(pScan->*Node);
        }

        insert(pNode, astRank, stRank, apUpdate, pPrev, pDirty);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        size_t i = m_stLength;
        size_t astRank[H + 1];
        SpanSkipListNode<T> * apUpdate[H];
        SpanSkipListNode<T> * pDirty = &m_oDirty;
        SpanSkipListNode<T> * pPrev = pDirty;
        T * pScan;
        astRank[i] = 0;
        while (i-- > 1)
        {
            astRank[i] = astRank[i + 1];
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != nullptr)
            {
                auto ret = N::Compare(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
                if (ret == 0)
                {
                    N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                    return pScan;
                }

                if (ret > 0)
                {
                    break;
                }

                astRank[i] += pPrev->m_aLevels[i].m_stSpan;
                pPrev = &(pScan->*Node);
            }

            apUpdate[i] = pPrev;
        }

        size_t stRank = astRank[1];
        while ((pScan = pPrev->m_aLevels->m_pNext) != nullptr)
        {
            auto ret = N::Compare(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
            if (ret == 0)
            {
                N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                return pScan;
            }

            if (ret > 0)
            {
                break;
            }

            ++stRank;
            pPrev = &(pScan->*Node);
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode != nullptr) [[likely]]
        {
            insert(pNode, astRank, stRank, apUpdate, pPrev, pDirty);
        }

        return pNode;
    }

    void remove(T * pNode)
    {
        SpanSkipListNode<T> & oNode = pNode->*Node;
        size_t const stTargetLen = oNode.m_stLength;
        size_t i = m_stLength;
        SpanSkipListNode<T> * pPrev = &m_oDirty;
        while (i > stTargetLen)
        {
            --i;
            T * pScan;
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != nullptr)
            {
                if (N::Compare(pScan, pNode) >= 0)
                {
                    break;
                }

                pPrev = &(pScan->*Node);
            }
            --(pPrev->m_aLevels[i].m_stSpan);
        }

        if (i > 1)
        {
            --i;
            while (pPrev->m_aLevels[i].m_pNext != pNode)
            {
                pPrev = &(pPrev->m_aLevels[i].m_pNext->*Node);
            }
            adjust(i, pPrev, pNode);
        }

        while (m_stLength > 1 && m_aLevels[m_stLength - 1].m_pNext == nullptr)
        {
            --m_stLength;
        }

        T * pNext0 = oNode.m_aLevels->m_pNext;
        T * pPrev0 = oNode.m_aLevels->m_pPrev;
        SpanSkipListNode<T> * pPrevNode = pPrev0 == nullptr ? &m_oDirty : &(pPrev0->*Node);
        SpanSkipListNode<T> * pNextNode = pNext0 == nullptr ? &m_oDirty : &(pNext0->*Node);
        pPrevNode->m_aLevels->m_pNext = pNext0;
        pNextNode->m_aLevels->m_pPrev = pPrev0;

        --m_stSize;
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        size_t i = m_stLength;
        SpanSkipListNode<T> * apUpdate[H];
        SpanSkipListNode<T> * pPrev = &m_oDirty;
        T * pLast = nullptr;
        T * pScan;
        while (i-- > 1)
        {
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != pLast)
            {
                auto ret = N::Compare(pScan, args...);
                if (ret == 0)
                {
                    adjust(i, pPrev, pScan);
                    remove(pScan, apUpdate, i + 1);
                    return pScan;
                }

                if (ret > 0)
                {
                    pLast = pScan;
                    break;
                }

                pPrev = &(pScan->*Node);
            }

            apUpdate[i] = pPrev;
        }

        while ((pScan = pPrev->m_aLevels->m_pNext) != pLast)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                remove(pScan, apUpdate, 1);
                return pScan;
            }

            if (ret > 0)
            {
                break;
            }

            pPrev = &(pScan->*Node);
        }

        return nullptr;
    }

    template <typename... Args>
    T * search(Args const &... args) const
    {
        size_t i = m_stLength;
        SpanSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != pLast)
            {
                auto ret = N::Compare(pScan, args...);
                if (ret == 0)
                {
                    return pScan;
                }

                if (ret > 0)
                {
                    pLast = pScan;
                    break;
                }

                pPrev = &(pScan->*Node);
            }
        }

        return nullptr;
    }

    template <typename... Args>
    T * greaterEqualBound(Args const &... args) const 
    {
        size_t i = m_stLength;
        SpanSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != pLast)
            {
                if (N::Compare(pScan, args...) >= 0)
                {
                    pLast = pScan;
                    break;
                }

                pPrev = &(pScan->*Node);
            }
        }

        return pLast;
    }

    template <typename... Args>
    T * greaterThanBound(Args const &... args) const 
    {
        size_t i = m_stLength;
        SpanSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != pLast)
            {
                if (N::Compare(pScan, args...) > 0)
                {
                    pLast = pScan;
                    break;
                }

                pPrev = &(pScan->*Node);
            }
        }

        return pLast;
    }

    template <typename... Args>
    T * lessEqualBound(Args const &... args) const 
    {
        T * pNode = greaterThanBound(args...);
        return pNode == nullptr ? max() : backward(pNode);
    }

    template <typename... Args>
    T * lessThanBound(Args const &... args) const 
    {
        T * pNode = greaterEqualBound(args...);
        return pNode == nullptr ? max() : backward(pNode);
    }

    T * at(size_t stIndex) const noexcept
    {
        if (stIndex >= m_stSize)
        {
            return nullptr;
        }

        size_t stRemain = stIndex + 1;
        size_t i = m_stLength;
        SpanSkipListNode<T> const * pPrev = &m_oDirty;
        T * pNode = nullptr;
        while (i-- > 1)
        {
            T * pScan;
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != nullptr && pPrev->m_aLevels[i].m_stSpan <= stRemain)
            {
                stRemain -= pPrev->m_aLevels[i].m_stSpan;
                pNode = pScan;
                if (stRemain == 0)
                {
                    return pNode;
                }
                pPrev = &(pScan->*Node);
            }
        }

        while (stRemain > 0)
        {
            --stRemain;
            pNode = pPrev->m_aLevels->m_pNext;
            pPrev = &(pNode->*Node);
        }

        return pNode;
    }

    template <typename... Args>
    size_t rank(Args const &... args) const
    {
        size_t stRank = 0;
        size_t i = m_stLength;
        SpanSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        T * pScan;
        while (i-- > 1)
        {
            while ((pScan = pPrev->m_aLevels[i].m_pNext) != pLast)
            {
                auto ret = N::Compare(pScan, args...);
                if (ret > 0)
                {
                    pLast = pScan;
                    break;
                }

                stRank += pPrev->m_aLevels[i].m_stSpan;
                if (ret == 0)
                {
                    return stRank - 1;
                }

                pPrev = &(pScan->*Node);
            }
        }

        while ((pScan = pPrev->m_aLevels->m_pNext) != pLast)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                return stRank;
            }

            if (ret > 0)
            {
                break;
            }

            ++stRank;
            pPrev = &(pScan->*Node);
        }

        return static_cast<size_t>(-1);
    }

private:
    void insert(T * pNode, size_t astRank[], size_t stRank, SpanSkipListNode<T> * apUpdate[], SpanSkipListNode<T> * pPrev, SpanSkipListNode<T> * pDirty) noexcept
    {
        SpanSkipListNode<T> & oNode = pNode->*Node;
        SpanSkipListLevel<T> * const aNodeLevels = oNode.m_aLevels;
        size_t const stLength = oNode.m_stLength;
        for (; m_stLength < stLength; ++m_stLength)
        {
            astRank[m_stLength] = 0;
            apUpdate[m_stLength] = pDirty;
            m_aLevels[m_stLength].m_stSpan = m_stSize;
        }

        size_t i = 1;
        for (; i < stLength; ++i)
        {
            size_t const stDelta = stRank - astRank[i];
            SpanSkipListLevel<T> & oUpLevel = apUpdate[i]->m_aLevels[i];
            aNodeLevels[i].m_pNext = oUpLevel.m_pNext;
            aNodeLevels[i].m_stSpan = oUpLevel.m_stSpan - stDelta;
            oUpLevel.m_pNext = pNode;
            oUpLevel.m_stSpan = stDelta + 1;
        }

        for (; i < m_stLength; ++i)
        {
            ++(apUpdate[i]->m_aLevels[i].m_stSpan);
        }

        T * const pNext0 = pPrev->m_aLevels->m_pNext;
        SpanSkipListNode<T> * const pNextNode = pNext0 == nullptr ? pDirty : &(pNext0->*Node);
        aNodeLevels->m_pNext = pNext0;
        aNodeLevels->m_pPrev = pNextNode->m_aLevels->m_pPrev;
        pPrev->m_aLevels->m_pNext = pNode;
        pNextNode->m_aLevels->m_pPrev = pNode;

        ++m_stSize;
    }

    void adjust(size_t i, SpanSkipListNode<T> * pPrev, T * pScan) noexcept
    {
        SpanSkipListLevel<T> const * const aScanLevels = (pScan->*Node).m_aLevels;
        for (;;)
        {
            pPrev->m_aLevels[i].m_stSpan += aScanLevels[i].m_stSpan - 1;
            pPrev->m_aLevels[i].m_pNext = aScanLevels[i].m_pNext;
            if (i-- == 1)
            {
                break;
            }

            while (pScan != pPrev->m_aLevels[i].m_pNext)
            {
                pPrev = &(pPrev->m_aLevels[i].m_pNext->*Node);
            }
        }
    }

    void remove(T * pNode, SpanSkipListNode<T> ** apUpdate, size_t stLength) noexcept
    {
        for (size_t j = stLength; j < m_stLength; ++j)
        {
            --(apUpdate[j]->m_aLevels[j].m_stSpan);
        }

        while (m_stLength > 1 && m_aLevels[m_stLength - 1].m_pNext == nullptr)
        {
            --m_stLength;
        }

        SpanSkipListNode<T> & oNode = pNode->*Node;
        T * pNext = oNode.m_aLevels->m_pNext;
        T * pPrev = oNode.m_aLevels->m_pPrev;
        SpanSkipListNode<T> * pPrevNode = pPrev == nullptr ? &m_oDirty : &(pPrev->*Node);
        SpanSkipListNode<T> * pNextNode = pNext == nullptr ? &m_oDirty : &(pNext->*Node);
        pPrevNode->m_aLevels->m_pNext = pNext;
        pNextNode->m_aLevels->m_pPrev = pPrev;

        --m_stSize;
    }

private:
    size_t m_stSize;
    union
    {
        SpanSkipListNode<T> m_oDirty;
        struct
        {
            size_t m_stLength;
            SpanSkipListLevel<T> m_aLevels[H];
        };
    };
};