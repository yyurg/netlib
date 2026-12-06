#pragma once

#include <stddef.h>  // size_t
#include <utility>   // std::forward, std::move

#include "List.h"    // DlistQueue, DlistCircle

template <typename T, typename N = T, size_t T::* Size = &T::m_stTreeSize, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class WeightBalancedTree
{
    static constexpr size_t MAX_STACK_DEPTH = 64;

    typedef void (*MaintainFuncPtr)(T ** ppScan, T * pScan);
    struct MaintainContext
    {
        T ** m_ppScan;
        MaintainFuncPtr m_pfnMaintain;

        void callback() noexcept
        {
            m_pfnMaintain(m_ppScan, *m_ppScan);
        }
    };

public:
    WeightBalancedTree(WeightBalancedTree const & other) = delete;
    WeightBalancedTree & operator=(WeightBalancedTree const & other) = delete;

    WeightBalancedTree(WeightBalancedTree && other) noexcept
        : m_stSize(other.m_stSize)
        , m_pRoot(other.m_pRoot)
        , m_lstItems(std::move(other.m_lstItems))
    {
        other.m_stSize = 0;
        other.m_pRoot = nullptr;
    }

    WeightBalancedTree & operator=(WeightBalancedTree && other) noexcept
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

    WeightBalancedTree() noexcept : m_stSize(0), m_pRoot(nullptr)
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

        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T ** ppScan = &m_pRoot;
        T * pScan = m_pRoot;
        for (;;)
        {
            size_t stNewSize = ++(pScan->*Size);
            if (N::Compare(pScan, pNode) > 0)
            {
                T * pLeft = pScan->*Left;
                if (pLeft == nullptr)
                {
                    pScan->*Left = pNode;
                    m_lstItems.chainBefore(pScan, pNode);
                    break;
                }

                T * pRight = pScan->*Right;
                if (pRight == nullptr)
                {
                    if (stNewSize > 3)
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain1<Left, Right>;
                        ++p;
                    }
                }
                else
                {
                    if (stNewSize > (4 * pRight->*Size + 3))
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain2<Left, Right>;
                        ++p;
                    }
                }

                ppScan = &(pScan->*Left);
                pScan = pLeft;
            }
            else
            {
                T * pRight = pScan->*Right;
                if (pRight == nullptr)
                {
                    pScan->*Right = pNode;
                    m_lstItems.chainBehind(pScan, pNode);
                    break;
                }

                T * pLeft = pScan->*Left;
                if (pLeft == nullptr)
                {
                    if (stNewSize > 3)
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain1<Right, Left>;
                        ++p;
                    }
                }
                else
                {
                    if (stNewSize > (4 * pLeft->*Size + 3))
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain2<Right, Left>;
                        ++p;
                    }
                }

                ppScan = &(pScan->*Right);
                pScan = pRight;
            }
        }

        while (p != ctx)
        {
            --p;
            p->callback();
        }

        ++m_stSize;
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        T * pNode;
        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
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
            T ** ppScan = &m_pRoot;
            T * pScan = m_pRoot;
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
                    T * pLeft = pScan->*Left;
                    if (pLeft == nullptr)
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

                    T * pRight = pScan->*Right;
                    if (pRight == nullptr)
                    {
                        if (stNewSize > 3)
                        {
                            p->m_ppScan = ppScan;
                            p->m_pfnMaintain = &Maintain1<Left, Right>;
                            ++p;
                        }
                    }
                    else
                    {
                        if (stNewSize > (4 * pRight->*Size + 3))
                        {
                            p->m_ppScan = ppScan;
                            p->m_pfnMaintain = &Maintain2<Left, Right>;
                            ++p;
                        }
                    }

                    ppScan = &(pScan->*Left);
                    pScan = pLeft;
                }
                else
                {
                    T * pRight = pScan->*Right;
                    if (pRight == nullptr)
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

                    T * pLeft = pScan->*Left;
                    if (pLeft == nullptr)
                    {
                        if (stNewSize > 3)
                        {
                            p->m_ppScan = ppScan;
                            p->m_pfnMaintain = &Maintain1<Right, Left>;
                            ++p;
                        }
                    }
                    else
                    {
                        if (stNewSize > (4 * pLeft->*Size + 3))
                        {
                            p->m_ppScan = ppScan;
                            p->m_pfnMaintain = &Maintain2<Right, Left>;
                            ++p;
                        }
                    }

                    ppScan = &(pScan->*Right);
                    pScan = pRight;
                }
            }
        }

        pNode->*Left = nullptr;
        pNode->*Right = nullptr;
        pNode->*Size = 1;
        while (p != ctx)
        {
            --p;
            p->callback();
        }

        ++m_stSize;
        return pNode;
    }

    void remove(T * pNode)
    {
        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T ** ppScan = &m_pRoot;
        T * pScan = m_pRoot;
        for (;;)
        {
            if (pScan == pNode)
            {
                remove(ctx, p, ppScan, pScan);
                return;
            }

            size_t stNewSize = --(pScan->*Size);
            if (N::Compare(pScan, pNode) > 0)
            {
                T * pLeft = pScan->*Left;
                if (stNewSize >= 4 * pLeft->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain3<Right, Left>;
                    ++p;
                }

                ppScan = &(pScan->*Left);
                pScan = pLeft;
            }
            else
            {
                T * pRight = pScan->*Right;
                if (stNewSize >= 4 * pRight->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain3<Left, Right>;
                    ++p;
                }

                ppScan = &(pScan->*Right);
                pScan = pRight;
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

        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T ** ppScan = &m_pRoot;
        T * pScan = m_pRoot;
        for (;;)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                remove(ctx, p, ppScan, pScan);
                return pScan;
            }

            size_t stNewSize = --(pScan->*Size);
            if (ret > 0)
            {
                T * pLeft = pScan->*Left;
                if (pLeft == nullptr)
                {
                    break;
                }

                if (stNewSize >= 4 * pLeft->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain3<Right, Left>;
                    ++p;
                }

                ppScan = &(pScan->*Left);
                pScan = pLeft;
            }
            else
            {
                T * pRight = pScan->*Right;
                if (pRight == nullptr)
                {
                    break;
                }

                if (stNewSize >= 4 * pRight->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain3<Left, Right>;
                    ++p;
                }

                ppScan = &(pScan->*Right);
                pScan = pRight;
            }
        }

        pScan = m_pRoot;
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
            T * pLeft = pScan->*Left;
            size_t stLeftSize = pLeft == nullptr ? 0 : pLeft->*Size;
            if (stIndex < stLeftSize)
            {
                pScan = pLeft;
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
                T * pLeft = pScan->*Left;
                stRank += (pLeft == nullptr ? 0 : pLeft->*Size) + 1;
                pScan = pScan->*Right;
            }
            else
            {
                T * pLeft = pScan->*Left;
                return stRank + (pLeft == nullptr ? 0 : pLeft->*Size);
            }
        }

        return static_cast<size_t>(-1);
    }

