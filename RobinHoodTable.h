#pragma once

#include <bit>           // std::bit_ceil
#include <stddef.h>      // uint32_t
#include <stdint.h>      // uint32_t, uint64_t, uintptr_t
#include <string.h>      // ::memset
#include <type_traits>   // std::decay_t, std::declval, std::make_unsigned_t, std::remove_reference
#include <utility>       // std::forward

#include "Memory.h"

#if defined(__GNUC__) || defined(__clang__)
#define ROBIN_ALWAYS_INLINE inline __attribute__((always_inline))
#define ROBIN_NOINLINE      __attribute__((noinline))
#elif defined(_MSC_VER)
#define ROBIN_ALWAYS_INLINE __forceinline
#define ROBIN_NOINLINE      __declspec(noinline)
#else
#define ROBIN_ALWAYS_INLINE inline
#define ROBIN_NOINLINE
#endif

template <typename T, typename N = T>
class RobinHoodTable
{
    using hash_code_t = std::decay_t<decltype(N::Hash(std::declval<T const *>()))>;

    struct alignas(8) Bucket
    {
        uint32_t m_u32DistAndFingerprint;
        uint32_t m_u32ValueIndex;
    };

    static constexpr uint32_t DIST_INC = 1U << 8;
    static constexpr uint32_t FINGERPRINT_MSK = 0xFFU;
    static constexpr Bucket   s_oEmptyBucket = {0, 0};

    static ROBIN_ALWAYS_INLINE uint32_t BucketIdx(hash_code_t hash, uint32_t mask) noexcept
    {
        using uhash_t = std::make_unsigned_t<hash_code_t>;
        return static_cast<uint32_t>(static_cast<uhash_t>(hash) >> 8) & mask;
    }

    static ROBIN_ALWAYS_INLINE uint32_t InitialDistAndFingerprint(hash_code_t hash) noexcept
    {
        return DIST_INC | (static_cast<uint32_t>(hash) & FINGERPRINT_MSK);
    }

    static constexpr uint32_t CapacityToMaxValues(uint32_t ui32BucketCap) noexcept
    {
        return (ui32BucketCap * 13) >> 4;
    }

public:
    RobinHoodTable(RobinHoodTable const & other) = delete;
    RobinHoodTable & operator=(RobinHoodTable const & other) = delete;

    RobinHoodTable(RobinHoodTable && other) noexcept
        : m_pBuckets(other.m_pBuckets)
        , m_pValues(other.m_pValues)
        , m_ui32Size(other.m_ui32Size)
        , m_ui32BucketMask(other.m_ui32BucketMask)
        , m_ui32ValueCap(other.m_ui32ValueCap)
    {
        other.resetEmpty();
    }

    RobinHoodTable & operator=(RobinHoodTable && other) noexcept
    {
        if (this != &other)
        {
            if (m_pValues != nullptr)
            {
                destroyValues();
                g_oAllocator.deallocate(m_pBuckets);
            }

            m_pBuckets = other.m_pBuckets;
            m_pValues = other.m_pValues;
            m_ui32Size = other.m_ui32Size;
            m_ui32BucketMask = other.m_ui32BucketMask;
            m_ui32ValueCap = other.m_ui32ValueCap;

            other.resetEmpty();
        }
        return *this;
    }

    explicit RobinHoodTable(size_t stCapacity = 64) noexcept
    {
        if (stCapacity < 16)
        {
            stCapacity = 16;
        }
        stCapacity = std::bit_ceil(stCapacity);
        if (!init(static_cast<uint32_t>(stCapacity)))
        {
            resetEmpty();
        }
    }

    ~RobinHoodTable() noexcept
    {
        if (m_pValues != nullptr)
        {
            destroyValues();
            g_oAllocator.deallocate(m_pBuckets);
        }
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return m_ui32Size > 0 ? m_pValues : nullptr;
    }

    T * tail() const noexcept
    {
        return m_ui32Size > 0 ? (m_pValues + m_ui32Size - 1) : nullptr;
    }

