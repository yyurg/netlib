#pragma once 

struct DlistNode
{
    DlistNode * m_pPrev;
    DlistNode * m_pNext;
};

template <typename T, T * T::* Next = &T::m_pNext>
class SlistStack
{
public: 
    SlistStack(SlistStack const & other) = delete;
    SlistStack & operator=(SlistStack const & other) = delete;

    SlistStack(SlistStack && other) noexcept : m_pHead(other.m_pHead)
    {
        other.m_pHead = nullptr;
    }

    SlistStack & operator=(SlistStack && other) noexcept
    {
        if (this != &other)
        {
            m_pHead = other.m_pHead;
            other.m_pHead = nullptr;
        }
        return *this;
    }

    SlistStack(T * pList = nullptr) noexcept : m_pHead(pList)
    {

    }

    SlistStack & operator=(T * pList) noexcept
    {
        m_pHead = pList;
        return *this;
    }

    constexpr T const * dirty() const
    {
        return nullptr;
    }

    T * head() const 
    {
        return m_pHead;
    }

    T * forward(T * pScan) const
    {
        return pScan->*Next;
    }

    bool empty() const
    {
        return m_pHead == nullptr;
    }

    void clear() 
    {
        m_pHead = nullptr;
    }

    void push(T * pNode)
    {
        push(pNode, pNode);
    }

    void push(T * pHead, T * pTail)
    {
        pTail->*Next = m_pHead;
        m_pHead = pHead;
    }

    T * pop() 
    {
        T * pNode = m_pHead;
        m_pHead = pNode->*Next;
        return pNode;
    }

    void reverse()
    {
        T * pList = nullptr;
        T * pScan = m_pHead;
        while (pScan != nullptr)
        {
            T * pNext = pScan->*Next;
            pScan->*Next = pList;
            pList = pScan;
            pScan = pNext;
        }

        m_pHead = pList;
    }

private: 
    T * m_pHead;
};

template <typename T, T ** T::* Prev = &T::m_ppPrev, T * T::* Next = &T::m_pNext>
class HlistStack
{
public: 
    HlistStack(HlistStack const & other) = delete;
    HlistStack & operator=(HlistStack const & other) = delete;

    HlistStack(HlistStack && other) noexcept : m_pHead(other.m_pHead)
    {
        if (m_pHead != nullptr)
        {
            m_pHead->*Prev = &m_pHead;
        }
        other.m_pHead = nullptr;
    }

    HlistStack & operator=(HlistStack && other) noexcept
    {
        if (this != &other)
        {
            m_pHead = other.m_pHead;
            if (m_pHead != nullptr)
            {
                m_pHead->*Prev = &m_pHead;
            }
            other.m_pHead = nullptr;
        }
        return *this;
    }

    HlistStack(T * pList = nullptr) noexcept : m_pHead(pList)
    {
        if (m_pHead != nullptr)
        {
            m_pHead->*Prev = &m_pHead;
        }
    }

    HlistStack & operator=(T * pList) noexcept
    {
        m_pHead = pList;
        if (m_pHead != nullptr)
        {
            m_pHead->*Prev = &m_pHead;
        }
        return *this;
    }

    constexpr T const * dirty() const
    {
        return nullptr;
    }

    T * head() const 
    {
        return m_pHead;
    }

    T * forward(T * pScan) const
    {
        return pScan->*Next;
    }

    bool empty() const
    {
        return m_pHead == nullptr;
    }

    void clear() 
    {
        m_pHead = nullptr;
    }

    void push(T * pNode)
    {
        push(pNode, pNode);
    }

    void chainBefore(T * pNext, T * pNode)
    {
        chainBefore(pNext, pNode, pNode);
    }

    void chainBehind(T * pPrev, T * pNode)
    {
        chainBehind(pPrev, pNode, pNode);
    }

    void dechain(T * pNode)
    {
        dechain(pNode, pNode);
    }

    void push(T * pHead, T * pTail)
    {
        T * pFirst = m_pHead;
        pTail->*Next = pFirst;
        if (pFirst != nullptr)
        {
            pFirst->*Prev = &(pTail->*Next);
        }

        m_pHead = pHead;
        pHead->*Prev = &m_pHead;
    }

    T * pop() 
    {
        T * pNode = m_pHead;
        T * pNext = pNode->*Next;
        m_pHead = pNext;
        if (pNext != nullptr)
        {
            pNext->*Prev = &m_pHead;
        }
        return pNode;
    }

    void chainBefore(T * pNext, T * pHead, T * pTail)
    {
        ChainBefore(pNext, pHead, pTail);
    }

