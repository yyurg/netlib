#pragma once

#include <assert.h>  // assert
#include <stddef.h>  // size_t
#include <utility>   // std::forward

template <typename T>
struct SingleSkipListNode
{
    size_t m_stLength;
    T * m_apLevels[0];
};

template <typename T, typename N = T, size_t H = 64, SingleSkipListNode<T> T::* Node = &T::m_oSingleSkipListNode>
class SingleSkipList
{
public: 
    SingleSkipList(SingleSkipList const & other) = delete;
    SingleSkipList & operator=(SingleSkipList const & other) = delete;

    SingleSkipList(SingleSkipList && other) noexcept
        : m_stSize(other.m_stSize)
        , m_stLength(other.m_stLength)
    {
        for (size_t i = 0; i < H; ++i)
        {
            m_apLevels[i] = other.m_apLevels[i];
        }

        other.clear();
    }

    SingleSkipList & operator=(SingleSkipList && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_stLength = other.m_stLength;
            for (size_t i = 0; i < H; ++i)
            {
                m_apLevels[i] = other.m_apLevels[i];
            }

            other.clear();
        }

        return *this;
    }

    SingleSkipList() noexcept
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

    T * min() const noexcept
    {
        return m_apLevels[0];
    }

    T * forward(T * pScan) const noexcept
    {
        return (pScan->*Node).m_apLevels[0];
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
        m_stLength = 0;
        ::memset(m_apLevels, 0, H * sizeof(T *));
    }

    void insert(T * pNode)
    {
        size_t i = m_stLength;
        SingleSkipListNode<T> * apUpdate[H];
        SingleSkipListNode<T> * pDirty = &m_oDirty;
        SingleSkipListNode<T> * pPrev = pDirty;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != nullptr)
            {
                if (N::Compare(pScan, pNode) > 0)
                {
                    break;
                }

                pPrev = &(pScan->*Node);
            }

            apUpdate[i] = pPrev;
        }

        insert(pNode, apUpdate, pDirty);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        size_t i = m_stLength;
        SingleSkipListNode<T> * apUpdate[H];
        SingleSkipListNode<T> * pDirty = &m_oDirty;
        SingleSkipListNode<T> * pPrev = pDirty;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != nullptr)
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

                pPrev = &(pScan->*Node);
            }

            apUpdate[i] = pPrev;
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode != nullptr) [[likely]]
        {
            insert(pNode, apUpdate, pDirty);
        }

        return pNode;
    }

    void remove(T * pNode)
    {
        size_t i = m_stLength;
        size_t const stTargetLen = (pNode->*Node).m_stLength;
        SingleSkipListNode<T> * pPrev = &m_oDirty;
        while (i-- > stTargetLen)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != nullptr)
            {
                if (N::Compare(pScan, pNode) >= 0)
                {
                    break;
                }

                pPrev = &(pScan->*Node);
            }
        }

        while (pPrev->m_apLevels[i] != pNode)
        {
            pPrev = &(pPrev->m_apLevels[i]->*Node);
        }

        remove(i, pPrev, pNode);
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        size_t i = m_stLength;
        SingleSkipListNode<T> * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != pLast)
            {
                auto ret = N::Compare(pScan, args...);
                if (ret == 0)
                {
                    remove(i, pPrev, pScan);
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
    T * search(Args const &... args) const 
    {
        size_t i = m_stLength;
        SingleSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != pLast)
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
        SingleSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != pLast)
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
        SingleSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != pLast)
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
        size_t i = m_stLength;
        T * pNode = nullptr;
        SingleSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != pLast)
            {
                if (N::Compare(pScan, args...) > 0)
                {
                    pLast = pScan;
                    break;
                }

                pNode = pScan;
                pPrev = &(pScan->*Node);
            }
        }

        return pNode;
    }

    template <typename... Args>
    T * lessThanBound(Args const &... args) const 
    {
        size_t i = m_stLength;
        T * pNode = nullptr;
        SingleSkipListNode<T> const * pPrev = &m_oDirty;
        T * pLast = nullptr;
        while (i-- > 0)
        {
            T * pScan;
            while ((pScan = pPrev->m_apLevels[i]) != pLast)
            {
                if (N::Compare(pScan, args...) >= 0)
                {
                    pLast = pScan;
                    break;
                }

                pNode = pScan;
                pPrev = &(pScan->*Node);
            }
        }

        return pNode;
    }

private:
    void insert(T * pNode, SingleSkipListNode<T> * apUpdate[], SingleSkipListNode<T> * pDirty) noexcept
    {
        SingleSkipListNode<T> & oNode = pNode->*Node;
        T ** const apNodeLevels = oNode.m_apLevels;
        size_t const stLength = oNode.m_stLength;
        for (; m_stLength < stLength; ++m_stLength)
        {
            apUpdate[m_stLength] = pDirty;
        }

        for (size_t i = 0; i < stLength; ++i)
        {
            apNodeLevels[i] = apUpdate[i]->m_apLevels[i];
            apUpdate[i]->m_apLevels[i] = pNode;
        }

        ++m_stSize;
    }

    void remove(size_t i, SingleSkipListNode<T> * pPrev, T * pScan) noexcept
    {
        T * const * const apScanLevels = (pScan->*Node).m_apLevels;
        for (;;)
        {
            pPrev->m_apLevels[i] = apScanLevels[i];
            if (i-- == 0)
            {
                break;
            }

            while (pScan != pPrev->m_apLevels[i])
            {
                pPrev = &(pPrev->m_apLevels[i]->*Node);
            }
        }

        while (m_stLength > 0 && m_apLevels[m_stLength - 1] == nullptr)
        {
            --m_stLength;
        }

        --m_stSize;
    }

private:
    size_t m_stSize;
    union
    {
        SingleSkipListNode<T> m_oDirty;
        struct
        {
            size_t m_stLength;
            T * m_apLevels[H];
        };
    };
};