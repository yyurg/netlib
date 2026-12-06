#pragma once

#include <stddef.h>  // size_t
#include <utility>   // std::forward, std::move

#include "List.h"    // DlistQueue, DlistCircle

template <typename T, typename N = T, size_t T::* Size = &T::m_stTreeSize, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class SizeBalancedTree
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
    SizeBalancedTree(SizeBalancedTree const & other) = delete;
    SizeBalancedTree & operator=(SizeBalancedTree const & other) = delete;

    SizeBalancedTree(SizeBalancedTree && other) noexcept
        : m_stSize(other.m_stSize)
        , m_pRoot(other.m_pRoot)
        , m_lstItems(std::move(other.m_lstItems))
    {
        other.m_stSize = 0;
        other.m_pRoot = nullptr;
    }

    SizeBalancedTree & operator=(SizeBalancedTree && other) noexcept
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

    SizeBalancedTree() noexcept : m_stSize(0), m_pRoot(nullptr)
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
                    if (stNewSize > 2)
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain1<Left, Right>;
                        ++p;
                    }
                }
                else
                {
                    if (stNewSize > (3 * pRight->*Size + 2))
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
                    if (stNewSize > 2)
                    {
                        p->m_ppScan = ppScan;
                        p->m_pfnMaintain = &Maintain1<Right, Left>;
                        ++p;
                    }
                }
                else
                {
                    if (stNewSize > (3 * pLeft->*Size + 2))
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
                        if (stNewSize > 2)
                        {
                            p->m_ppScan = ppScan;
                            p->m_pfnMaintain = &Maintain1<Left, Right>;
                            ++p;
                        }
                    }
                    else
                    {
                        if (stNewSize > (3 * pRight->*Size + 2))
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
                        if (stNewSize > 2)
                        {
                            p->m_ppScan = ppScan;
                            p->m_pfnMaintain = &Maintain1<Right, Left>;
                            ++p;
                        }
                    }
                    else
                    {
                        if (stNewSize > (3 * pLeft->*Size + 2))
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
                if (stNewSize >= 3 * pLeft->*Size)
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
                if (stNewSize >= 3 * pRight->*Size)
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

                if (stNewSize >= 3 * pLeft->*Size)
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

                if (stNewSize >= 3 * pRight->*Size)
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
                if (stNewSize >= 3 * pOther->*Size)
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
        if (pChild->*Child == nullptr)
        {
            *ppScan = Rotate_2<Child, Other>(pScan, pChild, pChild->*Other, 3, 1, 1);
        }
        else
        {
            size_t s0 = pScan->*Size;
            *ppScan = Rotate_1<Child, Other>(pScan, pChild, s0, s0 - 2);
        }
    }

    template <T * T::* Child, T * T::* Other>
    static void Maintain2(T ** ppScan, T * pScan) noexcept
    {
        T * pChild = pScan->*Child;
        T * pGrandChild = pChild->*Other;
        size_t s0 = pScan->*Size;
        size_t s1 = pChild->*Child->*Size;
        size_t s3 = pScan->*Other->*Size;
        T * pTemp = pGrandChild->*Other;
        if (pTemp == nullptr)
        {
            if (s1 > s3)
            {
                *ppScan = Rotate_1<Child, Other>(pScan, pChild, s0, s0 - s1 - 1);
            }
            else
            {
                *ppScan = Rotate_2<Child, Other>(pScan, pChild, pGrandChild, 6, 3, 2);
            }

            return;
        }

        size_t s2 = pTemp->*Size;
        if (s1 > s3 + s2)
        {
            size_t stOtherSize = s0 - s1 - 1;
            T * pNew = Rotate_1<Child, Other>(pScan, pChild, s0, stOtherSize);
            *ppScan = pNew;
            if (stOtherSize > (3 * s3 + 2))
            {
                Maintain2<Child, Other>(&(pNew->*Other), pScan);
            }

            if (stOtherSize > (2 * s1 + 1))
            {
                Maintain2<Other, Child>(ppScan, pNew);
            }

            return;
        }

        size_t stOtherSize = s2 + s3 + 1;
        size_t stChildSize = s0 - stOtherSize - 1;
        T * pNew = Rotate_2<Child, Other>(pScan, pChild, pGrandChild, s0, stChildSize, stOtherSize);
        *ppScan = pNew;
        if (s2 > (2 * s3 + 1))
        {
            Maintain2<Child, Other>(&(pNew->*Other), pScan);
        }
        else if (s3 > (2 * s2 + 1))
        {
            Maintain2<Other, Child>(&(pNew->*Other), pScan);
        }

        if ((3 * s1) >= (2 * stChildSize))
        {
            if (stChildSize != (s1 + 1))
            {
                Maintain2<Child, Other>(&(pNew->*Child), pChild);
            }
            else
            {
                Maintain1<Child, Other>(&(pNew->*Child), pChild);
            }
        }
        else if (stChildSize > (2 * stOtherSize + 1))
        {
            Maintain2<Child, Other>(ppScan, pNew);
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
    static T * Rotate_1(T * pOld, T * pNew, size_t stRootSize, size_t stOtherSize) noexcept
    {
        pOld->*Child = pNew->*Other;
        pNew->*Other = pOld;
        pNew->*Size = stRootSize;
        pOld->*Size = stOtherSize;
        return pNew;
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_2(T * pOld, T * pChild, T * pNew, size_t stRootSize, size_t stChildSize, size_t stOtherSize) noexcept
    {
        pChild->*Other = pNew->*Child;
        pOld->*Child = pNew->*Other;
        pNew->*Child = pChild;
        pNew->*Other = pOld;
        pNew->*Size = stRootSize;
        pOld->*Size = stOtherSize;
        pChild->*Size = stChildSize;
        return pNew;
    }

private:
    size_t m_stSize;
    T * m_pRoot;
    DlistQueue<T, Prev, Next> m_lstItems;
};

template <typename T, typename N = T, size_t T::* Size = &T::m_stTreeSize, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class SizeBalancedTree1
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
    SizeBalancedTree1(SizeBalancedTree1 const & other) = delete;
    SizeBalancedTree1(SizeBalancedTree1 && other) = delete;
    SizeBalancedTree1 & operator=(SizeBalancedTree1 const & other) = delete;
    SizeBalancedTree1 & operator=(SizeBalancedTree1 && other) = delete;

    SizeBalancedTree1() noexcept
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

                if (stNewSize > (3 * pScan->*Right->*Size + 2))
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

                if (stNewSize > (3 * pScan->*Left->*Size + 2))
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

                    if (stNewSize > (3 * pScan->*Right->*Size + 2))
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

                    if (stNewSize > (3 * pScan->*Left->*Size + 2))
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
                if (stNewSize >= 3 * pLeft->*Size)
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
                if (stNewSize >= 3 * pRight->*Size)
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

                if (stNewSize >= 3 * pLeft->*Size)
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

                if (stNewSize >= 3 * pRight->*Size)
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
                if (stNewSize >= 3 * pOther->*Size)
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
        T * pGrandChild = pChild->*Other;
        size_t s0 = pScan->*Size;
        size_t s1 = pChild->*Child->*Size;
        size_t s2 = pGrandChild->*Other->*Size;
        size_t s3 = pScan->*Other->*Size;
        if (s1 > s3 + s2)
        {
            size_t stOtherSize = s0 - s1 - 1;
            T * pNew = Rotate_1<Child, Other>(pScan, pChild, s0, stOtherSize);
            *ppScan = pNew;
            if (stOtherSize > (3 * s3 + 2))
            {
                Maintain<Child, Other>(&(pNew->*Other), pScan);
            }

            if (stOtherSize > (2 * s1 + 1))
            {
                Maintain<Other, Child>(ppScan, pNew);
            }
        }
        else
        {
            size_t stOtherSize = s2 + s3 + 1;
            size_t stChildSize = s0 - stOtherSize - 1;
            T * pNew = Rotate_2<Child, Other>(pScan, pChild, pGrandChild, s0, stChildSize, stOtherSize);
            *ppScan = pNew;
            if (s2 > (2 * s3 + 1))
            {
                Maintain<Child, Other>(&(pNew->*Other), pScan);
            }
            else if (s3 > (2 * s2 + 1))
            {
                Maintain<Other, Child>(&(pNew->*Other), pScan);
            }

            if ((3 * s1) >= (2 * stChildSize))
            {
                Maintain<Child, Other>(&(pNew->*Child), pChild);
            }
            else if (stChildSize > (2 * stOtherSize + 1))
            {
                Maintain<Child, Other>(ppScan, pNew);
            }
        }
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_1(T * pOld, T * pNew, size_t stRootSize, size_t stOtherSize) noexcept
    {
        pOld->*Child = pNew->*Other;
        pNew->*Other = pOld;
        pNew->*Size = stRootSize;
        pOld->*Size = stOtherSize;
        return pNew;
    }

    template <T * T::* Child, T * T::* Other>
    static T * Rotate_2(T * pOld, T * pChild, T * pNew, size_t stRootSize, size_t stChildSize, size_t stOtherSize) noexcept
    {
        pChild->*Other = pNew->*Child;
        pOld->*Child = pNew->*Other;
        pNew->*Child = pChild;
        pNew->*Other = pOld;
        pNew->*Size = stRootSize;
        pOld->*Size = stOtherSize;
        pChild->*Size = stChildSize;
        return pNew;
    }

private:
    T * m_pRoot;
    DlistCircle<T, Prev, Next> m_lstItems;
};