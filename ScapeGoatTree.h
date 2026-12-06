#pragma once

#include <stddef.h> // size_t
#include <utility>  // std::forward, std::move

#include "List.h"   // DlistQueue

template <typename T, typename N = T, size_t T::* Size = &T::m_stTreeSize, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class ScapeGoatTree
{
    // ALPHA = 3 / 4 = 0.75, floor(3 * stSize / 4) == stSize - floor((stSize + 3) / 4)
    static constexpr size_t AlphaLimit(size_t stSize) noexcept
    {
        return stSize - ((stSize + 3) >> 2);
    }

public:
    ScapeGoatTree(ScapeGoatTree const & other) = delete;
    ScapeGoatTree & operator=(ScapeGoatTree const & other) = delete;

    ScapeGoatTree(ScapeGoatTree && other) noexcept
        : m_stSize(other.m_stSize)
        , m_pRoot(other.m_pRoot)
        , m_lstItems(std::move(other.m_lstItems))
    {
        other.m_stSize = 0;
        other.m_pRoot = nullptr;
    }

    ScapeGoatTree & operator=(ScapeGoatTree && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_pRoot = other.m_pRoot;
            m_lstItems = std::move(other.m_lstItems);

            other.m_stSize = 0;
            other.m_pRoot = nullptr;
        }
        return *this;
    }

    ScapeGoatTree() noexcept : m_stSize(0), m_pRoot(nullptr)
    {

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
        return m_lstItems.head();
    }

    T * max() const noexcept
    {
        return m_lstItems.tail();
    }

    T * forward(T * pScan) const noexcept
    {
        return m_lstItems.forward(pScan);
    }

    T * backward(T * pScan) const noexcept
    {
        return m_lstItems.backward(pScan);
    }

    bool empty() const noexcept
    {
        return m_pRoot == nullptr;
    }

    size_t size() const noexcept
    {
        return m_stSize;
    }

    void clear() noexcept
    {
        m_stSize = 0;
        m_pRoot = nullptr;
        m_lstItems.clear();
    }

    void insert(T * pNode)
    {
        pNode->*Left = nullptr;
        pNode->*Right = nullptr;
        pNode->*Size = 1;
        if (m_pRoot == nullptr)
        {
            ++m_stSize;
            m_pRoot = pNode;
            m_lstItems.pushHead(pNode);
            return;
        }

        T * pScan = m_pRoot;
        T ** ppScan = &m_pRoot;
        T ** ppBuild = nullptr;
        for (;;)
        {
            size_t stNewSize = ++(pScan->*Size);
            if (N::Compare(pScan, pNode) > 0)
            {
                if (pScan->*Left == nullptr)
                {
                    pScan->*Left = pNode;
                    m_lstItems.chainBefore(pScan, pNode);
                    break;
                }

                if (ppBuild == nullptr)
                {
                    if (pScan->*Left->*Size >= AlphaLimit(stNewSize))
                    {
                        ppBuild = ppScan;
                    }
                    else 
                    {
                        ppScan = &(pScan->*Left);
                    }
                }

                pScan = pScan->*Left;
            }
            else
            {
                if (pScan->*Right == nullptr)
                {
                    pScan->*Right = pNode;
                    m_lstItems.chainBehind(pScan, pNode);
                    break;
                }

                if (ppBuild == nullptr)
                {
                    if (pScan->*Right->*Size >= AlphaLimit(stNewSize))
                    {
                        ppBuild = ppScan;
                    }
                    else 
                    {
                        ppScan = &(pScan->*Right);
                    }
                }

                pScan = pScan->*Right;
            }
        }

        if (ppBuild != nullptr)
        {
            Rebuild(ppBuild);
        }

        ++m_stSize;
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        T * pNode;
        T ** ppBuild = nullptr;
        if (m_pRoot == nullptr)
        {
            pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
            if (pNode == nullptr)
            {
                return nullptr;
            }

            m_pRoot = pNode;
            m_lstItems.pushHead(pNode);
        }
        else 
        {
            T * pScan = m_pRoot;
            T ** ppScan = &m_pRoot;
            for (;;)
            {
                auto ret = N::Compare(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
                if (ret == 0)
                {
                    T * pUndo = m_pRoot;
                    while (pUndo != pScan)
                    {
                        --(pUndo->*Size);
                        pUndo = N::Compare(pUndo, static_cast<typename std::remove_reference<Args>::type const &>(args)...) < 0 ? pUndo->*Right : pUndo->*Left;
                    }
                    N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                    return pScan;
                }

                size_t stNewSize = ++(pScan->*Size);
                if (ret > 0)
                {
                    if (pScan->*Left == nullptr)
                    {
                        pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
                        if (pNode == nullptr)
                        {
                            T * pUndo = m_pRoot;
                            do
                            {
                                --(pUndo->*Size);
                                pUndo = N::Compare(pUndo, static_cast<typename std::remove_reference<Args>::type const &>(args)...) < 0 ? pUndo->*Right : pUndo->*Left;
                            }
                            while (pUndo != nullptr);
                            return nullptr;
                        }

                        pScan->*Left = pNode;
                        m_lstItems.chainBefore(pScan, pNode);
                        break;
                    }

                    if (ppBuild == nullptr)
                    {
                        if (pScan->*Left->*Size >= AlphaLimit(stNewSize))
                        {
                            ppBuild = ppScan;
                        }
                        else 
                        {
                            ppScan = &(pScan->*Left);
                        }
                    }

                    pScan = pScan->*Left;
                }
                else
                {
                    if (pScan->*Right == nullptr)
                    {
                        pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
                        if (pNode == nullptr)
                        {
                            T * pUndo = m_pRoot;
                            do
                            {
                                --(pUndo->*Size);
                                pUndo = N::Compare(pUndo, static_cast<typename std::remove_reference<Args>::type const &>(args)...) < 0 ? pUndo->*Right : pUndo->*Left;
                            }
                            while (pUndo != nullptr);
                            return nullptr;
                        }

                        pScan->*Right = pNode;
                        m_lstItems.chainBehind(pScan, pNode);
                        break;
                    }

                    if (ppBuild == nullptr)
                    {
                        if (pScan->*Right->*Size >= AlphaLimit(stNewSize))
                        {
                            ppBuild = ppScan;
                        }
                        else 
                        {
                            ppScan = &(pScan->*Right);
                        }
                    }

                    pScan = pScan->*Right;
                }
            }
        }

        pNode->*Left = nullptr;
        pNode->*Right = nullptr;
        pNode->*Size = 1;
        if (ppBuild != nullptr)
        {
            Rebuild(ppBuild);
        }

        ++m_stSize;
        return pNode;
    }

    void remove(T * pNode)
    {
        T ** ppBuild = nullptr;
        T ** ppScan = &m_pRoot;
        for (;;)
        {
            T * pScan = *ppScan;
            if (pScan == pNode)
            {
                remove(ppBuild, ppScan, pScan);
                return;
            }

            size_t stNewSize = --(pScan->*Size);
            if (N::Compare(pScan, pNode) > 0)
            {
                if (ppBuild == nullptr && pScan->*Right != nullptr && pScan->*Right->*Size > AlphaLimit(stNewSize))
                {
                    ppBuild = ppScan;
                }

                ppScan = &(pScan->*Left);
            }
            else
            {
                if (ppBuild == nullptr && pScan->*Left != nullptr && pScan->*Left->*Size > AlphaLimit(stNewSize))
                {
                    ppBuild = ppScan;
                }

                ppScan = &(pScan->*Right);
            }
        }
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        if (m_pRoot == nullptr)
        {
            return nullptr;
        }

        T ** ppBuild = nullptr;
        T ** ppScan = &m_pRoot;
        for (;;)
        {
            T * pScan = *ppScan;
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                remove(ppBuild, ppScan, pScan);
                return pScan;
            }

            size_t stNewSize = --(pScan->*Size);
            if (ret > 0)
            {
                if (pScan->*Left == nullptr)
                {
                    break;
                }

                if (ppBuild == nullptr && pScan->*Right != nullptr && pScan->*Right->*Size > AlphaLimit(stNewSize))
                {
                    ppBuild = ppScan;
                }

                ppScan = &(pScan->*Left);
            }
            else
            {
                if (pScan->*Right == nullptr)
                {
                    break;
                }

                if (ppBuild == nullptr && pScan->*Left != nullptr && pScan->*Left->*Size > AlphaLimit(stNewSize))
                {
                    ppBuild = ppScan;
                }

                ppScan = &(pScan->*Right);
            }
        }

        T * pScan = m_pRoot;
        do
        {
            ++(pScan->*Size);
            pScan = N::Compare(pScan, args...) > 0 ? pScan->*Left : pScan->*Right;
        }
        while (pScan != nullptr);

        return nullptr;
    }

    template <typename... Args>
    T * search(Args const &... args) const 
    {
        T * pScan = m_pRoot;
        while (pScan != nullptr)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                return pScan;
            }

            pScan = ret > 0 ? pScan->*Left : pScan->*Right;
        }

        return nullptr;
    }

    template <typename... Args>
    T * greaterEqualBound(Args const &... args) const 
    {
        T * pNode = nullptr;
        T * pScan = m_pRoot;
        while (pScan != nullptr)
        {
            if (N::Compare(pScan, args...) < 0)
            {
                pScan = pScan->*Right;
            }
            else 
            {
                pNode = pScan;
                pScan = pScan->*Left;
            }
        }

        return pNode;
    }

    template <typename... Args>
    T * greaterThanBound(Args const &... args) const 
    {
        T * pNode = nullptr;
        T * pScan = m_pRoot;
        while (pScan != nullptr)
        {
            if (N::Compare(pScan, args...) <= 0)
            {
                pScan = pScan->*Right;
            }
            else 
            {
                pNode = pScan;
                pScan = pScan->*Left;
            }
        }

        return pNode;
    }

    template <typename... Args>
    T * lessEqualBound(Args const &... args) const 
    {
        T * pNode = nullptr;
        T * pScan = m_pRoot;
        while (pScan != nullptr)
        {
            if (N::Compare(pScan, args...) > 0)
            {
                pScan = pScan->*Left;
            }
            else 
            {
                pNode = pScan;
                pScan = pScan->*Right;
            }
        }

        return pNode;
    }

    template <typename... Args>
    T * lessThanBound(Args const &... args) const 
    {
        T * pNode = nullptr;
        T * pScan = m_pRoot;
        while (pScan != nullptr)
        {
            if (N::Compare(pScan, args...) >= 0)
            {
                pScan = pScan->*Left;
            }
            else 
            {
                pNode = pScan;
                pScan = pScan->*Right;
            }
        }

        return pNode;
    }

    T * at(size_t stIndex) const noexcept
    {
        if (stIndex >= m_stSize)
        {
            return nullptr;
        }

        T * pScan = m_pRoot;
        for (;;)
        {
            size_t stLeftSize = pScan->*Left == nullptr ? 0 : pScan->*Left->*Size;
            if (stIndex < stLeftSize)
            {
                pScan = pScan->*Left;
            }
            else if (stIndex > stLeftSize)
            {
                stIndex -= stLeftSize + 1;
                pScan = pScan->*Right;
            }
            else
            {
                return pScan;
            }
        }
    }

    template <typename... Args>
    size_t rank(Args const &... args) const
    {
        size_t stRank = 0;
        T * pScan = m_pRoot;
        while (pScan != nullptr)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret > 0)
            {
                pScan = pScan->*Left;
            }
            else if (ret < 0)
            {
                stRank += (pScan->*Left == nullptr ? 0 : pScan->*Left->*Size) + 1;
                pScan = pScan->*Right;
            }
            else
            {
                return stRank + (pScan->*Left == nullptr ? 0 : pScan->*Left->*Size);
            }
        }

        return static_cast<size_t>(-1);
    }