    T * forward(T const * pScan) const noexcept
    {
        T const * const pNext = pScan + 1;
        return pNext < (m_pValues + m_ui32Size) ? const_cast<T *>(pNext) : nullptr;
    }

    T * backward(T const * pScan) const noexcept
    {
        return pScan > m_pValues ? const_cast<T *>(pScan - 1) : nullptr;
    }

    bool empty() const noexcept
    {
        return m_ui32Size == 0;
    }

    size_t size() const noexcept
    {
        return m_ui32Size;
    }

    size_t capacity() const noexcept
    {
        return m_ui32ValueCap;
    }

    T * at(size_t idx) const noexcept
    {
        return idx < m_ui32Size ? (m_pValues + idx) : nullptr;
    }

    void clear() noexcept
    {
        if (m_pValues != nullptr)
        {
            destroyValues();
            ::memset(m_pBuckets, 0, (m_ui32BucketMask + 1) * sizeof(Bucket));
        }
    }

    template <typename... Args>
    T * insert(Args&&... args)
    {
        if (m_ui32Size >= m_ui32ValueCap) [[unlikely]]
        {
            if (!rehashSlow()) [[unlikely]]
            {
                return nullptr;
            }
        }

        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        uint32_t distAndFp = InitialDistAndFingerprint(hash);
        uint32_t b = BucketIdx(hash, m_ui32BucketMask);

        while (distAndFp <= m_pBuckets[b].m_u32DistAndFingerprint)
        {
            b = (b + 1) & m_ui32BucketMask;
            distAndFp += DIST_INC;
        }

        uint32_t const uNewValIdx = static_cast<uint32_t>(m_ui32Size);
        T * const pNewVal = m_pValues + uNewValIdx;
        construct<T>(pNewVal, std::forward<Args>(args)...);
        ++m_ui32Size;

        placeAndShiftUp({distAndFp, uNewValIdx}, b);
        return pNewVal;
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        uint32_t distAndFp = InitialDistAndFingerprint(hash);
        uint32_t b = BucketIdx(hash, m_ui32BucketMask);

        for (;;)
        {
            Bucket const bkt = m_pBuckets[b];
            if (distAndFp == bkt.m_u32DistAndFingerprint)
            {
                T * const pVal = m_pValues + bkt.m_u32ValueIndex;
                if (N::Match(pVal, static_cast<typename std::remove_reference<Args>::type const &>(args)...)) [[likely]]
                {
                    N::OnConflict(pvCtx, pVal, std::forward<Args>(args)...);
                    return pVal;
                }
            }
            else if (distAndFp > bkt.m_u32DistAndFingerprint)
            {
                break;
            }

            b = (b + 1) & m_ui32BucketMask;
            distAndFp += DIST_INC;
        }

        if (m_ui32Size >= m_ui32ValueCap) [[unlikely]]
        {
            if (!rehashSlow()) [[unlikely]]
            {
                return nullptr;
            }
            distAndFp = InitialDistAndFingerprint(hash);
            b = BucketIdx(hash, m_ui32BucketMask);
            while (distAndFp <= m_pBuckets[b].m_u32DistAndFingerprint)
            {
                b = (b + 1) & m_ui32BucketMask;
                distAndFp += DIST_INC;
            }
        }

        uint32_t const uNewValIdx = static_cast<uint32_t>(m_ui32Size);
        T * const pNewVal = m_pValues + uNewValIdx;
        construct<T>(pNewVal, std::forward<Args>(args)...);
        ++m_ui32Size;

        placeAndShiftUp({distAndFp, uNewValIdx}, b);
        return pNewVal;
    }

