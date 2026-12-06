#pragma once

#include <stddef.h>  // size_t
#include <stdint.h>  // uintptr_t
#include <utility>   // std::forward

template <typename T, typename N = T, bool T::* Color = &T::m_bTreeColor, T * T::* Parent = &T::m_pParent, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class RedBlackTree
{
    static constexpr bool COLOR_RED = false;
    static constexpr bool COLOR_BLACK = true;

public:
    RedBlackTree(RedBlackTree const & other) = delete;
    RedBlackTree & operator=(RedBlackTree const & other) = delete;

    RedBlackTree(RedBlackTree && other) noexcept : m_stSize(other.m_stSize), m_pRoot(other.m_pRoot)
    {
        other.clear();
    }

    RedBlackTree & operator=(RedBlackTree && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_pRoot = other.m_pRoot;
            other.clear();
        }
        return *this;
    }

    RedBlackTree() noexcept : m_stSize(0), m_pRoot(nullptr)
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
        bool black;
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
            black = pSubst->*Color;
            if (pSubstParent == pNode)
            {
                pParent = pSubst;
            }
            else
            {
                ChangeChild<Left>(pSubstParent, pChild);
                T * pRight = pNode->*Right;
                pSubst->*Right = pRight;
                pRight->*Parent = pSubst;
                pParent = pSubstParent;
            }

            pSubst->*Parent = pNode->*Parent;
            pSubst->*Color = pNode->*Color;
            T * pLeft = pNode->*Left;
            pSubst->*Left = pLeft;
            pLeft->*Parent = pSubst;
            goto label_remove_fixup;
        }

        black = pNode->*Color;
        if (pChild != nullptr)
        {
            pChild->*Parent = pParent;
        }

        if (pParent != nullptr)
        {
            if (pParent->*Left == pNode)
            {
                pParent->*Left = pChild;
            }
            else
            {
                pParent->*Right = pChild;
            }
        }
        else
        {
            m_pRoot = pChild;
        }