    void chainBehind(T * pPrev, T * pHead, T * pTail)
    {
        ChainBehind(pPrev, pHead, pTail);
    }

    void dechain(T * pHead, T * pTail)
    {
        Dechain(pHead, pTail);
    }

    static T * Forward(T * pScan)
    {
        return pScan->*Next;
    }

    static void ChainBefore(T * pNext, T * pNode)
    {
        ChainBefore(pNext, pNode, pNode);
    }

    static void ChainBehind(T * pPrev, T * pNode)
    {
        ChainBehind(pPrev, pNode, pNode);
    }

    static void Dechain(T * pNode)
    {
        Dechain(pNode, pNode);
    }

    static void ChainBefore(T * pNext, T * pHead, T * pTail)
    {
        T ** ppPrev = pNext->*Prev;
        *ppPrev = pHead;
        pHead->*Prev = ppPrev;
        pTail->*Next = pNext;
        pNext->*Prev = &(pTail->*Next);
    }

    static void ChainBehind(T * pPrev, T * pHead, T * pTail)
    {
        T * pNext = pPrev->*Next;
        pPrev->*Next = pHead;
        pHead->*Prev = &(pPrev->*Next);
        pTail->*Next = pNext;
        if (pNext != nullptr)
        {
            pNext->*Prev = &(pTail->*Next);
        }
    }

    static void Dechain(T * pHead, T * pTail)
    {
        T * pNext = pTail->*Next;
        T ** ppPrev = pHead->*Prev;
        *ppPrev = pNext;
        if (pNext != nullptr)
        {
            pNext->*Prev = ppPrev;
        }
    }

private: 
    T * m_pHead;
};

template <typename T, T * T::* Next = &T::m_pNext>
class SlistQueue
{
public:
    SlistQueue(SlistQueue const & other) = delete;
    SlistQueue & operator=(SlistQueue const & other) = delete;

    SlistQueue(SlistQueue && other) noexcept : m_pHead(other.m_pHead), m_pTail(other.m_pTail)
    {
        other.clear();
    }

    SlistQueue & operator=(SlistQueue && other) noexcept
    {
        if (this != &other)
        {
            m_pHead = other.m_pHead;
            m_pTail = other.m_pTail;
            other.clear();
        }
        return *this;
    }

    SlistQueue() noexcept : m_pHead(nullptr), m_pTail(nullptr) 
    {

    }

    SlistQueue(T * pHead, T * pTail) noexcept : m_pHead(pHead), m_pTail(pTail)
    {

    }

    constexpr T const * dirty() const
    {
        return nullptr;
    }

    T * head() const 
    {
        return m_pHead;
    }

    T * tail() const 
    {
        return m_pTail;
    }

    T * forward(T * pScan) const
    {
        return pScan->*Next;
    }

    bool empty() const
    {
        return m_pHead == nullptr;
    }

    void clear() 
    {
        m_pTail = m_pHead = nullptr;
    }

    void pushHead(T * pNode)
    {
        pushHead(pNode, pNode);
    }

    void pushTail(T * pNode)
    {
        pushTail(pNode, pNode);
    }

    void pushHead(T * pHead, T * pTail)
    {
        pTail->*Next = m_pHead;
        if (m_pTail == nullptr)
        {
            m_pTail = pTail;
        }

        m_pHead = pHead;
    }

    void pushTail(T * pHead, T * pTail)
    {
        pTail->*Next = nullptr;
        if (m_pTail == nullptr)
        {
            m_pHead = pHead;
        }
        else
        {
            m_pTail->*Next = pHead;
        }

        m_pTail = pTail;
    }

    T * popHead()
    {
        T * pNode = m_pHead;
        T * pNext = pNode->*Next;
        m_pHead = pNext;
        if (pNext == nullptr)
        {
            m_pTail = nullptr;
        }

        return pNode;
    }

private:
    T * m_pHead;
    T * m_pTail;
};

template <typename T, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext>
class DlistQueue
{
public: 
    DlistQueue(DlistQueue const & other) = delete;
    DlistQueue & operator=(DlistQueue const & other) = delete;

    DlistQueue(DlistQueue && other) noexcept : m_pHead(other.m_pHead), m_pTail(other.m_pTail)
    {
        other.clear();
    }

    DlistQueue & operator=(DlistQueue && other) noexcept
    {
        if (this != &other)
        {
            m_pHead = other.m_pHead;
            m_pTail = other.m_pTail;
            other.clear();
        }
        return *this;
    }