    void remove(T * pNode) noexcept
    {
        uint32_t const uValIdx = static_cast<uint32_t>(pNode - m_pValues);
        hash_code_t const hash = N::Hash(static_cast<T const *>(pNode));
        uint32_t b = BucketIdx(hash, m_ui32BucketMask);

        if (uValIdx != 0) [[likely]]
        {
            while (m_pBuckets[b].m_u32ValueIndex != uValIdx)
            {
                b = (b + 1) & m_ui32BucketMask;
            }
        }
        else
        {
            while (m_pBuckets[b].m_u32ValueIndex != 0 || m_pBuckets[b].m_u32DistAndFingerprint == 0)
            {
                b = (b + 1) & m_ui32BucketMask;
            }
        }

        eraseAtBucket(b);
    }

    template <typename... Args>
    bool erase(Args const &... args)
    {
        hash_code_t const hash = N::Hash(args...);
        uint32_t distAndFp = InitialDistAndFingerprint(hash);
        uint32_t b = BucketIdx(hash, m_ui32BucketMask);

        for (;;)
        {
            Bucket const bkt = m_pBuckets[b];
            if (distAndFp > bkt.m_u32DistAndFingerprint)
            {
                return false;
            }

            if (distAndFp == bkt.m_u32DistAndFingerprint && N::Match(m_pValues + bkt.m_u32ValueIndex, args...)) [[likely]]
            {
                eraseAtBucket(b);
                return true;
            }

            b = (b + 1) & m_ui32BucketMask;
            distAndFp += DIST_INC;
        }
    }

    template <typename... Args>
    T * search(Args const &... args) const
    {
        hash_code_t const hash = N::Hash(args...);
        uint32_t distAndFp = InitialDistAndFingerprint(hash);
        uint32_t b = BucketIdx(hash, m_ui32BucketMask);

        for (;;)
        {
            Bucket const bkt = m_pBuckets[b];
            if (distAndFp == bkt.m_u32DistAndFingerprint)
            {
                T * const pVal = m_pValues + bkt.m_u32ValueIndex;
                if (N::Match(pVal, args...)) [[likely]]
                {
                    return pVal;
                }
            }
            else if (distAndFp > bkt.m_u32DistAndFingerprint)
            {
                return nullptr;
            }

            b = (b + 1) & m_ui32BucketMask;
            distAndFp += DIST_INC;
        }
    }

private:
    ROBIN_ALWAYS_INLINE void resetEmpty() noexcept
    {
        m_pBuckets = const_cast<Bucket *>(&s_oEmptyBucket);
        m_pValues = nullptr;
        m_ui32Size = 0;
        m_ui32BucketMask = 0;
        m_ui32ValueCap = 0;
    }

    void destroyValues() noexcept
    {
        if (m_ui32Size > 0)
        {
            for (uint32_t i = 0; i < m_ui32Size; ++i)
            {
                destroy(m_pValues + i);
            }
            m_ui32Size = 0;
        }
    }

    bool init(uint32_t ui32BucketCap) noexcept
    {
        static constexpr uint32_t VAL_ALIGN = alignof(T);
        uint32_t const ui32ValCap = CapacityToMaxValues(ui32BucketCap);
        uint32_t const ui32BucketBytes = ui32BucketCap * sizeof(Bucket);
        void * pMem = g_oAllocator.allocate(ui32BucketBytes + (VAL_ALIGN - 1) + ui32ValCap * sizeof(T));
        if (pMem == nullptr) [[unlikely]]
        {
            return false;
        }

        m_pBuckets = static_cast<Bucket *>(pMem);
        uintptr_t const uValAddr = (reinterpret_cast<uintptr_t>(m_pBuckets) + ui32BucketBytes + (VAL_ALIGN - 1)) & ~static_cast<uintptr_t>(VAL_ALIGN - 1);
        m_pValues = reinterpret_cast<T *>(uValAddr);
        m_ui32Size = 0;
        m_ui32BucketMask = ui32BucketCap - 1;
        m_ui32ValueCap = ui32ValCap;
        ::memset(m_pBuckets, 0, ui32BucketBytes);
        return true;
    }

