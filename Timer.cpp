
#include "List.h"
#include "Memory.h"
#include "PairingHeap.h"

#if defined(_MSC_VER)
#include <intrin.h>
#endif

struct SchedulerComparer
{
    static bool Greater(Scheduler const * p1, Scheduler const * p2) noexcept
    {
        return p1->m_stTickCount >= p2->m_stTickCount;
    }
};

class Timer
{
    static constexpr size_t BUCKET_BITS = 16;
    static constexpr size_t BUCKET_SIZE = static_cast<size_t>(1) << BUCKET_BITS; // 65536
    static constexpr size_t BUCKET_MASK = BUCKET_SIZE - 1;                       // 0xFFFF
    static constexpr size_t NEVER_EXPIRE = ~static_cast<size_t>(0);
    static constexpr size_t BM_L2_WORDS = BUCKET_SIZE >> 6; // 1024
    static constexpr size_t BM_L1_WORDS = BM_L2_WORDS >> 6; // 16

#define WHEEL_MARK reinterpret_cast<Scheduler *>(static_cast<uintptr_t>(1))

    using bucket_t = HlistStack<Scheduler>;
    using heap_t = PairingHeap<Scheduler, SchedulerComparer>;

public:
    Timer(Timer const & other) = delete;
    Timer(Timer && other) = delete;
    Timer & operator=(Timer const & other) = delete;
    Timer & operator=(Timer && other) = delete;

    explicit Timer(size_t stInitTickCount = 0) noexcept : m_stTickCount(stInitTickCount), m_stNextHeapTick(NEVER_EXPIRE)
    {
#ifdef ENABLE_TIMER_BITMAP
        m_u64BitmapL0 = 0;
        ::memset(m_aBitmapL1, 0, sizeof(m_aBitmapL1));
        ::memset(m_aBitmapL2, 0, sizeof(m_aBitmapL2));
#endif
    }

    size_t getTickCount() const noexcept
    {
        return m_stTickCount;
    }
#ifdef ENABLE_TIMER_BITMAP
    size_t getNextTick() noexcept
    {
        size_t stNextTick = m_stNextHeapTick;

        while (m_u64BitmapL0 != 0)
        {
            size_t const stWheelNext = findNextWheelTick();
            size_t const idx = stWheelNext & BUCKET_MASK;
            if (!m_aBuckets[idx].empty())
            {
                if (stWheelNext < stNextTick)
                {
                    stNextTick = stWheelNext;
                }
                break;
            }
            clearBitmap(idx);
        }

        return stNextTick;
    }
#endif
    void tick(size_t stTickCount)
    {
        size_t stTargetTickCount = m_stTickCount + stTickCount;
        while (m_stTickCount < stTargetTickCount)
        {
#ifdef ENABLE_TIMER_BITMAP
            size_t stNextTick;
            size_t const stImmediateNext = m_stTickCount + 1;
            size_t const immIdx = stImmediateNext & BUCKET_MASK;
            if ((m_aBitmapL2[immIdx >> 6] & (static_cast<uint64_t>(1) << (immIdx & 63))) != 0)
            {
                stNextTick = stImmediateNext;
            }
            else if (stImmediateNext == stTargetTickCount)
            {
                m_stTickCount = stImmediateNext;
                if (stImmediateNext >= m_stNextHeapTick)
                {
                    do
                    {
                        Scheduler * pScheduler = m_oOverflowHeap.pop();
                        m_stNextHeapTick = m_oOverflowHeap.empty() ? NEVER_EXPIRE : m_oOverflowHeap.top()->m_stTickCount;
                        pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_SUCCESS);
                    }
                    while (stImmediateNext >= m_stNextHeapTick);
                }
                return;
            }
            else
            {
                stNextTick = m_stNextHeapTick;
                if (m_u64BitmapL0 != 0)
                {
                    size_t const stWheelNext = findNextWheelTick();
                    if (stWheelNext < stNextTick)
                    {
                        stNextTick = stWheelNext;
                    }
                }

                if (stNextTick == NEVER_EXPIRE || stNextTick > stTargetTickCount)
                {
                    m_stTickCount = stTargetTickCount;
                    return;
                }
            }
            m_stTickCount = stNextTick;
#else
            size_t stNextTick = ++m_stTickCount;
#endif
            size_t const idx = stNextTick & BUCKET_MASK;
            bucket_t & bucket = m_aBuckets[idx];
            if (!bucket.empty())
            {
                Scheduler sentinel;
                Scheduler * pSentinel = &sentinel;
                bucket.push(pSentinel);

                Scheduler * pScheduler = bucket.forward(pSentinel);
                do 
                {
                    bucket_t::Dechain(pScheduler);
                    pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_SUCCESS);
                }
                while ((pScheduler = bucket.forward(pSentinel)) != nullptr);

                bucket_t::Dechain(pSentinel);
#ifdef ENABLE_TIMER_BITMAP
                if (bucket.empty())
                {
                    clearBitmap(idx);
                }
#endif
            }
#ifdef ENABLE_TIMER_BITMAP
            else if ((m_aBitmapL2[idx >> 6] & (static_cast<uint64_t>(1) << (idx & 63))) != 0)
            {
                clearBitmap(idx);
            }
#endif
            while (stNextTick >= m_stNextHeapTick)
            {
                Scheduler * pScheduler = m_oOverflowHeap.pop();
                m_stNextHeapTick = m_oOverflowHeap.empty() ? NEVER_EXPIRE : m_oOverflowHeap.top()->m_stTickCount;
                pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_SUCCESS);
            }
        }
    }

    void flush()
    {
#ifdef ENABLE_TIMER_BITMAP
        while (m_u64BitmapL0 != 0)
        {
            size_t const l0Idx = Ctz64(m_u64BitmapL0);
            size_t const l1Idx = (l0Idx << 6) + Ctz64(m_aBitmapL1[l0Idx]);
            size_t const idx = (l1Idx << 6) + Ctz64(m_aBitmapL2[l1Idx]);
            bucket_t & bucket = m_aBuckets[idx];
            if (!bucket.empty())
            {
                Scheduler * pScheduler = bucket.pop();
                if (bucket.empty())
                {
                    clearBitmap(idx);
                }
                pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_EXCEPT);
            }
            else
            {
                clearBitmap(idx);
            }
        }
