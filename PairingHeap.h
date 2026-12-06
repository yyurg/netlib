#pragma once

#include <utility>  // std::swap

template <typename T, typename N = T, T * T::* Parent = &T::m_pParent, T * T::* Child = &T::m_pChild, T * T::* Sibling = &T::m_pSibling>
class PairingHeap
{
public:
    PairingHeap(PairingHeap const & other) = delete;
    PairingHeap & operator=(PairingHeap const & other) = delete;

    PairingHeap(PairingHeap && other) noexcept : m_pTop(other.m_pTop)
    {
        other.m_pTop = nullptr;
    }

    PairingHeap & operator=(PairingHeap && other) noexcept
    {
        if (this != &other)
        {
            m_pTop = other.m_pTop;
            other.m_pTop = nullptr;
        }
        return *this;
    }

    PairingHeap(T * pTop = nullptr) noexcept : m_pTop(pTop)
    {

    }

    PairingHeap & operator=(T * pTop) noexcept
    {
        m_pTop = pTop;
        return *this;
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    bool empty() const noexcept
    {
        return m_pTop == nullptr;
    }

    T * top() const noexcept
    {
        return m_pTop;
    }

    void clear() noexcept
    {
        m_pTop = nullptr;
    }

    void push(T * pNode)
    {
        pNode->*Child = nullptr;
        pNode->*Sibling = nullptr;
        SetParent(pNode, nullptr);
        m_pTop = m_pTop == nullptr ? pNode : Meld(m_pTop, pNode);
    }

    T * pop()
    {
        T * pNode = m_pTop;
        m_pTop = Merges(pNode->*Child);
        return pNode;
    }

    T * extract() noexcept
    {
        T * pTop = m_pTop;
        if (pTop == nullptr)
        {
            return nullptr;
        }

        T * pChild = pTop->*Child;
        if (pChild == nullptr)
        {
            m_pTop = nullptr;
            return pTop;
        }

        for (;;)
        {
            T * pGrandChild = pChild->*Child;
            if (pGrandChild == nullptr)
            {
                T * pNext = pChild->*Sibling;
                pTop->*Child = pNext;
                if (pNext != nullptr)
                {
                    SetParent(pNext, pTop);
                }
                pChild->*Sibling = nullptr;
                SetParent(pChild, nullptr);
                return pChild;
            }

            T * pNext = pGrandChild->*Sibling;
            pChild->*Child = pNext;
            if (pNext != nullptr)
            {
                SetParent(pNext, pChild);
            }
            LinkChild(pTop, pGrandChild);
            pChild = pGrandChild;
        }
    }

    void decrease(T * pNode) requires (Parent != nullptr)
    {
        if (pNode == m_pTop)
        {
            return;
        }

        Cut(pNode);
        m_pTop = Meld(m_pTop, pNode);
    }

    void increase(T * pNode) requires (Parent != nullptr)
    {
        T * pChild = pNode->*Child;
        if (pChild == nullptr)
        {
            if (pNode != m_pTop)
            {
                Cut(pNode);
                m_pTop = Meld(m_pTop, pNode);
            }
            return;
        }

        pNode->*Child = nullptr;
        T * pSubTree = Merges(pChild);

        if (pNode == m_pTop)
        {
            m_pTop = Meld(pSubTree, pNode);
        }
        else
        {
            Cut(pNode);
            m_pTop = Meld(m_pTop, pSubTree);
            m_pTop = Meld(m_pTop, pNode);
        }
    }

    void erase(T * pNode) requires (Parent != nullptr)
    {
        if (pNode == m_pTop)
        {
            pop();
            return;
        }

        Cut(pNode);
        T * pSubTree = Merges(pNode->*Child);
        pNode->*Child = nullptr;
        if (pSubTree != nullptr)
        {
            m_pTop = Meld(m_pTop, pSubTree);
        }
    }

    void merge(PairingHeap & other)
    {
        if (this == &other || other.m_pTop == nullptr)
        {
            return;
        }

        T * pNode = other.m_pTop;
        other.m_pTop = nullptr;
        m_pTop = m_pTop == nullptr ? pNode : Meld(m_pTop, pNode);
    }

private:
    static void SetParent(T * pNode, T * pParent) noexcept requires (Parent != nullptr)
    {
        pNode->*Parent = pParent;
    }

    static void SetParent(T *, T *) noexcept requires (Parent == nullptr)
    {

    }

    static void LinkChild(T * pParent, T * pChild) noexcept requires (Parent != nullptr)
    {
        T * pOldChild = pParent->*Child;
        pChild->*Sibling = pOldChild;
        if (pOldChild != nullptr)
        {
            pOldChild->*Parent = pChild;
        }
        pChild->*Parent = pParent;
        pParent->*Child = pChild;
    }

    static void LinkChild(T * pParent, T * pChild) noexcept requires (Parent == nullptr)
    {
        pChild->*Sibling = pParent->*Child;
        pParent->*Child = pChild;
    }

    static void Cut(T * pNode) noexcept requires (Parent != nullptr)
    {
        T * pPrev = pNode->*Parent;
        T * pNext = pNode->*Sibling;

        if (pPrev->*Child == pNode)
        {
            pPrev->*Child = pNext;
        }
        else
        {
            pPrev->*Sibling = pNext;
        }

        if (pNext != nullptr)
        {
            pNext->*Parent = pPrev;
        }

        pNode->*Sibling = nullptr;
        pNode->*Parent = nullptr;
    }

    static T * Meld(T * x, T * y)
    {
        if (N::Greater(x, y))
        {
            std::swap(x, y);
        }

        LinkChild(x, y);
        return x;
    }

    static T * Merges(T * x)
    {
        if (x == nullptr)
        {
            return nullptr;
        }

        T * y = x->*Sibling;
        if (y != nullptr)
        {
            T * c = y->*Sibling;
            T * pResult = Meld(x, y);
            x = c;
            while (x != nullptr)
            {
                y = x->*Sibling;
                if (y == nullptr)
                {
                    pResult = Meld(pResult, x);
                    break;
                }

                c = y->*Sibling;
                pResult = Meld(pResult, Meld(x, y));
                x = c;
            }

            x = pResult;
            x->*Sibling = nullptr;
        }

        SetParent(x, nullptr);
        return x;
    }
/*
    static T * Merges(T * x)
    {
        if (x == nullptr)
        {
            return nullptr;
        }

        T * y = x->*Sibling;
        if (y != nullptr)
        {
            SlistStack<T, Sibling> s;
            do
            {
                T * c = y->*Sibling;
                x = Meld(x, y);
                if (c == nullptr)
                {
                    break;
                }

                s.push(x);
                x = c;
                y = x->*Sibling;
            }
            while (y != nullptr);

            while (!s.empty())
            {
                x = Meld(x, s.pop());
            }

            x->*Sibling = nullptr;
        }

        SetParent(x, nullptr);
        return x;
    }
*/

private:
    T * m_pTop;
};