private:
    void remove(T ** ppBuild, T ** ppScan, T * pScan) noexcept
    {
        --m_stSize;
        m_lstItems.dechain(pScan, pScan);

        if (pScan->*Right == nullptr)
        {
            *ppScan = pScan->*Left;
        }
        else if (pScan->*Left == nullptr)
        {
            *ppScan = pScan->*Right;
        }
        else if (pScan->*Right->*Size >= pScan->*Left->*Size)
        {
            ppBuild = Replace<Right, Left>(ppBuild, ppScan, pScan);
        }
        else 
        {
            ppBuild = Replace<Left, Right>(ppBuild, ppScan, pScan);
        }

        if (ppBuild != nullptr)
        {
            Rebuild(ppBuild);
        }
    }

    template <T * T::* Child, T * T::* Other>
    static T ** Replace(T ** ppBuild, T ** ppLink, T * pNode) noexcept
    {
        --(pNode->*Size);

        T * pScan = pNode->*Child;
        if (pScan->*Other != nullptr)
        {
            T ** ppScan = &(pNode->*Child);
            do
            {
                size_t stScanSize = --(pScan->*Size);
                if (ppBuild == nullptr && pScan->*Child != nullptr && pScan->*Child->*Size > AlphaLimit(stScanSize))
                {
                    ppBuild = ppScan;
                }

                ppScan = &(pScan->*Other);
                pScan = pScan->*Other;
            }
            while (pScan->*Other != nullptr);

            *ppScan = pScan->*Child;

            if (ppBuild == &(pNode->*Child))
            {
                ppBuild = &(pScan->*Child);
            }

            pScan->*Child = pNode->*Child;
        }

        pScan->*Other = pNode->*Other;
        pScan->*Size = pNode->*Size;
        *ppLink = pScan;

        return ppBuild;
    }

    static void Rebuild(T ** ppRoot) noexcept
    {
        T * pRoot = *ppRoot;
        size_t stSize = pRoot->*Size;

        T * pCurr = pRoot;
        while (pCurr->*Left != nullptr)
        {
            pCurr = pCurr->*Left;
        }

        *ppRoot = BuildFromList(pCurr, stSize);
    }

    static T * BuildFromList(T *& pCurr, size_t stSize) noexcept
    {
        if (stSize == 1)
        {
            T * pNode = pCurr;
            pCurr = pCurr->*Next;
            pNode->*Left = nullptr;
            pNode->*Right = nullptr;
            pNode->*Size = 1;
            return pNode;
        }

        size_t stLeftSize = stSize >> 1;
        T * pLeft = BuildFromList(pCurr, stLeftSize);

        T * pNode = pCurr;
        pCurr = pCurr->*Next;

        pNode->*Left = pLeft;
        pNode->*Right = (stSize > 2) ? BuildFromList(pCurr, stSize - stLeftSize - 1) : nullptr;
        pNode->*Size = stSize;
        return pNode;
    }

private:
    size_t m_stSize;
    T * m_pRoot;
    DlistQueue<T, Prev, Next> m_lstItems;
};