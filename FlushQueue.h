#pragma once

#include <stdint.h> // uintptr_t

#include "Atomic.h"

template <typename T, T * T::* Next = &T::m_pNext>
class FlushQueue
{
    static constexpr uintptr_t STATE_EMPTY = 0;
    static constexpr uintptr_t STATE_DETACHED = 1;

public:
    FlushQueue(FlushQueue const & other) = delete;
    FlushQueue(FlushQueue && other) = delete;
    FlushQueue & operator=(FlushQueue const & other) = delete;
    FlushQueue & operator=(FlushQueue && other) = delete;

    FlushQueue() noexcept : m_head(STATE_EMPTY)
    {

    }

    bool push(T * pNode) noexcept
    {
        return push(pNode, pNode);
    }

    bool push(T * pHead, T * pTail) noexcept
    {
        uintptr_t head = m_head.get();
        do 
        {
            pTail->*Next = reinterpret_cast<T *>(head);
        }
        while (!m_head.cas(head, reinterpret_cast<uintptr_t>(pHead), true, __ATOMIC_RELEASE, __ATOMIC_RELAXED));

        return head == STATE_DETACHED;
    }

    bool detach() noexcept
    {
        uintptr_t expected = STATE_EMPTY;
        return m_head.cas(expected, STATE_DETACHED, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
    }

    bool attach() noexcept
    {
        uintptr_t expected = STATE_DETACHED;
        return m_head.cas(expected, STATE_EMPTY, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
    }

    bool attach(T * pNode) noexcept
    {
        return push(pNode, pNode);
    }

    bool attach(T * pHead, T * pTail) noexcept
    {
        T * pList = nullptr;
        T * pScan = pHead;
        while (pScan != pTail)
        {
            T * pNext = pScan->*Next;
            pScan->*Next = pList;
            pList = pScan;
            pScan = pNext;
        }
        pTail->*Next = pList;

        return push(pTail, pHead);
    }

    T * flush() noexcept
    {
        T * pList = nullptr;
        T * pScan = reinterpret_cast<T *>(m_head.swap(STATE_EMPTY, __ATOMIC_ACQUIRE));
        while (reinterpret_cast<uintptr_t>(pScan) > STATE_DETACHED)
        {
            T * pNext = pScan->*Next;
            pScan->*Next = pList;
            pList = pScan;
            pScan = pNext;
        }

        return pList;
    }

private:
    Atomic<uintptr_t> m_head;
};