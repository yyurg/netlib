#pragma once

#include <stddef.h>  // size_t
#include <stdint.h>  // int8_t, uintptr_t
#include <utility>   // std::forward

template <typename T, typename N = T, int8_t T::* Balance = &T::m_iTreeBalance, T * T::* Parent = &T::m_pParent, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class AVLTree
{
    static constexpr int8_t BF_LEFT = -1;
    static constexpr int8_t BF_BALANCED =  0;
    static constexpr int8_t BF_RIGHT =  1;

public:
    AVLTree(AVLTree const & other) = delete;
    AVLTree & operator=(AVLTree const & other) = delete;

    AVLTree(AVLTree && other) noexcept : m_stSize(other.m_stSize), m_pRoot(other.m_pRoot)
    {
        other.clear();
    }

    AVLTree & operator=(AVLTree && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_pRoot = other.m_pRoot;
            other.clear();
        }
        return *this;
    }

    AVLTree() noexcept : m_stSize(0), m_pRoot(nullptr)
    {

    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return empty() ? nullptr : min();
    }

    T * tail() const noexcept
    {
        return empty() ? nullptr : max();
    }

    T * min() const noexcept
    {
        return SearchExtremum<Left>(m_pRoot);
    }

    T * max() const noexcept
    {
        return SearchExtremum<Right>(m_pRoot);
    }

    T * forward(T * pScan) const noexcept
    {
        return SearchProximate<Right, Left>(pScan);
    }

    T * backward(T * pScan) const noexcept
    {
        return SearchProximate<Left, Right>(pScan);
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
    }

    void insert(T * pNode)
    {
        T * pParent = nullptr;
        T ** ppLink = &m_pRoot;
        for (T * pScan; (pScan = *ppLink) != nullptr; pParent = pScan)
        {
            ppLink = N::Compare(pScan, pNode) > 0 ? &(pScan->*Left) : &(pScan->*Right);
        }

        insertFixUp(pParent, ppLink, pNode);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        T * pParent = nullptr;
        T ** ppLink = &m_pRoot;
        for (T * pScan; (pScan = *ppLink) != nullptr; pParent = pScan)
        {
            auto ret = N::Compare(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
            if (ret == 0)
            {
                N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                return pScan;
            }

            ppLink = ret > 0 ? &(pScan->*Left) : &(pScan->*Right);
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode != nullptr)
        {
            insertFixUp(pParent, ppLink, pNode);
        }

        return pNode;
    }

    void remove(T * pNode) noexcept
    {
        int8_t i8Dir;
        T * pParent = pNode->*Parent;
        T * pChild = pNode->*Left;
        T * pSubst = pNode->*Right;
        if (pChild == nullptr)
        {
            pChild = pSubst;
        }
        else if (pSubst != nullptr)
        {
            pSubst = SearchExtremum<Left>(pSubst);

            if (pParent != nullptr)
            {
                if (pParent->*Left == pNode)
                {
                    pParent->*Left = pSubst;
                }
                else
                {
                    pParent->*Right = pSubst;
                }
            }
            else
            {
                m_pRoot = pSubst;
            }

            pChild = pSubst->*Right;
            T * pSubstParent = pSubst->*Parent;
            if (pSubstParent == pNode)
            {
                pParent = pSubst;
                i8Dir = BF_LEFT;
            }
            else
            {
                ChangeChild<Left>(pSubstParent, pChild);
                T * pRight = pNode->*Right;
                pSubst->*Right = pRight;
                pRight->*Parent = pSubst;
                pParent = pSubstParent;
                i8Dir = BF_RIGHT;
            }

            pSubst->*Parent = pNode->*Parent;
            pSubst->*Balance = pNode->*Balance;
            T * pLeft = pNode->*Left;
            pSubst->*Left = pLeft;
            pLeft->*Parent = pSubst;
            removeFixUp(pParent, i8Dir);
            --m_stSize;
            return;
        }

        if (pChild != nullptr)
        {
            pChild->*Parent = pParent;
        }

        if (pParent != nullptr)
        {
            if (pParent->*Left == pNode)
            {
                pParent->*Left = pChild;
                i8Dir = BF_RIGHT;
            }
            else
            {
                pParent->*Right = pChild;
                i8Dir = BF_LEFT;
            }
            removeFixUp(pParent, i8Dir);
        }
        else
        {
            m_pRoot = pChild;
        }

        --m_stSize;
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        T * pNode = search(args...);
        if (pNode != nullptr)
        {
            remove(pNode);
        }

        return pNode;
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

private:
    void insertFixUp(T * pParent, T ** ppLink, T * pNode) noexcept
    {
        ++m_stSize;
        *ppLink = pNode;
        pNode->*Parent = pParent;
        pNode->*Left = nullptr;
        pNode->*Right = nullptr;
        pNode->*Balance = BF_BALANCED;

        while (pParent != nullptr)
        {
            int8_t const i8ParentBF = pParent->*Balance;
            if (pParent->*Left == pNode)
            {
                if (i8ParentBF == BF_RIGHT)
                {
                    pParent->*Balance = BF_BALANCED;
                    return;
                }
                if (i8ParentBF == BF_BALANCED)
                {
                    pParent->*Balance = BF_LEFT;
                    pNode = pParent;
                    pParent = pNode->*Parent;
                    continue;
                }

                rebalance<Left, Right, BF_LEFT, BF_RIGHT>(pParent, pNode);
                return;
            }
            else
            {
                if (i8ParentBF == BF_LEFT)
                {
                    pParent->*Balance = BF_BALANCED;
                    return;
                }
                if (i8ParentBF == BF_BALANCED)
                {
                    pParent->*Balance = BF_RIGHT;
                    pNode = pParent;
                    pParent = pNode->*Parent;
                    continue;
                }

                rebalance<Right, Left, BF_RIGHT, BF_LEFT>(pParent, pNode);
                return;
            }
        }
    }

    void removeFixUp(T * pParent, int8_t i8Dir) noexcept
    {
        for (;;)
        {
            int8_t const i8ParentBF = pParent->*Balance;
            if (i8ParentBF == BF_BALANCED)
            {
                pParent->*Balance = i8Dir;
                return;
            }

            T * pGp = pParent->*Parent;
            int8_t iNextDir = (pGp != nullptr) ? (pGp->*Left == pParent ? BF_RIGHT : BF_LEFT) : BF_BALANCED;

            if (i8ParentBF != i8Dir)
            {
                pParent->*Balance = BF_BALANCED;
            }
            else
            {
                bool bHeightDecreased = (i8Dir == BF_LEFT)
                    ? rebalance<Left, Right, BF_LEFT, BF_RIGHT>(pParent, pParent->*Left)
                    : rebalance<Right, Left, BF_RIGHT, BF_LEFT>(pParent, pParent->*Right);

                if (!bHeightDecreased)
                {
                    return;
                }
            }

            if (pGp == nullptr)
            {
                return;
            }
            pParent = pGp;
            i8Dir = iNextDir;
        }
    }

    template <T * T::* Child, T * T::* Other, int8_t Heavy, int8_t Light>
    bool rebalance(T * pParent, T * pChild) noexcept
    {
        int8_t const iChildBF = pChild->*Balance;
        if (iChildBF == Heavy)
        {
            pParent->*Balance = BF_BALANCED;
            pChild->*Balance = BF_BALANCED;
            rotate<Child, Other>(pParent, pChild);
            return true;
        }

        if (iChildBF == BF_BALANCED)
        {
            pParent->*Balance = Heavy;
            pChild->*Balance = Light;
            rotate<Child, Other>(pParent, pChild);
            return false;
        }

        T * pGrandChild = pChild->*Other;
        int8_t const iGcBF = pGrandChild->*Balance;
        if (iGcBF == Heavy)
        {
            pParent->*Balance = Light;
            pChild->*Balance = BF_BALANCED;
        }
        else if (iGcBF == Light)
        {
            pParent->*Balance = BF_BALANCED;
            pChild->*Balance = Heavy;
        }
        else
        {
            pParent->*Balance = BF_BALANCED;
            pChild->*Balance = BF_BALANCED;
        }
        pGrandChild->*Balance = BF_BALANCED;

        rotateDouble<Child, Other>(pParent, pChild, pGrandChild);
        return true;
    }

    template <T * T::* Child, T * T::* Other>
    void rotate(T * pOld, T * pNew) noexcept
    {
        ChangeChild<Child>(pOld, pNew->*Other);
        T * pOldParent = pOld->*Parent;
        pNew->*Parent = pOldParent;
        if (pOldParent != nullptr)
        {
            if (pOldParent->*Left == pOld)
            {
                pOldParent->*Left = pNew;
            }
            else
            {
                pOldParent->*Right = pNew;
            }
        }
        else
        {
            m_pRoot = pNew;
        }

        pNew->*Other = pOld;
        pOld->*Parent = pNew;
    }

    template <T * T::* Child, T * T::* Other>
    void rotateDouble(T * pOld, T * pChild, T * pNew) noexcept
    {
        ChangeChild<Other>(pChild, pNew->*Child);
        ChangeChild<Child>(pOld, pNew->*Other);

        T * pOldParent = pOld->*Parent;
        pNew->*Parent = pOldParent;
        if (pOldParent != nullptr)
        {
            if (pOldParent->*Left == pOld)
            {
                pOldParent->*Left = pNew;
            }
            else
            {
                pOldParent->*Right = pNew;
            }
        }
        else
        {
            m_pRoot = pNew;
        }

        pNew->*Child = pChild;
        pChild->*Parent = pNew;
        pNew->*Other = pOld;
        pOld->*Parent = pNew;
    }

    template <T * T::* Child>
    static T * SearchExtremum(T * pNode) noexcept
    {
        while (pNode->*Child != nullptr)
        {
            pNode = pNode->*Child;
        }

        return pNode;
    }

    template <T * T::* Child, T * T::* Other>
    static T * SearchProximate(T * pNode) noexcept
    {
        if (pNode->*Child != nullptr)
        {
            return SearchExtremum<Other>(pNode->*Child);
        }

        T * pParent = pNode->*Parent;
        while (pParent != nullptr && pNode == pParent->*Child)
        {
            pNode = pParent;
            pParent = pParent->*Parent;
        }

        return pParent;
    }

    template <T * T::* Child>
    static void ChangeChild(T * pNode, T * pChild) noexcept
    {
        pNode->*Child = pChild;
        if (pChild != nullptr)
        {
            pChild->*Parent = pNode;
        }
    }

private:
    size_t m_stSize;
    T * m_pRoot;
};

template <typename T, typename N = T, uintptr_t T::* ParentBalance = &T::m_parentColor, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class AVLTree1
{
    static_assert(alignof(T) >= 4, "T must be at least 4-byte aligned to support 2-bit AVL balance tagging!");

    static constexpr uintptr_t BF_BALANCED = 0x0;
    static constexpr uintptr_t BF_RIGHT = 0x1;
    static constexpr uintptr_t BF_LEFT = 0x2;
    static constexpr uintptr_t BF_MASK = 0x3;
    static constexpr uintptr_t PTR_MASK = ~static_cast<uintptr_t>(0x3);

public:
    AVLTree1(AVLTree1 const & other) = delete;
    AVLTree1 & operator=(AVLTree1 const & other) = delete;

    AVLTree1(AVLTree1 && other) noexcept : m_stSize(other.m_stSize), m_pRoot(other.m_pRoot)
    {
        other.clear();
    }

    AVLTree1 & operator=(AVLTree1 && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_pRoot = other.m_pRoot;
            other.clear();
        }
        return *this;
    }

    AVLTree1() noexcept : m_stSize(0), m_pRoot(nullptr)
    {

    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return empty() ? nullptr : min();
    }

    T * tail() const noexcept
    {
        return empty() ? nullptr : max();
    }

    T * min() const noexcept
    {
        return SearchExtremum<Left>(m_pRoot);
    }

    T * max() const noexcept
    {
        return SearchExtremum<Right>(m_pRoot);
    }

    T * forward(T * pScan) const noexcept
    {
        return SearchProximate<Right, Left>(pScan);
    }

    T * backward(T * pScan) const noexcept
    {
        return SearchProximate<Left, Right>(pScan);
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
    }

    void insert(T * pNode)
    {
        T * pParent = nullptr;
        T ** ppLink = &m_pRoot;
        for (T * pScan; (pScan = *ppLink) != nullptr; pParent = pScan)
        {
            ppLink = N::Compare(pScan, pNode) > 0 ? &(pScan->*Left) : &(pScan->*Right);
        }

        insertFixUp(pParent, ppLink, pNode);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        T * pParent = nullptr;
        T ** ppLink = &m_pRoot;
        for (T * pScan; (pScan = *ppLink) != nullptr; pParent = pScan)
        {
            auto ret = N::Compare(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
            if (ret == 0)
            {
                N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                return pScan;
            }

            ppLink = ret > 0 ? &(pScan->*Left) : &(pScan->*Right);
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode != nullptr)
        {
            insertFixUp(pParent, ppLink, pNode);
        }

        return pNode;
    }

    void remove(T * pNode) noexcept
    {
        uintptr_t uDir;
        uintptr_t const nodePB = pNode->*ParentBalance;
        T * pParent = PB2Ptr(nodePB);
        T * pChild = pNode->*Left;
        T * pSubst = pNode->*Right;
        if (pChild == nullptr)
        {
            pChild = pSubst;
        }
        else if (pSubst != nullptr)
        {
            pSubst = SearchExtremum<Left>(pSubst);

            if (pParent != nullptr)
            {
                if (pParent->*Left == pNode)
                {
                    pParent->*Left = pSubst;
                }
                else
                {
                    pParent->*Right = pSubst;
                }
            }
            else
            {
                m_pRoot = pSubst;
            }

            pChild = pSubst->*Right;
            T * pSubstParent = GetParent(pSubst);
            if (pSubstParent == pNode)
            {
                pParent = pSubst;
                uDir = BF_LEFT;
            }
            else
            {
                ChangeChild<Left>(pSubstParent, pChild);
                T * pRight = pNode->*Right;
                pSubst->*Right = pRight;
                SetParent(pRight, pSubst);
                pParent = pSubstParent;
                uDir = BF_RIGHT;
            }

            pSubst->*ParentBalance = nodePB;
            T * pLeft = pNode->*Left;
            pSubst->*Left = pLeft;
            SetParent(pLeft, pSubst);
            removeFixUp(pParent, uDir);
            --m_stSize;
            return;
        }

        if (pChild != nullptr)
        {
            SetParent(pChild, pParent);
        }

        if (pParent != nullptr)
        {
            if (pParent->*Left == pNode)
            {
                pParent->*Left = pChild;
                uDir = BF_RIGHT;
            }
            else
            {
                pParent->*Right = pChild;
                uDir = BF_LEFT;
            }
            removeFixUp(pParent, uDir);
        }
        else
        {
            m_pRoot = pChild;
        }

        --m_stSize;
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        T * pNode = search(args...);
        if (pNode != nullptr)
        {
            remove(pNode);
        }

        return pNode;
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

private:
    static T * PB2Ptr(uintptr_t pb) noexcept
    {
        return reinterpret_cast<T *>(pb & PTR_MASK);
    }

    static T * GetParent(T const * pNode) noexcept
    {
        return PB2Ptr(pNode->*ParentBalance);
    }

    static void SetParent(T * pNode, T * pParent) noexcept
    {
        pNode->*ParentBalance = (pNode->*ParentBalance & BF_MASK) | reinterpret_cast<uintptr_t>(pParent);
    }

    static void SetParentAndBF(T * pNode, T * pParent, uintptr_t bf) noexcept
    {
        pNode->*ParentBalance = reinterpret_cast<uintptr_t>(pParent) | bf;
    }

    void insertFixUp(T * pParent, T ** ppLink, T * pNode) noexcept
    {
        ++m_stSize;
        *ppLink = pNode;
        SetParentAndBF(pNode, pParent, BF_BALANCED);
        pNode->*Left = nullptr;
        pNode->*Right = nullptr;

        while (pParent != nullptr)
        {
            uintptr_t const parentPB = pParent->*ParentBalance;
            uintptr_t const uParentBF = parentPB & BF_MASK;
            if (pParent->*Left == pNode)
            {
                if (uParentBF == BF_RIGHT)
                {
                    pParent->*ParentBalance = parentPB & PTR_MASK;
                    return;
                }
                if (uParentBF == BF_BALANCED)
                {
                    pParent->*ParentBalance = parentPB | BF_LEFT;
                    pNode = pParent;
                    pParent = reinterpret_cast<T *>(parentPB);
                    continue;
                }

                rebalance<Left, Right, BF_LEFT, BF_RIGHT>(pParent, pNode, PB2Ptr(parentPB));
                return;
            }
            else
            {
                if (uParentBF == BF_LEFT)
                {
                    pParent->*ParentBalance = parentPB & PTR_MASK;
                    return;
                }
                if (uParentBF == BF_BALANCED)
                {
                    pParent->*ParentBalance = parentPB | BF_RIGHT;
                    pNode = pParent;
                    pParent = reinterpret_cast<T *>(parentPB);
                    continue;
                }

                rebalance<Right, Left, BF_RIGHT, BF_LEFT>(pParent, pNode, PB2Ptr(parentPB));
                return;
            }
        }
    }

    void removeFixUp(T * pParent, uintptr_t uDir) noexcept
    {
        for (;;)
        {
            uintptr_t const parentPB = pParent->*ParentBalance;
            uintptr_t const uParentBF = parentPB & BF_MASK;
            if (uParentBF == BF_BALANCED)
            {
                pParent->*ParentBalance = parentPB | uDir;
                return;
            }

            T * pGp = PB2Ptr(parentPB);
            uintptr_t uNextDir = (pGp != nullptr) ? (pGp->*Left == pParent ? BF_RIGHT : BF_LEFT) : BF_BALANCED;

            if (uParentBF != uDir)
            {
                pParent->*ParentBalance = reinterpret_cast<uintptr_t>(pGp);
            }
            else
            {
                bool bHeightDecreased = (uDir == BF_LEFT)
                    ? rebalance<Left, Right, BF_LEFT, BF_RIGHT>(pParent, pParent->*Left, pGp)
                    : rebalance<Right, Left, BF_RIGHT, BF_LEFT>(pParent, pParent->*Right, pGp);

                if (!bHeightDecreased)
                {
                    return;
                }
            }

            if (pGp == nullptr)
            {
                return;
            }
            pParent = pGp;
            uDir = uNextDir;
        }
    }

    template <T * T::* Child, T * T::* Other, uintptr_t Heavy, uintptr_t Light>
    bool rebalance(T * pParent, T * pChild, T * pGp) noexcept
    {
        uintptr_t const uChildBF = pChild->*ParentBalance & BF_MASK;
        if (uChildBF == Heavy)
        {
            rotate<Child, Other>(pParent, pChild, pGp, BF_BALANCED, BF_BALANCED);
            return true;
        }

        if (uChildBF == BF_BALANCED)
        {
            rotate<Child, Other>(pParent, pChild, pGp, Heavy, Light);
            return false;
        }

        T * pGrandChild = pChild->*Other;
        uintptr_t const uGcBF = pGrandChild->*ParentBalance & BF_MASK;
        uintptr_t uNewParentBF = BF_BALANCED;
        uintptr_t uNewChildBF = BF_BALANCED;
        if (uGcBF == Heavy)
        {
            uNewParentBF = Light;
        }
        else if (uGcBF == Light)
        {
            uNewChildBF = Heavy;
        }

        rotateDouble<Child, Other>(pParent, pChild, pGrandChild, pGp, uNewParentBF, uNewChildBF);
        return true;
    }

    template <T * T::* Child, T * T::* Other>
    void rotate(T * pOld, T * pNew, T * pOldParent, uintptr_t oldBF, uintptr_t newBF) noexcept
    {
        ChangeChild<Child>(pOld, pNew->*Other);
        SetParentAndBF(pNew, pOldParent, newBF);
        if (pOldParent != nullptr)
        {
            if (pOldParent->*Left == pOld)
            {
                pOldParent->*Left = pNew;
            }
            else
            {
                pOldParent->*Right = pNew;
            }
        }
        else
        {
            m_pRoot = pNew;
        }

        pNew->*Other = pOld;
        SetParentAndBF(pOld, pNew, oldBF);
    }

    template <T * T::* Child, T * T::* Other>
    void rotateDouble(T * pOld, T * pChild, T * pNew, T * pOldParent, uintptr_t oldBF, uintptr_t childBF) noexcept
    {
        ChangeChild<Other>(pChild, pNew->*Child);
        ChangeChild<Child>(pOld, pNew->*Other);

        SetParentAndBF(pNew, pOldParent, BF_BALANCED);
        if (pOldParent != nullptr)
        {
            if (pOldParent->*Left == pOld)
            {
                pOldParent->*Left = pNew;
            }
            else
            {
                pOldParent->*Right = pNew;
            }
        }
        else
        {
            m_pRoot = pNew;
        }

        pNew->*Child = pChild;
        SetParentAndBF(pChild, pNew, childBF);
        pNew->*Other = pOld;
        SetParentAndBF(pOld, pNew, oldBF);
    }

    template <T * T::* Child>
    static T * SearchExtremum(T * pNode) noexcept
    {
        while (pNode->*Child != nullptr)
        {
            pNode = pNode->*Child;
        }

        return pNode;
    }

    template <T * T::* Child, T * T::* Other>
    static T * SearchProximate(T * pNode) noexcept
    {
        if (pNode->*Child != nullptr)
        {
            return SearchExtremum<Other>(pNode->*Child);
        }

        T * pParent = GetParent(pNode);
        while (pParent != nullptr && pNode == pParent->*Child)
        {
            pNode = pParent;
            pParent = GetParent(pParent);
        }

        return pParent;
    }

    template <T * T::* Child>
    static void ChangeChild(T * pNode, T * pChild) noexcept
    {
        pNode->*Child = pChild;
        if (pChild != nullptr)
        {
            SetParent(pChild, pNode);
        }
    }

private:
    size_t m_stSize;
    T * m_pRoot;
};