    ROBIN_ALWAYS_INLINE void placeAndShiftUp(Bucket toPlace, uint32_t b) noexcept
    {
        while (m_pBuckets[b].m_u32DistAndFingerprint != 0)
        {
            std::swap(m_pBuckets[b], toPlace);
            toPlace.m_u32DistAndFingerprint += DIST_INC;
            b = (b + 1) & m_ui32BucketMask;

            while (toPlace.m_u32DistAndFingerprint <= m_pBuckets[b].m_u32DistAndFingerprint)
            {
                toPlace.m_u32DistAndFingerprint += DIST_INC;
                b = (b + 1) & m_ui32BucketMask;
            }
        }
        m_pBuckets[b] = toPlace;
    }

    void eraseAtBucket(uint32_t b) noexcept
    {
        uint32_t const uValIdxToRemove = m_pBuckets[b].m_u32ValueIndex;

        uint32_t n = (b + 1) & m_ui32BucketMask;
        while (m_pBuckets[n].m_u32DistAndFingerprint >= (2U * DIST_INC))
        {
            m_pBuckets[b] = {m_pBuckets[n].m_u32DistAndFingerprint - DIST_INC, m_pBuckets[n].m_u32ValueIndex};
            b = n;
            n = (n + 1) & m_ui32BucketMask;
        }
        m_pBuckets[b] = {0, 0};

        uint32_t const uLastValIdx = static_cast<uint32_t>(m_ui32Size - 1);
        destroy(m_pValues + uValIdxToRemove);

        if (uValIdxToRemove != uLastValIdx)
        {
            T * const pLastVal = m_pValues + uLastValIdx;
            T * const pHoleVal = m_pValues + uValIdxToRemove;
            relocate(pHoleVal, pLastVal);

            hash_code_t const lastHash = N::Hash(static_cast<T const *>(pHoleVal));
            uint32_t idx = BucketIdx(lastHash, m_ui32BucketMask);

            while (m_pBuckets[idx].m_u32ValueIndex != uLastValIdx)
            {
                idx = (idx + 1) & m_ui32BucketMask;
            }
            m_pBuckets[idx].m_u32ValueIndex = uValIdxToRemove;
        }

        --m_ui32Size;
    }

    ROBIN_NOINLINE bool rehashSlow()
    {
        if (m_pValues == nullptr)
        {
            return init(16);
        }

        uint32_t const ui32OldBucketCap = m_ui32BucketMask + 1;
        uint32_t const ui32NewBucketCap = ui32OldBucketCap << 1;
        if (ui32NewBucketCap <= ui32OldBucketCap) [[unlikely]]
        {
            return false;
        }
        return rehash(ui32NewBucketCap);
    }

    bool rehash(uint32_t ui32NewBucketCap)
    {
        Bucket * const pOldBuckets = m_pBuckets;
        T * const pOldValues = m_pValues;
        uint32_t const ui32OldSize = m_ui32Size;

        if (!init(ui32NewBucketCap)) [[unlikely]]
        {
            return false;
        }

        for (uint32_t i = 0; i < static_cast<uint32_t>(ui32OldSize); ++i)
        {
            T * const pDst = m_pValues + i;
            relocate(pDst, pOldValues + i);

            hash_code_t const hash = N::Hash(static_cast<T const *>(pDst));
            uint32_t distAndFp = InitialDistAndFingerprint(hash);
            uint32_t b = BucketIdx(hash, m_ui32BucketMask);

            while (distAndFp <= m_pBuckets[b].m_u32DistAndFingerprint)
            {
                b = (b + 1) & m_ui32BucketMask;
                distAndFp += DIST_INC;
            }
            placeAndShiftUp({distAndFp, i}, b);
        }

        m_ui32Size = ui32OldSize;
        g_oAllocator.deallocate(pOldBuckets);
        return true;
    }

private:
    Bucket * m_pBuckets;
    T * m_pValues;
    uint32_t m_ui32Size;
    uint32_t m_ui32BucketMask;
    uint32_t m_ui32ValueCap;
};