    DlistQueue() noexcept : m_pHead(nullptr), m_pTail(nullptr) 
    {

    }

    DlistQueue(T * pHead, T * pTail) noexcept : m_pHead(pHead), m_pTail(pTail)
    {

    }

    constexpr T const * dirty() const
    {
        return nullptr;
    }

    T * head() const
    {
        return m_pHead;
    }

    T * tail() const
    {
        return m_pTail;
    }

    T * forward(T * pScan) const 
    {
        return pScan->*Next;
    }

    T * backward(T * pScan) const 
    {
        return pScan->*Prev;
    }

    bool empty() const
    {
        return m_pHead == nullptr;
    }

    void clear()
    {
        m_pHead = m_pTail = nullptr;
    }

    void pushHead(T * pNode)
    {
        pushHead(pNode, pNode);
    }

    void pushTail(T * pNode)
    {
        pushTail(pNode, pNode);
    }

    void chainBefore(T * pNext, T * pNode)
    {
        chainBefore(pNext, pNode, pNode);
    }

    void chainBehind(T * pPrev, T * pNode)
    {
        chainBehind(pPrev, pNode, pNode);
    }

    void dechain(T * pNode)
    {
        dechain(pNode, pNode);
    }

    void pushHead(T * pHead, T * pTail)
    {
        T * pFirst = m_pHead;
        pTail->*Next = pFirst;
        if (pFirst == nullptr)
        {
            m_pTail = pTail;
        }
        else 
        {
            pFirst->*Prev = pTail;
        }

        pHead->*Prev = nullptr;
        m_pHead = pHead;
    }

    void pushTail(T * pHead, T * pTail)
    {
        T * pLast = m_pTail;
        pHead->*Prev = pLast;
        if (pLast == nullptr)
        {
            m_pHead = pHead;
        }
        else
        {
            pLast->*Next = pHead;
        }

        pTail->*Next = nullptr;
        m_pTail = pTail;
    }

    T * popHead() 
    {
        T * pNode = m_pHead;
        T * pNext = pNode->*Next;
        m_pHead = pNext;
        if (pNext == nullptr)
        {
            m_pTail = nullptr;
        }
        else
        {
            pNext->*Prev = nullptr;
        }

        return pNode;
    }

    T * popTail() 
    {
        T * pNode = m_pTail;
        T * pPrev = pNode->*Prev;
        m_pTail = pPrev;
        if (pPrev == nullptr)
        {
            m_pHead = nullptr;
        }
        else
        {
            pPrev->*Next = nullptr;
        }

        return pNode;
    }

    void chainBefore(T * pNext, T * pHead, T * pTail)
    {
        T * pPrev = pNext->*Prev;
        pHead->*Prev = pPrev;
        pTail->*Next = pNext;
        pNext->*Prev = pTail;
        if (pPrev == nullptr)
        {
            m_pHead = pHead;
        }
        else
        {
            pPrev->*Next = pHead;
        }
    }

    void chainBehind(T * pPrev, T * pHead, T * pTail)
    {
        T * pNext = pPrev->*Next;
        pTail->*Next = pNext;
        pHead->*Prev = pPrev;
        pPrev->*Next = pHead;
        if (pNext == nullptr)
        {
            m_pTail = pTail;
        }
        else
        {
            pNext->*Prev = pTail;
        }
    }

    void dechain(T * pHead, T * pTail)
    {
        T * pPrev = pHead->*Prev;
        T * pNext = pTail->*Next;
        if (pPrev != nullptr)
        {
            pPrev->*Next = pNext;
        }
        else 
        {
            m_pHead = pNext;
        }

        if (pNext != nullptr)
        {
            pNext->*Prev = pPrev;
        }
        else 
        {
            m_pTail = pPrev;
        }
    }

private: 
    T * m_pHead;
    T * m_pTail;
};

template <typename T, T * T::* Prev = &T::m_pPrev, T * T::* Next = &T::m_pNext>
class DlistCircle
{
public: 
    DlistCircle(DlistCircle const & other) = delete;
    DlistCircle & operator=(DlistCircle const & other) = delete;

    DlistCircle(DlistCircle && other) noexcept
    {
        if (other.empty())
        {
            clear();
        }
        else 
        {
            T * pHead = other.head();
            T * pTail = other.tail();
            other.clear();

            T * pDirty = dirty();
            pDirty->*Next = pHead;
            pDirty->*Prev = pTail;
            pHead->*Prev = pDirty;
            pTail->*Next = pDirty;
        }
    }

