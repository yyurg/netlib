#pragma once

#include <assert.h>    // assert
#include <type_traits> // std::decay_t, std::declval
#include <utility>     // std::forward

template <typename T, typename N = T, T * T::* Left = &T::m_pLeft, T * T::* Right = &T::m_pRight>
class SplayTree
{
    using result_code_t = std::decay_t<decltype(N::Compare(std::declval<T const *>(), std::declval<T const *>()))>;

public:
    SplayTree(SplayTree const & other) = delete;
    SplayTree & operator=(SplayTree const & other) = delete;

    SplayTree(SplayTree && other) noexcept : m_pRoot(other.m_pRoot)
    {
        other.m_pRoot = nullptr;
    }

    SplayTree & operator=(SplayTree && other) noexcept
    {
        if (this != &other)
        {
            m_pRoot = other.m_pRoot;
            other.m_pRoot = nullptr;
        }
        return *this;
    }

    SplayTree(T * pRoot = nullptr) noexcept : m_pRoot(pRoot)
    {

    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    SplayTree & operator=(T * pRoot) noexcept
    {
        m_pRoot = pRoot;
        return *this;
    }

    T * head() noexcept
    {
        return min();
    }

    T * tail() noexcept
    {
        return max();
    }

    T * min() noexcept
    {
        return splayExtremum<Left, Right>();
    }

    T * max() noexcept
    {
        return splayExtremum<Right, Left>();
    }

    bool empty() const noexcept
    {
        return m_pRoot == nullptr;
    }

    T * root() const noexcept
    {
        return m_pRoot;
    }

    void clear() noexcept
    {
        m_pRoot = nullptr;
    }

    void insert(T * pNode)
    {
        if (m_pRoot == nullptr)
        {
            pNode->*Left = nullptr;
            pNode->*Right = nullptr;
            m_pRoot = pNode;
        }
        else
        {
            insertSplit(pNode, splay(pNode));
        }
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        result_code_t ret;
        if (m_pRoot != nullptr)
        {
            ret = splay(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
            if (ret == 0)
            {
                N::OnConflict(pvCtx, m_pRoot, std::forward<Args>(args)...);
                return m_pRoot;
            }
        }

        T * pNode = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (pNode == nullptr)
        {
            return nullptr;
        }

        if (m_pRoot == nullptr)
        {
            pNode->*Left = nullptr;
            pNode->*Right = nullptr;
            m_pRoot = pNode;
        }
        else
        {
            insertSplit(pNode, ret);
        }

        return pNode;
    }

    void remove(T * pNode)
    {
        if (m_pRoot != nullptr && splay(pNode) == 0 && m_pRoot == pNode)
        {
            pop();
        }
    }

    template <typename... Args>
    T * erase(Args const &... args)
    {
        return m_pRoot == nullptr || splay(args...) != 0 ? nullptr : pop();
    }

    template <typename... Args>
    T * search(Args const &... args)
    {
        return m_pRoot == nullptr || splay(args...) != 0 ? nullptr : m_pRoot;
    }

    template <typename... Args>
    T * greaterEqualBound(Args const &... args)
    {
        if (m_pRoot == nullptr)
        {
            return nullptr;
        }

        if (splay(args...) >= 0)
        {
            return m_pRoot;
        }

        T * pScan = m_pRoot->*Right;
        if (pScan != nullptr)
        {
            while (pScan->*Left != nullptr)
            {
                pScan = pScan->*Left;
            }
        }
        return pScan;
    }

    template <typename... Args>
    T * greaterThanBound(Args const &... args)
    {
        if (m_pRoot == nullptr)
        {
            return nullptr;
        }

        if (splay(args...) > 0)
        {
            return m_pRoot;
        }

        T * pScan = m_pRoot->*Right;
        if (pScan != nullptr)
        {
            while (pScan->*Left != nullptr)
            {
                pScan = pScan->*Left;
            }
        }

        return pScan;
    }

    template <typename... Args>
    T * lessEqualBound(Args const &... args)
    {
        if (m_pRoot == nullptr)
        {
            return nullptr;
        }

        if (splay(args...) <= 0)
        {
            return m_pRoot;
        }

        T * pScan = m_pRoot->*Left;
        if (pScan != nullptr)
        {
            while (pScan->*Right != nullptr)
            {
                pScan = pScan->*Right;
            }
        }

        return pScan;
    }

    template <typename... Args>
    T * lessThanBound(Args const &... args)
    {
        if (m_pRoot == nullptr)
        {
            return nullptr;
        }

        if (splay(args...) < 0)
        {
            return m_pRoot;
        }

        T * pScan = m_pRoot->*Left;
        if (pScan != nullptr)
        {
            while (pScan->*Right != nullptr)
            {
                pScan = pScan->*Right;
            }
        }

        return pScan;
    }

    T * pop() noexcept
    {
        T * pNode = m_pRoot;
        if (pNode->*Left == nullptr)
        {
            m_pRoot = pNode->*Right;
        }
        else 
        {
            T * pRight = pNode->*Right;
            m_pRoot = pNode->*Left;
            if (pRight != nullptr)
            {
                max();
                m_pRoot->*Right = pRight;
            }
        }

        return pNode;
    }

    template <typename... Args>
    result_code_t splay(Args const &... args)
    {
        T * pLeftTree = nullptr;
        T * pRightTree = nullptr;
        T ** ppLeft = &pLeftTree;
        T ** ppRight = &pRightTree;
        T * pRoot = m_pRoot;

        result_code_t ret = N::Compare(pRoot, args...);
        for (;;)
        {
            if (ret > 0)
            {
                T * pChild = pRoot->*Left; 
                if (pChild == nullptr)
                {
                    break;
                }

                ret = N::Compare(pChild, args...);
                if (ret > 0)
                {
                    pRoot->*Left = pChild->*Right;
                    pChild->*Right = pRoot;
                    pRoot = pChild;
                    pChild = pRoot->*Left;
                    if (pChild == nullptr)
                    {
                        break;
                    }
                    ret = N::Compare(pChild, args...);
                }

                *ppRight = pRoot;
                ppRight = &(pRoot->*Left);
                pRoot = pChild;
            }
            else if (ret < 0)
            {
                T * pChild = pRoot->*Right;
                if (pChild == nullptr)
                {
                    break;
                }

                ret = N::Compare(pChild, args...);
                if (ret < 0)
                {
                    pRoot->*Right = pChild->*Left;
                    pChild->*Left = pRoot;
                    pRoot = pChild;
                    pChild = pRoot->*Right;
                    if (pChild == nullptr)
                    {
                        break;
                    }
                    ret = N::Compare(pChild, args...);
                }

                *ppLeft = pRoot;
                ppLeft = &(pRoot->*Right);
                pRoot = pChild;
            }
            else 
            {
                break;
            }
        }

        *ppLeft = pRoot->*Left;
        *ppRight = pRoot->*Right;
        pRoot->*Left = pLeftTree;
        pRoot->*Right = pRightTree;
        m_pRoot = pRoot;

        return ret;
    }

private:
    void insertSplit(T * pNode, result_code_t ret) noexcept
    {
        if (ret > 0)
        {
            pNode->*Left = m_pRoot->*Left;
            pNode->*Right = m_pRoot;
            m_pRoot->*Left = nullptr;
        }
        else
        {
            pNode->*Right = m_pRoot->*Right;
            pNode->*Left = m_pRoot;
            m_pRoot->*Right = nullptr;
        }

        m_pRoot = pNode;
    }

    template <T * T::* Child, T * T::* Other>
    T * splayExtremum() noexcept
    {
        T * pRoot = m_pRoot;
        if (pRoot == nullptr)
        {
            return nullptr;
        }

        T * pOtherTree = nullptr;
        T ** ppOther = &pOtherTree;

        for (;;)
        {
            T * pChild = pRoot->*Child;
            if (pChild == nullptr)
            {
                break;
            }

            pRoot->*Child = pChild->*Other;
            pChild->*Other = pRoot;
            pRoot = pChild;
            pChild = pRoot->*Child;
            if (pChild == nullptr)
            {
                break;
            }

            *ppOther = pRoot;
            ppOther = &(pRoot->*Child);
            pRoot = pChild;
        }

        *ppOther = pRoot->*Other;
        pRoot->*Other = pOtherTree;
        m_pRoot = pRoot;

        return pRoot;
    }

private:
    T * m_pRoot;
};