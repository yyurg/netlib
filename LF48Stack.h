#pragma once

#include <stdint.h> // uintptr_t

#include "Atomic.h"

template <typename T, T * T::* Next = &T::m_pNext>
class LF48Stack
{
    static_assert(sizeof(uintptr_t) == 8, "LF48Stack requires 64-bit architecture");
    static_assert(alignof(T) >= 8, "LF48Stack requires T to be at least 8-byte aligned");

    static constexpr uint64_t PTR_OFFSET = 16;
    static constexpr uint64_t COUNTER_MASK = 0x7FFFFULL;            // Bits 0..18 (19 bits)
    static constexpr uint64_t POINTER_MASK = 0x0000FFFFFFFFFFF8ULL; // Bits 3..47 (45 bits)

public:
    LF48Stack(LF48Stack const & other) = delete;
    LF48Stack(LF48Stack && other) = delete;
    LF48Stack & operator=(LF48Stack const & other) = delete;
    LF48Stack & operator=(LF48Stack && other) = delete;

    LF48Stack() noexcept = default;

    T * push(T * pNode) noexcept
    {
        return push(pNode, pNode);
    }

    T * push(T * pHead, T * pTail) noexcept
    {
        T * pOld;
        uint64_t ui64New, ui64Old = m_pack.load();
        do 
        {
            pTail->*Next = pOld = unpack(ui64Old);
            ui64New = pack(pHead, ui64Old + 1);
        }
        while (!m_pack.cas(ui64Old, ui64New));

        return pOld;
    }

    T * pop() noexcept
    {
        T * pOld;
        uint64_t ui64New, ui64Old = m_pack.load();
        do 
        {
            pOld = unpack(ui64Old);
            if (pOld == nullptr)
            {
                return nullptr;
            }

            ui64New = pack(pOld->*Next, ui64Old + 1);
        }
        while (!m_pack.cas(ui64Old, ui64New));

        return pOld;
    }

    T * flush() noexcept
    {
        T * pOld;
        uint64_t ui64New, ui64Old = m_pack.load();
        do 
        {
            pOld = unpack(ui64Old);
            if (pOld == nullptr)
            {
                return nullptr;
            }

            ui64New = pack(nullptr, ui64Old + 1);
        }
        while (!m_pack.cas(ui64Old, ui64New));

        return pOld;
    }

private:
    static uint64_t pack(T * p, uint64_t n) noexcept
    {
        return (static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p)) << PTR_OFFSET) | (n & COUNTER_MASK);
    }

    static T * unpack(uint64_t d) noexcept
    {
        return reinterpret_cast<T *>(static_cast<uintptr_t>((d >> PTR_OFFSET) & POINTER_MASK));
    }

private:
    Atomic<uint64_t> m_pack;
};