#else
        for (size_t i = 0; i < BUCKET_SIZE; ++i)
        {
            bucket_t & bucket = m_aBuckets[i];
            while (!bucket.empty())
            {
                Scheduler * pScheduler = bucket.pop();
                pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_EXCEPT);
            }
        }
#endif
        while (!m_oOverflowHeap.empty())
        {
            Scheduler * pScheduler = m_oOverflowHeap.extract();
            pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_EXCEPT);
        }

        m_stNextHeapTick = NEVER_EXPIRE;
    }

    void dispatch(Scheduler * pScheduler, size_t stTickCount) noexcept
    {
        if (stTickCount == 0)
        {
            stTickCount = 1;
        }

        size_t stExpireTick = m_stTickCount + stTickCount;
        if (stTickCount <= BUCKET_SIZE)
        {
            insertToWheel(pScheduler, stExpireTick);
        }
        else
        {
            insertToHeap(pScheduler, stExpireTick);
        }
    }

    void refresh(Scheduler * pScheduler, size_t stTickCount) noexcept
    {
        if (stTickCount == 0)
        {
            stTickCount = 1;
        }

        size_t stOldTick = pScheduler->m_stTickCount;
        size_t stNewTick = m_stTickCount + stTickCount;
        if (stOldTick == stNewTick)
        {
            return;
        }

        update(pScheduler, stTickCount, stOldTick, stNewTick);
    }

    void delay(Scheduler * pScheduler, size_t stTickCount) noexcept
    {
        if (stTickCount == 0)
        {
            return;
        }

        size_t stOldTick = pScheduler->m_stTickCount;
        size_t stNewTick = stOldTick + stTickCount;
        update(pScheduler, stNewTick - m_stTickCount, stOldTick, stNewTick);
    }

    void cancel(Scheduler * pScheduler) noexcept
    {
        if (pScheduler->m_pParent == WHEEL_MARK)
        {
            removeFromWheel(pScheduler);
        }
        else 
        {
            removeFromHeap(pScheduler);
        }

        pScheduler->m_pfnOnSchedulerCallback(this, pScheduler, NETLIB_RESULT_CANCEL);
    }