private:
    void remove(MaintainContext * ctx, MaintainContext * p, T ** ppScan, T * pScan) noexcept
    {
        --m_stSize;
        m_lstItems.dechain(pScan, pScan);

        T * pRight = pScan->*Right;
        T * pLeft = pScan->*Left;
        if (pRight == nullptr)
        {
            *ppScan = pLeft;
        }
        else if (pLeft == nullptr)
        {
            *ppScan = pRight;
        }
        else if (pRight->*Size >= pLeft->*Size)
        {
            Replace<Right, Left>(p, ppScan, pScan);
        }
        else
        {
            Replace<Left, Right>(p, ppScan, pScan);
        }

        while (p != ctx)
        {
            --p;
            p->callback();
        }
    }

    template <T * T::* Child, T * T::* Other>
    static void Replace(MaintainContext * p, T ** ppLink, T * pNode) noexcept
    {
        --(pNode->*Size);

        T * pScan = pNode->*Child;
        T * pOther = pScan->*Other;
        if (pOther != nullptr)
        {
            MaintainContext * ctx = p;
            T ** ppScan = &(pNode->*Child);
            do
            {
                size_t stNewSize = --(pScan->*Size);
                if (stNewSize >= 4 * pOther->*Size)
                {
                    p->m_ppScan = ppScan;
                    ++p;
                }

                ppScan = &(pScan->*Other);
                pScan = pOther;
                pOther = pScan->*Other;
            }
            while (pOther != nullptr);

            *ppScan = pScan->*Child;

            while (p != ctx)
            {
                --p;
                Maintain3<Child, Other>(p->m_ppScan, *p->m_ppScan);
            }

            pScan->*Child = pNode->*Child;
        }

        pScan->*Other = pNode->*Other;
        pScan->*Size = pNode->*Size;
        *ppLink = pScan;
    }

    template <T * T::* Child, T * T::* Other>
    static void Maintain1(T ** ppScan, T * pScan) noexcept
    {
        T * pChild = pScan->*Child;
        T * pGrandChild = pChild->*Child;
        if (pGrandChild == nullptr)
        {
            *ppScan = Rotate_2<Child, Other>(pScan, pChild, 3);
            return;
        }

        size_t s1 = pGrandChild->*Size;
        size_t stChildSize = pChild->*Size;
        if (stChildSize <= (3 * s1 + 1))
        {
            *ppScan = Rotate_1<Child, Other>(pScan, pChild, s1);
        }
        else
        {
            *ppScan = Rotate_2<Child, Other>(pScan, pChild, stChildSize);
        }
    }

    template <T * T::* Child, T * T::* Other>
    static void Maintain2(T ** ppScan, T * pScan) noexcept
    {
        T * pChild = pScan->*Child;
        size_t s1 = pChild->*Child->*Size;
        size_t stChildSize = pChild->*Size;
        if (stChildSize <= (3 * s1 + 1))
        {
            *ppScan = Rotate_1<Child, Other>(pScan, pChild, s1);
        }
        else
        {
            *ppScan = Rotate_2<Child, Other>(pScan, pChild, stChildSize);
        }
    }

    template <T * T::* Child, T * T::* Other>
    static void Maintain3(T ** ppScan, T * pScan) noexcept
    {
        if (pScan->*Other == nullptr)
        {
            Maintain1<Child, Other>(ppScan, pScan);
        }
        else
        {
            Maintain2<Child, Other>(ppScan, pScan);
        }
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_1(T * pOld, T * pNew, size_t stSize) noexcept
    {
        pOld->*Child = pNew->*Other;
        pNew->*Other = pOld;
        size_t s0 = pOld->*Size;
        pNew->*Size = s0;
        pOld->*Size = s0 - stSize - 1;
        return pNew;
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_2(T * pOld, T * pTep, size_t stChildSize) noexcept
    {
        T * pNew = pTep->*Other;
        T * pLrr = pNew->*Other;
        size_t s0 = pOld->*Size;
        size_t s2 = pLrr == nullptr ? 0 : pLrr->*Size;
        pTep->*Other = pNew->*Child;
        pOld->*Child = pLrr;
        pNew->*Child = pTep;
        pNew->*Other = pOld;
        pNew->*Size = s0;
        pOld->*Size = s0 - stChildSize + s2;
        pTep->*Size = stChildSize - s2 - 1;
        return pNew;
    }

private:
    size_t m_stSize;
    T * m_pRoot;
    DlistQueue<T, Prev, Next> m_lstItems;
};

template <typename T, typename N = T, size_t T::* Size = &T::m_stTreeSize, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class WeightBalancedTree1
{
    static constexpr size_t MAX_STACK_DEPTH = 64;

    typedef void (*MaintainFuncPtr)(T ** ppScan, T * pScan);
    struct MaintainContext
    {
        T ** m_ppScan;
        MaintainFuncPtr m_pfnMaintain;

        void callback() noexcept
        {
            m_pfnMaintain(m_ppScan, *m_ppScan);
        }
    };

public:
    WeightBalancedTree1(WeightBalancedTree1 const & other) = delete;
    WeightBalancedTree1(WeightBalancedTree1 && other) = delete;
    WeightBalancedTree1 & operator=(WeightBalancedTree1 const & other) = delete;
    WeightBalancedTree1 & operator=(WeightBalancedTree1 && other) = delete;

    WeightBalancedTree1() noexcept
    {
        clear();
    }

    constexpr T const * dirty() const noexcept
    {
        return m_lstItems.dirty();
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
        return m_lstItems.empty();
    }

    size_t size() const noexcept
    {
        return m_pRoot->*Size;
    }

    void clear() noexcept
    {
        m_lstItems.clear();
        m_pRoot = m_lstItems.dirty();
        m_pRoot->*Left = m_pRoot;
        m_pRoot->*Right = m_pRoot;
        m_pRoot->*Size = 0;
    }

    void insert(T * pNode)
    {
        T * pDirty = m_lstItems.dirty();
        pNode->*Left = pDirty;
        pNode->*Right = pDirty;
        pNode->*Size = 1;
        if (m_pRoot == pDirty)
        {
            m_pRoot = pNode;
            m_lstItems.pushHead(pNode);
            return;
        }

        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T ** ppScan = &m_pRoot;
        T * pScan = m_pRoot;
        for (;;)
        {
            size_t stNewSize = ++(pScan->*Size);
            if (N::Compare(pScan, pNode) > 0)
            {
                T * pLeft = pScan->*Left;
                if (pLeft == pDirty)
                {
                    pScan->*Left = pNode;
                    m_lstItems.chainBefore(pScan, pNode);
                    break;
                }

                if (stNewSize > (4 * pScan->*Right->*Size + 3))
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain<Left, Right>;
                    ++p;
                }

                ppScan = &(pScan->*Left);
                pScan = pLeft;
            }
            else
            {
                T * pRight = pScan->*Right;
                if (pRight == pDirty)
                {
                    pScan->*Right = pNode;
                    m_lstItems.chainBehind(pScan, pNode);
                    break;
                }

                if (stNewSize > (4 * pScan->*Left->*Size + 3))
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain<Right, Left>;
                    ++p;
                }

                ppScan = &(pScan->*Right);
                pScan = pRight;
            }
        }

        while (p != ctx)
        {
            --p;
            p->callback();
        }
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        T * pNode;
        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T * pDirty = m_lstItems.dirty();
        if (m_pRoot == pDirty)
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
            T ** ppScan = &m_pRoot;
            T * pScan = m_pRoot;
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
                    T * pLeft = pScan->*Left;
                    if (pLeft == pDirty)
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
                            while (pUndo != pDirty);
                            return nullptr;
                        }

                        pScan->*Left = pNode;
                        m_lstItems.chainBefore(pScan, pNode);
                        break;
                    }

                    if (stNewSize > (4 * pScan->*Right->*Size + 3))
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain<Left, Right>;
                        ++p;
                    }

                    ppScan = &(pScan->*Left);
                    pScan = pLeft;
                }
                else
                {
                    T * pRight = pScan->*Right;
                    if (pRight == pDirty)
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
                            while (pUndo != pDirty);
                            return nullptr;
                        }

                        pScan->*Right = pNode;
                        m_lstItems.chainBehind(pScan, pNode);
                        break;
                    }

                    if (stNewSize > (4 * pScan->*Left->*Size + 3))
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain<Right, Left>;
                        ++p;
                    }

                    ppScan = &(pScan->*Right);
                    pScan = pRight;
                }
            }
        }

        pNode->*Left = pDirty;
        pNode->*Right = pDirty;
        pNode->*Size = 1;
        while (p != ctx)
        {
            --p;
            p->callback();
        }

        return pNode;
    }

    void remove(T * pNode)
    {
        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T ** ppScan = &m_pRoot;
        T * pScan = m_pRoot;
        for (;;)
        {
            if (pScan == pNode)
            {
                remove(ctx, p, ppScan, pScan, m_lstItems.dirty());
                return;
            }

            size_t stNewSize = --(pScan->*Size);
            if (N::Compare(pScan, pNode) > 0)
            {
                T * pLeft = pScan->*Left;
                if (stNewSize >= 4 * pLeft->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain<Right, Left>;
                    ++p;
                }

                ppScan = &(pScan->*Left);
                pScan = pLeft;
            }
            else
            {
                T * pRight = pScan->*Right;
                if (stNewSize >= 4 * pRight->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain<Left, Right>;
                    ++p;
                }

                ppScan = &(pScan->*Right);
                pScan = pRight;
            }
        }
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        T * pDirty = m_lstItems.dirty();
        if (m_pRoot == pDirty)
        {
            return pDirty;
        }

        MaintainContext ctx[MAX_STACK_DEPTH];
        MaintainContext * p = ctx;
        T ** ppScan = &m_pRoot;
        T * pScan = m_pRoot;
        for (;;)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                remove(ctx, p, ppScan, pScan, pDirty);
                return pScan;
            }

            size_t stNewSize = --(pScan->*Size);
            if (ret > 0)
            {
                T * pLeft = pScan->*Left;
                if (pLeft == pDirty)
                {
                    break;
                }

                if (stNewSize >= 4 * pLeft->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain<Right, Left>;
                    ++p;
                }

                ppScan = &(pScan->*Left);
                pScan = pLeft;
            }
            else
            {
                T * pRight = pScan->*Right;
                if (pRight == pDirty)
                {
                    break;
                }

                if (stNewSize >= 4 * pRight->*Size)
                {
                    p->m_ppScan = ppScan;
                    p->m_pfnMaintain = &Maintain<Left, Right>;
                    ++p;
                }

                ppScan = &(pScan->*Right);
                pScan = pRight;
            }
        }

        pScan = m_pRoot;
        do
        {
            ++(pScan->*Size);
            pScan = N::Compare(pScan, args...) > 0 ? pScan->*Left : pScan->*Right;
        }
        while (pScan != pDirty);

        return pDirty;
    }

    template <typename... Args>
    T * search(Args const &... args) const
    {
        T * pDirty = const_cast<T *>(m_lstItems.dirty());
        T * pScan = m_pRoot;
        while (pScan != pDirty)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret == 0)
            {
                return pScan;
            }

            pScan = ret > 0 ? pScan->*Left : pScan->*Right;
        }

        return pDirty;
    }

    template <typename... Args>
    T * greaterEqualBound(Args const &... args) const
    {
        T * pDirty = const_cast<T *>(m_lstItems.dirty());
        T * pNode = pDirty;
        T * pScan = m_pRoot;
        while (pScan != pDirty)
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
        T * pDirty = const_cast<T *>(m_lstItems.dirty());
        T * pNode = pDirty;
        T * pScan = m_pRoot;
        while (pScan != pDirty)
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
        T * pDirty = const_cast<T *>(m_lstItems.dirty());
        T * pNode = pDirty;
        T * pScan = m_pRoot;
        while (pScan != pDirty)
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
        T * pDirty = const_cast<T *>(m_lstItems.dirty());
        T * pNode = pDirty;
        T * pScan = m_pRoot;
        while (pScan != pDirty)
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
        if (stIndex >= m_pRoot->*Size)
        {
            return const_cast<T *>(m_lstItems.dirty());
        }

        T * pScan = m_pRoot;
        for (;;)
        {
            T * pLeft = pScan->*Left;
            size_t stLeftSize = pLeft->*Size;
            if (stIndex < stLeftSize)
            {
                pScan = pLeft;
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
        T const * pDirty = m_lstItems.dirty();
        T * pScan = m_pRoot;
        while (pScan != pDirty)
        {
            auto ret = N::Compare(pScan, args...);
            if (ret > 0)
            {
                pScan = pScan->*Left;
            }
            else if (ret < 0)
            {
                stRank += pScan->*Left->*Size + 1;
                pScan = pScan->*Right;
            }
            else
            {
                return stRank + pScan->*Left->*Size;
            }
        }

        return static_cast<size_t>(-1);
    }

private:
    void remove(MaintainContext * ctx, MaintainContext * p, T ** ppScan, T * pScan, T * pDirty) noexcept
    {
        m_lstItems.dechain(pScan, pScan);

        T * pRight = pScan->*Right;
        T * pLeft = pScan->*Left;
        if (pRight == pDirty)
        {
            *ppScan = pLeft;
        }
        else if (pLeft == pDirty)
        {
            *ppScan = pRight;
        }
        else if (pRight->*Size >= pLeft->*Size)
        {
            Replace<Right, Left>(p, ppScan, pScan, pDirty);
        }
        else
        {
            Replace<Left, Right>(p, ppScan, pScan, pDirty);
        }

        while (p != ctx)
        {
            --p;
            p->callback();
        }
    }

    template <T * T::* Child, T * T::* Other>
    static void Replace(MaintainContext * p, T ** ppLink, T * pNode, T * pDirty) noexcept
    {
        --(pNode->*Size);

        T * pScan = pNode->*Child;
        T * pOther = pScan->*Other;
        if (pOther != pDirty)
        {
            MaintainContext * ctx = p;
            T ** ppScan = &(pNode->*Child);
            do
            {
                size_t stNewSize = --(pScan->*Size);
                if (stNewSize >= 4 * pOther->*Size)
                {
                    p->m_ppScan = ppScan;
                    ++p;
                }

                ppScan = &(pScan->*Other);
                pScan = pOther;
                pOther = pScan->*Other;
            }
            while (pOther != pDirty);

            *ppScan = pScan->*Child;

            while (p != ctx)
            {
                --p;
                Maintain<Child, Other>(p->m_ppScan, *p->m_ppScan);
            }

            pScan->*Child = pNode->*Child;
        }

        pScan->*Other = pNode->*Other;
        pScan->*Size = pNode->*Size;
        *ppLink = pScan;
    }

    template <T * T::* Child, T * T::* Other>
    static void Maintain(T ** ppScan, T * pScan) noexcept
    {
        T * pChild = pScan->*Child;
        size_t s1 = pChild->*Child->*Size;
        size_t stChildSize = pChild->*Size;
        if (stChildSize <= (3 * s1 + 1))
        {
            *ppScan = Rotate_1<Child, Other>(pScan, pChild, s1);
        }
        else
        {
            *ppScan = Rotate_2<Child, Other>(pScan, pChild, stChildSize);
        }
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_1(T * pOld, T * pNew, size_t stSize) noexcept
    {
        pOld->*Child = pNew->*Other;
        pNew->*Other = pOld;
        size_t s0 = pOld->*Size;
        pNew->*Size = s0;
        pOld->*Size = s0 - stSize - 1;
        return pNew;
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_2(T * pOld, T * pTep, size_t stChildSize) noexcept
    {
        T * pNew = pTep->*Other;
        T * pLrr = pNew->*Other;
        size_t s0 = pOld->*Size;
        size_t s2 = pLrr->*Size;
        pTep->*Other = pNew->*Child;
        pOld->*Child = pLrr;
        pNew->*Child = pTep;
        pNew->*Other = pOld;
        pNew->*Size = s0;
        pOld->*Size = s0 - stChildSize + s2;
        pTep->*Size = stChildSize - s2 - 1;
        return pNew;
    }

private:
    T * m_pRoot;
    DlistCircle<T, Prev, Next> m_lstItems;
};