label_remove_fixup:
        if (black)
        {
            removeFixUp(pChild, pParent);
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
    static bool IsNullOrBlack(T const * pNode) noexcept
    {
        return pNode == nullptr || pNode->*Color == COLOR_BLACK;
    }

    void insertFixUp(T * pParent, T ** ppLink, T * pNode) noexcept
    {
        ++m_stSize;
        *ppLink = pNode;
        pNode->*Parent = pParent;
        pNode->*Left = nullptr;
        pNode->*Right = nullptr;

        if (pParent == nullptr)
        {
            pNode->*Color = COLOR_BLACK;
            return;
        }

        pNode->*Color = COLOR_RED;
        while (pParent->*Color == COLOR_RED)
        {
            T * pGp = pParent->*Parent;
            if (pGp->*Left == pParent)
            {
                T * pUncle = pGp->*Right;
                if (pUncle != nullptr && pUncle->*Color == COLOR_RED)
                {
                    pUncle->*Color = COLOR_BLACK;
                    pParent->*Color = COLOR_BLACK;
                    pNode = pGp;
                    pParent = pGp->*Parent;
                    if (pParent != nullptr)
                    {
                        pGp->*Color = COLOR_RED;
                        continue;
                    }
                    return;
                }

                pGp->*Color = COLOR_RED;
                if (pParent->*Right == pNode)
                {
                    pNode->*Color = COLOR_BLACK;
                    rotateDouble<Left, Right>(pGp, pParent, pNode);
                }
                else
                {
                    pParent->*Color = COLOR_BLACK;
                    rotate<Left, Right>(pGp, pParent);
                }
                return;
            }
            else
            {
                T * pUncle = pGp->*Left;
                if (pUncle != nullptr && pUncle->*Color == COLOR_RED)
                {
                    pUncle->*Color = COLOR_BLACK;
                    pParent->*Color = COLOR_BLACK;
                    pNode = pGp;
                    pParent = pGp->*Parent;
                    if (pParent != nullptr)
                    {
                        pGp->*Color = COLOR_RED;
                        continue;
                    }
                    return;
                }

                pGp->*Color = COLOR_RED;
                if (pParent->*Left == pNode)
                {
                    pNode->*Color = COLOR_BLACK;
                    rotateDouble<Right, Left>(pGp, pParent, pNode);
                }
                else
                {
                    pParent->*Color = COLOR_BLACK;
                    rotate<Right, Left>(pGp, pParent);
                }
                return;
            }
        }
    }

    void removeFixUp(T * pNode, T * pParent) noexcept
    {
        if (pNode != nullptr)
        {
            pNode->*Color = COLOR_BLACK;
            return;
        }

        while (pParent != nullptr)
        {
            if (pParent->*Left == pNode)
            {
                T * pSibling = pParent->*Right;
                if (pSibling->*Color == COLOR_RED)
                {
                    pSibling->*Color = COLOR_BLACK;
                    pParent->*Color = COLOR_RED;
                    pSibling = rotateFetchInner<Right, Left>(pParent, pSibling);
                }

                T * pSiblingRight = pSibling->*Right;
                if (IsNullOrBlack(pSiblingRight))
                {
                    T * pSiblingLeft = pSibling->*Left;
                    if (IsNullOrBlack(pSiblingLeft))
                    {
                        pSibling->*Color = COLOR_RED;
                        if (pParent->*Color == COLOR_RED)
                        {
                            pParent->*Color = COLOR_BLACK;
                            return;
                        }
                        pNode = pParent;
                        pParent = pNode->*Parent;
                        continue;
                    }

                    pSiblingLeft->*Color = pParent->*Color;
                    pParent->*Color = COLOR_BLACK;
                    rotateDouble<Right, Left>(pParent, pSibling, pSiblingLeft);
                    return;
                }

                pSibling->*Color = pParent->*Color;
                pParent->*Color = COLOR_BLACK;
                pSiblingRight->*Color = COLOR_BLACK;
                rotate<Right, Left>(pParent, pSibling);
                return;
            }
            else
            {
                T * pSibling = pParent->*Left;
                if (pSibling->*Color == COLOR_RED)
                {
                    pSibling->*Color = COLOR_BLACK;
                    pParent->*Color = COLOR_RED;
                    pSibling = rotateFetchInner<Left, Right>(pParent, pSibling);
                }

                T * pSiblingLeft = pSibling->*Left;
                if (IsNullOrBlack(pSiblingLeft))
                {
                    T * pSiblingRight = pSibling->*Right;
                    if (IsNullOrBlack(pSiblingRight))
                    {
                        pSibling->*Color = COLOR_RED;
                        if (pParent->*Color == COLOR_RED)
                        {
                            pParent->*Color = COLOR_BLACK;
                            return;
                        }
                        pNode = pParent;
                        pParent = pNode->*Parent;
                        continue;
                    }

                    pSiblingRight->*Color = pParent->*Color;
                    pParent->*Color = COLOR_BLACK;
                    rotateDouble<Left, Right>(pParent, pSibling, pSiblingRight);
                    return;
                }

                pSibling->*Color = pParent->*Color;
                pParent->*Color = COLOR_BLACK;
                pSiblingLeft->*Color = COLOR_BLACK;
                rotate<Left, Right>(pParent, pSibling);
                return;
            }
        }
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
    T * rotateFetchInner(T * pOld, T * pNew) noexcept
    {
        T * pInner = pNew->*Other;
        pOld->*Child = pInner;
        pInner->*Parent = pOld;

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
        return pInner;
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

template <typename T, typename N = T, uintptr_t T::* ParentColor = &T::m_parentColor, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class RedBlackTree1
{
    static_assert(alignof(T) >= 2, "T must be at least 2-byte aligned to support pointer tagging!");

    static constexpr uintptr_t COLOR_RED = 0x0;
    static constexpr uintptr_t COLOR_BLACK = 0x1;
    static constexpr uintptr_t COLOR_MASK = 0x1;
    static constexpr uintptr_t PTR_MASK = ~static_cast<uintptr_t>(0x1);

public:
    RedBlackTree1(RedBlackTree1 const & other) = delete;
    RedBlackTree1 & operator=(RedBlackTree1 const & other) = delete;

    RedBlackTree1(RedBlackTree1 && other) noexcept : m_stSize(other.m_stSize), m_pRoot(other.m_pRoot)
    {
        other.clear();
    }

    RedBlackTree1 & operator=(RedBlackTree1 && other) noexcept
    {
        if (this != &other)
        {
            m_stSize = other.m_stSize;
            m_pRoot = other.m_pRoot;
            other.clear();
        }
        return *this;
    }

    RedBlackTree1() noexcept : m_stSize(0), m_pRoot(nullptr)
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
        uintptr_t const nodePC = pNode->*ParentColor;
        T * pParent = PC2Ptr(nodePC);
        uintptr_t black = nodePC & COLOR_MASK;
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
            uintptr_t const substPC = pSubst->*ParentColor;
            pParent = PC2Ptr(substPC);
            black = substPC & COLOR_MASK;
            if (pParent == pNode)
            {
                pParent = pSubst;
            }
            else
            {
                ChangeChild<Left>(pParent, pChild);
                T * pRight = pNode->*Right;
                pSubst->*Right = pRight;
                SetParent(pRight, pSubst);
            }

            pSubst->*ParentColor = nodePC;
            T * pLeft = pNode->*Left;
            pSubst->*Left = pLeft;
            SetParent(pLeft, pSubst);
            goto label_remove_fixup;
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
            }
            else
            {
                pParent->*Right = pChild;
            }
        }
        else
        {
            m_pRoot = pChild;
        }

label_remove_fixup:
        if (black)
        {
            removeFixUp(pChild, pParent);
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
    static T * PC2Ptr(uintptr_t pc) noexcept
    {
        return reinterpret_cast<T *>(pc & PTR_MASK);
    }

    static T * GetParent(T const * pNode) noexcept
    {
        return PC2Ptr(pNode->*ParentColor);
    }

    static void SetParent(T * pNode, T * pParent) noexcept
    {
        pNode->*ParentColor = (pNode->*ParentColor & COLOR_MASK) | reinterpret_cast<uintptr_t>(pParent);
    }

    static void SetParentAndColor(T * pNode, T * pParent, uintptr_t color) noexcept
    {
        pNode->*ParentColor = reinterpret_cast<uintptr_t>(pParent) | color;
    }

    static bool IsNullOrBlack(T const * pNode) noexcept
    {
        return pNode == nullptr || (pNode->*ParentColor & COLOR_MASK) == COLOR_BLACK;
    }

    static bool IsRed(T const * pNode) noexcept
    {
        return (pNode->*ParentColor & COLOR_MASK) == COLOR_RED;
    }

    static void SetBlack(T * pNode) noexcept
    {
        pNode->*ParentColor |= COLOR_BLACK;
    }

    void insertFixUp(T * pParent, T ** ppLink, T * pNode) noexcept
    {
        ++m_stSize;
        *ppLink = pNode;
        pNode->*Left = nullptr;
        pNode->*Right = nullptr;

        if (pParent == nullptr)
        {
            pNode->*ParentColor = COLOR_BLACK;
            return;
        }

        SetParentAndColor(pNode, pParent, COLOR_RED);
        for (;;)
        {
            uintptr_t const parentPC = pParent->*ParentColor;
            if ((parentPC & COLOR_MASK) == COLOR_BLACK)
            {
                return;
            }

            T * pGp = reinterpret_cast<T *>(parentPC);
            uintptr_t const gpPC = pGp->*ParentColor;
            T * pGgp = PC2Ptr(gpPC);

            if (pGp->*Left == pParent)
            {
                T * pUncle = pGp->*Right;
                if (pUncle != nullptr && IsRed(pUncle))
                {
                    SetBlack(pUncle);
                    pParent->*ParentColor = parentPC | COLOR_BLACK;
                    if (pGgp == nullptr)
                    {
                        return;
                    }
                    pGp->*ParentColor = reinterpret_cast<uintptr_t>(pGgp);
                    pNode = pGp;
                    pParent = pGgp;
                    continue;
                }

                if (pParent->*Right == pNode)
                {
                    rotateDoubleAndRecolor<Left, Right>(pGp, pParent, pNode, pGgp, COLOR_RED, COLOR_BLACK);
                }
                else
                {
                    rotateKnownParentAndRecolor<Left, Right>(pGp, pParent, pGgp, COLOR_RED, COLOR_BLACK);
                }
                return;
            }
            else
            {
                T * pUncle = pGp->*Left;
                if (pUncle != nullptr && IsRed(pUncle))
                {
                    SetBlack(pUncle);
                    pParent->*ParentColor = parentPC | COLOR_BLACK;
                    if (pGgp == nullptr)
                    {
                        return;
                    }
                    pGp->*ParentColor = reinterpret_cast<uintptr_t>(pGgp);
                    pNode = pGp;
                    pParent = pGgp;
                    continue;
                }

                if (pParent->*Left == pNode)
                {
                    rotateDoubleAndRecolor<Right, Left>(pGp, pParent, pNode, pGgp, COLOR_RED, COLOR_BLACK);
                }
                else
                {
                    rotateKnownParentAndRecolor<Right, Left>(pGp, pParent, pGgp, COLOR_RED, COLOR_BLACK);
                }
                return;
            }
        }
    }

    void removeFixUp(T * pNode, T * pParent) noexcept
    {
        if (pNode != nullptr)
        {
            SetBlack(pNode);
            return;
        }

        while (pParent != nullptr)
        {
            if (pParent->*Left == pNode)
            {
                T * pSibling = pParent->*Right;
                if (IsRed(pSibling))
                {
                    pSibling = rotateFetchInnerAndRecolor<Right, Left>(pParent, pSibling);
                }

                T * pSiblingRight = pSibling->*Right;
                if (IsNullOrBlack(pSiblingRight))
                {
                    T * pSiblingLeft = pSibling->*Left;
                    if (IsNullOrBlack(pSiblingLeft))
                    {
                        pSibling->*ParentColor &= PTR_MASK;
                        uintptr_t const parentPC = pParent->*ParentColor;
                        if ((parentPC & COLOR_MASK) == COLOR_RED)
                        {
                            pParent->*ParentColor = parentPC | COLOR_BLACK;
                            return;
                        }
                        pNode = pParent;
                        pParent = PC2Ptr(parentPC);
                        continue;
                    }

                    uintptr_t const parentPC = pParent->*ParentColor;
                    rotateDoubleAndRecolor<Right, Left>(pParent, pSibling, pSiblingLeft, PC2Ptr(parentPC), COLOR_BLACK, parentPC & COLOR_MASK);
                    return;
                }

                SetBlack(pSiblingRight);
                rotateInherit<Right, Left>(pParent, pSibling, COLOR_BLACK);
                return;
            }
            else
            {
                T * pSibling = pParent->*Left;
                if (IsRed(pSibling))
                {
                    pSibling = rotateFetchInnerAndRecolor<Left, Right>(pParent, pSibling);
                }

                T * pSiblingLeft = pSibling->*Left;
                if (IsNullOrBlack(pSiblingLeft))
                {
                    T * pSiblingRight = pSibling->*Right;
                    if (IsNullOrBlack(pSiblingRight))
                    {
                        pSibling->*ParentColor &= PTR_MASK;
                        uintptr_t const parentPC = pParent->*ParentColor;
                        if ((parentPC & COLOR_MASK) == COLOR_RED)
                        {
                            pParent->*ParentColor = parentPC | COLOR_BLACK;
                            return;
                        }
                        pNode = pParent;
                        pParent = PC2Ptr(parentPC);
                        continue;
                    }

                    uintptr_t const parentPC = pParent->*ParentColor;
                    rotateDoubleAndRecolor<Left, Right>(pParent, pSibling, pSiblingRight, PC2Ptr(parentPC), COLOR_BLACK, parentPC & COLOR_MASK);
                    return;
                }

                SetBlack(pSiblingLeft);
                rotateInherit<Left, Right>(pParent, pSibling, COLOR_BLACK);
                return;
            }
        }
    }

    template <T * T::* Child, T * T::* Other>
    void rotateKnownParentAndRecolor(T * pOld, T * pNew, T * pOldParent, uintptr_t oldColor, uintptr_t newColor) noexcept
    {
        ChangeChild<Child>(pOld, pNew->*Other);
        SetParentAndColor(pNew, pOldParent, newColor);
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
        SetParentAndColor(pOld, pNew, oldColor);
    }

    template <T * T::* Child, T * T::* Other>
    T * rotateFetchInnerAndRecolor(T * pOld, T * pNew) noexcept
    {
        T * pInner = pNew->*Other;
        pOld->*Child = pInner;
        SetParent(pInner, pOld);

        T * pOldParent = GetParent(pOld);
        SetParentAndColor(pNew, pOldParent, COLOR_BLACK);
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
        SetParentAndColor(pOld, pNew, COLOR_RED);
        return pInner;
    }

    template <T * T::* Child, T * T::* Other>
    void rotateDoubleAndRecolor(T * pOld, T * pChild, T * pNew, T * pOldParent, uintptr_t oldColor, uintptr_t newColor) noexcept
    {
        ChangeChild<Other>(pChild, pNew->*Child);
        ChangeChild<Child>(pOld, pNew->*Other);

        SetParentAndColor(pNew, pOldParent, newColor);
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
        SetParent(pChild, pNew);
        pNew->*Other = pOld;
        SetParentAndColor(pOld, pNew, oldColor);
    }

    template <T * T::* Child, T * T::* Other>
    void rotateInherit(T * pOld, T * pNew, uintptr_t oldNewColor) noexcept
    {
        ChangeChild<Child>(pOld, pNew->*Other);
        uintptr_t const oldPC = pOld->*ParentColor;
        pNew->*ParentColor = oldPC;
        T * pOldParent = PC2Ptr(oldPC);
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
        SetParentAndColor(pOld, pNew, oldNewColor);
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