private:
#ifdef ENABLE_TIMER_BITMAP
    static size_t Ctz64(uint64_t u64Val) noexcept
    {
#if defined(_MSC_VER)
        unsigned long ulIdx;
        _BitScanForward64(&ulIdx, u64Val);
        return static_cast<size_t>(ulIdx);
#else
        return static_cast<size_t>(__builtin_ctzll(u64Val));
#endif
    }

    void setBitmap(size_t idx) noexcept
    {
        size_t const l2Idx = idx >> 6;
        uint64_t const u64OldL2 = m_aBitmapL2[l2Idx];
        m_aBitmapL2[l2Idx] = u64OldL2 | (static_cast<uint64_t>(1) << (idx & 63));
        if (u64OldL2 != 0)
        {
            return;
        }

        size_t const l1Idx = l2Idx >> 6;
        uint64_t const u64OldL1 = m_aBitmapL1[l1Idx];
        m_aBitmapL1[l1Idx] = u64OldL1 | (static_cast<uint64_t>(1) << (l2Idx & 63));
        if (u64OldL1 == 0)
        {
            m_u64BitmapL0 |= (static_cast<uint64_t>(1) << l1Idx);
        }
    }

    void clearBitmap(size_t idx) noexcept
    {
        size_t const l2Idx = idx >> 6;
        uint64_t const u64NewL2 = m_aBitmapL2[l2Idx] & ~(static_cast<uint64_t>(1) << (idx & 63));
        m_aBitmapL2[l2Idx] = u64NewL2;
        if (u64NewL2 != 0)
        {
            return;
        }

        size_t const l1Idx = l2Idx >> 6;
        uint64_t const u64NewL1 = m_aBitmapL1[l1Idx] & ~(static_cast<uint64_t>(1) << (l2Idx & 63));
        m_aBitmapL1[l1Idx] = u64NewL1;
        if (u64NewL1 == 0)
        {
            m_u64BitmapL0 &= ~(static_cast<uint64_t>(1) << l1Idx);
        }
    }

    size_t findNextWheelTick() const noexcept
    {
        size_t const stSearchStart = (m_stTickCount + 1) & BUCKET_MASK;
        size_t const l2Idx = stSearchStart >> 6;
        size_t const l2Bit = stSearchStart & 63;

        uint64_t u64L2 = m_aBitmapL2[l2Idx] & (~static_cast<uint64_t>(0) << l2Bit);
        if (u64L2 != 0)
        {
            size_t const stFoundIdx = (l2Idx << 6) + Ctz64(u64L2);
            return m_stTickCount + 1 + (stFoundIdx - stSearchStart);
        }

        size_t const l1Idx = l2Idx >> 6;
        size_t const l1Bit = l2Idx & 63;
        if (l1Bit < 63)
        {
            uint64_t u64L1 = m_aBitmapL1[l1Idx] & (~static_cast<uint64_t>(0) << (l1Bit + 1));
            if (u64L1 != 0)
            {
                size_t const stFoundL2 = (l1Idx << 6) + Ctz64(u64L1);
                size_t const stFoundIdx = (stFoundL2 << 6) + Ctz64(m_aBitmapL2[stFoundL2]);
                return m_stTickCount + 1 + (stFoundIdx - stSearchStart);
            }
        }

        uint64_t u64L0 = (l1Idx < (BM_L1_WORDS - 1)) ? (m_u64BitmapL0 & (~static_cast<uint64_t>(0) << (l1Idx + 1))) : 0;
        if (u64L0 == 0)
        {
            u64L0 = m_u64BitmapL0;
        }

        size_t const stFoundL1 = Ctz64(u64L0);
        size_t const stFoundL2 = (stFoundL1 << 6) + Ctz64(m_aBitmapL1[stFoundL1]);
        size_t const stFoundIdx = (stFoundL2 << 6) + Ctz64(m_aBitmapL2[stFoundL2]);

        size_t const stDelta = (stFoundIdx - stSearchStart) & BUCKET_MASK;
        return m_stTickCount + 1 + stDelta;
    }