    DlistCircle & operator=(DlistCircle && other) noexcept
    {
        if (this != &other)
        {
            if (other.empty())
            {
                clear();
            }
            else 
            {
                T * pHead = other.head();
                T * pTail = other.tail();
                other.clear();

                T * pDirty = dirty();
                pDirty->*Next = pHead;
                pDirty->*Prev = pTail;
                pHead->*Prev = pDirty;
                pTail->*Next = pDirty;
            }
        }

        return *this;
    }

    DlistCircle() noexcept
    {
        clear();
    }

    DlistCircle(T * pHead, T * pTail) noexcept
    {
        T * pDirty = dirty();
        pDirty->*Next = pHead;
        pDirty->*Prev = pTail;
        pHead->*Prev = pDirty;
        pTail->*Next = pDirty;
    }

    constexpr T * dirty()
    {
        return reinterpret_cast<T *>(m_szBuf);
    }

    constexpr T const * dirty() const
    {
        return reinterpret_cast<T const *>(m_szBuf);
    }

    T * head() const
    {
        return dirty()->*Next;
    }

    T * tail() const
    {
        return dirty()->*Prev;
    }

    T * forward(T * pScan) const 
    {
        return pScan->*Next;
    }

    T * backward(T * pScan) const 
    {
        return pScan->*Prev;
    }

    bool empty() const
    {
        return head() == dirty();
    }

    void clear()
    {
        T * pDirty = dirty();
        pDirty->*Next = pDirty->*Prev = pDirty;
    }

    void pushHead(T * pNode)
    {
        pushHead(pNode, pNode);
    }

    void pushTail(T * pNode)
    {
        pushTail(pNode, pNode);
    }

    void chainBefore(T * pNext, T * pNode)
    {
        chainBefore(pNext, pNode, pNode);
    }

    void chainBehind(T * pPrev, T * pNode)
    {
        chainBehind(pPrev, pNode, pNode);
    }

    void dechain(T * pNode)
    {
        dechain(pNode, pNode);
    }

    void pushHead(T * pHead, T * pTail)
    {
        chainBehind(dirty(), pHead, pTail);
    }

    void pushTail(T * pHead, T * pTail)
    {
        chainBefore(dirty(), pHead, pTail);
    }

    T * popHead() 
    {
        T * pDirty = dirty();
        T * pNode = pDirty->*Next;
        T * pNext = pNode->*Next;
        pDirty->*Next = pNext;
        pNext->*Prev = pDirty;
        return pNode;
    }

    T * popTail() 
    {
        T * pDirty = dirty();
        T * pNode = pDirty->*Prev;
        T * pPrev = pNode->*Prev;
        pDirty->*Prev = pPrev;
        pPrev->*Next = pDirty;
        return pNode;
    }

    void chainBefore(T * pNext, T * pHead, T * pTail)
    {
        ChainBefore(pNext, pHead, pTail);
    }

    void chainBehind(T * pPrev, T * pHead, T * pTail)
    {
        ChainBehind(pPrev, pHead, pTail);
    }

    void dechain(T * pHead, T * pTail)
    {
        Dechain(pHead, pTail);
    }

    static T * Forward(T * pScan) 
    {
        return pScan->*Next;
    }

    static T * Backward(T * pScan) 
    {
        return pScan->*Prev;
    }

    static void ChainBefore(T * pNext, T * pNode)
    {
        ChainBefore(pNext, pNode, pNode);
    }

    static void ChainBehind(T * pPrev, T * pNode)
    {
        ChainBehind(pPrev, pNode, pNode);
    }

    static void Dechain(T * pNode)
    {
        Dechain(pNode, pNode);
    }

    static void ChainBefore(T * pNext, T * pHead, T * pTail)
    {
        T * pPrev = pNext->*Prev;
        pHead->*Prev = pPrev;
        pPrev->*Next = pHead;
        pNext->*Prev = pTail;
        pTail->*Next = pNext;
    }

    static void ChainBehind(T * pPrev, T * pHead, T * pTail)
    {
        T * pNext = pPrev->*Next;
        pTail->*Next = pNext;
        pNext->*Prev = pTail;
        pPrev->*Next = pHead;
        pHead->*Prev = pPrev;
    }

    static void Dechain(T * pHead, T * pTail)
    {
        T * pPrev = pHead->*Prev;
        T * pNext = pTail->*Next;
        pPrev->*Next = pNext;
        pNext->*Prev = pPrev;
    }

private: 
    alignas(T) unsigned char m_szBuf[sizeof(T)];
};