#endif
    void update(Scheduler * pScheduler, size_t stTickCount, size_t stOldTick, size_t stNewTick) noexcept
    {
        if (pScheduler->m_pParent == WHEEL_MARK)
        {
            removeFromWheel(pScheduler);
            if (stTickCount <= BUCKET_SIZE)
            {
                insertToWheel(pScheduler, stNewTick);
            }
            else
            {
                insertToHeap(pScheduler, stNewTick);
            }
            return;
        }

        if (stTickCount <= BUCKET_SIZE)
        {
            removeFromHeap(pScheduler);
            insertToWheel(pScheduler, stNewTick);
            return;
        }

        pScheduler->m_stTickCount = stNewTick;
        if (stNewTick < stOldTick)
        {
            m_oOverflowHeap.decrease(pScheduler);
        }
        else
        {
            m_oOverflowHeap.increase(pScheduler);
        }

        m_stNextHeapTick = m_oOverflowHeap.top()->m_stTickCount;
    }

    void insertToWheel(Scheduler * pScheduler, size_t stExpireTick) noexcept
    {
        pScheduler->m_stTickCount = stExpireTick;
        size_t idx = stExpireTick & BUCKET_MASK;
        bucket_t & bucket = m_aBuckets[idx];
#ifdef ENABLE_TIMER_BITMAP
        if (bucket.empty())
        {
            setBitmap(idx);
        }
#endif
        pScheduler->m_pParent = WHEEL_MARK;
        bucket.push(pScheduler);
    }

    void insertToHeap(Scheduler * pScheduler, size_t stExpireTick) noexcept
    {
        pScheduler->m_stTickCount = stExpireTick;
        m_oOverflowHeap.push(pScheduler);
        if (stExpireTick < m_stNextHeapTick)
        {
            m_stNextHeapTick = stExpireTick;
        }
    }

    void removeFromWheel(Scheduler * pScheduler) noexcept
    {
        bucket_t::Dechain(pScheduler);
    }

    void removeFromHeap(Scheduler * pScheduler) noexcept
    {
        m_oOverflowHeap.erase(pScheduler);
        m_stNextHeapTick = m_oOverflowHeap.empty() ? NEVER_EXPIRE : m_oOverflowHeap.top()->m_stTickCount;
    }

private:
    size_t m_stTickCount;
    size_t m_stNextHeapTick;
    heap_t m_oOverflowHeap;
#ifdef ENABLE_TIMER_BITMAP
    uint64_t m_u64BitmapL0;
    uint64_t m_aBitmapL1[BM_L1_WORDS];
    uint64_t m_aBitmapL2[BM_L2_WORDS];
#endif
    bucket_t m_aBuckets[BUCKET_SIZE];
};


//////////////////////////////////////////////////
//
// NetLib Interface
//
//////////////////////////////////////////////////

extern "C" size_t netlib_timer_get_size()
{
    return sizeof(Timer);
}

extern "C" Timer * netlib_timer_construct(void * pvMem)
{
    return construct<Timer>(pvMem);
}

extern "C" void * netlib_timer_destroy(Timer * pTimer)
{
    return destroy(pTimer);
}

extern "C" size_t netlib_timer_get_tick_count(Timer * pTimer)
{
    return pTimer->getTickCount();
}

extern "C" void netlib_timer_tick(Timer * pTimer, size_t stTickCount)
{
    pTimer->tick(stTickCount);
}

extern "C" void netlib_timer_flush(Timer * pTimer)
{
    pTimer->flush();
}

extern "C" void netlib_timer_dispatch_scheduler(Timer * pTimer, Scheduler * pScheduler, size_t stTickCount)
{
    pTimer->dispatch(pScheduler, stTickCount);
}

extern "C" void netlib_timer_refresh_scheduler(Timer * pTimer, Scheduler * pScheduler, size_t stTickCount)
{
    pTimer->refresh(pScheduler, stTickCount);
}

extern "C" void netlib_timer_delay_scheduler(Timer * pTimer, Scheduler * pScheduler, size_t stTickCount)
{
    pTimer->delay(pScheduler, stTickCount);
}

extern "C" void netlib_timer_cancel_scheduler(Timer * pTimer, Scheduler * pScheduler)
{
    pTimer->cancel(pScheduler);
}