#pragma once

#include <bit>           // std::bit_ceil
#include <stddef.h>      // size_t
#include <stdint.h>      // int8_t, uint8_t, uint32_t, uint64_t, uintptr_t
#include <string.h>      // ::memcpy, ::memset
#include <type_traits>   // std::decay_t, std::declval, std::make_signed_t, std::make_unsigned_t, std::remove_reference
#include <utility>       // std::forward

#if defined(_MSC_VER)
#include <intrin.h>
#endif

#if defined(__SSE2__) || (defined(_MSC_VER) && (defined(_M_X64) || _M_IX86_FP >= 2))
#define SWISS_USE_SSE
#include <emmintrin.h>
#if defined(__SSSE3__) || defined(__AVX__) || defined(__AVX2__)
#include <tmmintrin.h>
#endif
#elif defined(__ARM_NEON) && !defined(__CUDA_ARCH__) && defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define SWISS_USE_NEON
#include <arm_neon.h>
#endif

#include "Memory.h"

#if defined(__GNUC__) || defined(__clang__)
#define SWISS_ALWAYS_INLINE  inline __attribute__((always_inline))
#define SWISS_NOINLINE       __attribute__((noinline))
#define SWISS_PREFETCH(addr) __builtin_prefetch((addr), 0, 1)
#elif defined(_MSC_VER)
#define SWISS_ALWAYS_INLINE  __forceinline
#define SWISS_NOINLINE       __declspec(noinline)
#if defined(_M_X64) || defined(_M_IX86)
#define SWISS_PREFETCH(addr) _mm_prefetch(reinterpret_cast<char const *>(addr), _MM_HINT_T0)
#else
#define SWISS_PREFETCH(addr) ((void)0)
#endif
#else
#define SWISS_ALWAYS_INLINE  inline
#define SWISS_NOINLINE
#define SWISS_PREFETCH(addr) ((void)0)
#endif

template <typename T, typename N = T>
class SwissTable
{
    using hash_code_t = std::decay_t<decltype(N::Hash(std::declval<T const *>()))>;
    using ssize_t = std::make_signed_t<size_t>;

    static constexpr int8_t EMPTY   = -128; // 0b10000000 (0x80)
    static constexpr int8_t DELETED = -2;   // 0b11111110 (0xFE)

    static SWISS_ALWAYS_INLINE size_t ctz32(uint32_t m) noexcept
    {
#if defined(_MSC_VER)
        unsigned long idx;
        _BitScanForward(&idx, m);
        return static_cast<size_t>(idx);
#else
        return static_cast<size_t>(__builtin_ctz(m));
#endif
    }

    static SWISS_ALWAYS_INLINE size_t ctz64(uint64_t m) noexcept
    {
#if defined(_MSC_VER) && defined(_M_X64)
        unsigned long idx;
        _BitScanForward64(&idx, m);
        return static_cast<size_t>(idx);
#elif defined(_MSC_VER)
        unsigned long idx;
        if (_BitScanForward(&idx, static_cast<uint32_t>(m)))
        {
            return static_cast<size_t>(idx);
        }
        _BitScanForward(&idx, static_cast<uint32_t>(m >> 32));
        return static_cast<size_t>(idx + 32);
#else
        return static_cast<size_t>(__builtin_ctzll(m));
#endif
    }

#if defined(SWISS_USE_SSE)
    static constexpr size_t   WIDTH = 16;
    static constexpr size_t   WIDTH_SHIFT = 4;
    static constexpr uint32_t SLOT_MASK = 0xFFFFU;

    using group_mask_t = uint32_t;
    using group_info_t = __m128i;

    static SWISS_ALWAYS_INLINE size_t mask_get_lsb(group_mask_t m) noexcept
    {
        return ctz32(m);
    }

    static SWISS_ALWAYS_INLINE group_mask_t mask_from_slot(size_t s) noexcept
    {
        return (~0U << s) & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_info_t group_make(int8_t const * c) noexcept
    {
        return _mm_load_si128(reinterpret_cast<__m128i const *>(c));
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match(group_info_t ctrl, int8_t h2) noexcept
    {
        __m128i match = _mm_set1_epi8(h2);
        return static_cast<group_mask_t>(_mm_movemask_epi8(_mm_cmpeq_epi8(ctrl, match)));
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_empty(group_info_t ctrl) noexcept
    {
#if defined(__SSSE3__) || defined(__AVX__) || defined(__AVX2__)
        return static_cast<group_mask_t>(_mm_movemask_epi8(_mm_sign_epi8(ctrl, ctrl)));
#else
        return group_match(ctrl, EMPTY);
#endif
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_empty_or_deleted(group_info_t ctrl) noexcept
    {
        return static_cast<group_mask_t>(_mm_movemask_epi8(ctrl));
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_occupied(group_info_t ctrl) noexcept
    {
        return group_match_empty_or_deleted(ctrl) ^ SLOT_MASK;
    }

#elif defined(SWISS_USE_NEON)
    static constexpr size_t   WIDTH = 16;
    static constexpr size_t   WIDTH_SHIFT = 4;
    static constexpr uint64_t SLOT_MASK = 0x8888888888888888ULL;

    using group_mask_t = uint64_t;
    using group_info_t = uint8x16_t;

    static SWISS_ALWAYS_INLINE size_t mask_get_lsb(group_mask_t m) noexcept
    {
        return ctz64(m) >> 2;
    }

    static SWISS_ALWAYS_INLINE group_mask_t mask_from_slot(size_t s) noexcept
    {
        return (~0ULL << (s << 2)) & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_info_t group_make(int8_t const * c) noexcept
    {
        return vld1q_u8(reinterpret_cast<uint8_t const *>(c));
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match(group_info_t ctrl, int8_t h2) noexcept
    {
        uint8x16_t cmp = vceqq_u8(ctrl, vdupq_n_u8(static_cast<uint8_t>(h2)));
        uint64_t mask = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(cmp), 4)), 0);
        return mask & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_empty(group_info_t ctrl) noexcept
    {
        return group_match(ctrl, EMPTY);
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_empty_or_deleted(group_info_t ctrl) noexcept
    {
        int8x16_t sctrl = vreinterpretq_s8_u8(ctrl);
        uint8x16_t cmp = vcltq_s8(sctrl, vdupq_n_s8(0));
        uint64_t mask = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(cmp), 4)), 0);
        return mask & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_occupied(group_info_t ctrl) noexcept
    {
        int8x16_t sctrl = vreinterpretq_s8_u8(ctrl);
        uint8x16_t cmp = vcgeq_s8(sctrl, vdupq_n_s8(0));
        uint64_t mask = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(cmp), 4)), 0);
        return mask & SLOT_MASK;
    }

#else
    static constexpr size_t   WIDTH = 8;
    static constexpr size_t   WIDTH_SHIFT = 3;
    static constexpr uint64_t SLOT_MASK = 0x8080808080808080ULL;

    using group_mask_t = uint64_t;
    using group_info_t = uint64_t;

    static SWISS_ALWAYS_INLINE size_t mask_get_lsb(group_mask_t m) noexcept
    {
        return ctz64(m) >> 3;
    }

    static SWISS_ALWAYS_INLINE group_mask_t mask_from_slot(size_t s) noexcept
    {
        return (~0ULL << (s << 3)) & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_info_t group_make(int8_t const * c) noexcept
    {
        uint64_t r;
        ::memcpy(&r, c, sizeof(uint64_t));
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        r = __builtin_bswap64(r);
#elif defined(_MSC_VER) && defined(REG_DWORD_BIG_ENDIAN) && REG_DWORD == REG_DWORD_BIG_ENDIAN
        r = _byteswap_uint64(r);
#endif
        return r;
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match(group_info_t w, int8_t h2) noexcept
    {
        uint64_t cmp = w ^ (0x0101010101010101ULL * static_cast<uint8_t>(h2));
        return ~(((cmp & 0x7F7F7F7F7F7F7F7FULL) + 0x7F7F7F7F7F7F7F7FULL) | cmp | 0x7F7F7F7F7F7F7F7FULL);
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_empty(group_info_t w) noexcept
    {
        return w & ~(w << 1) & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_empty_or_deleted(group_info_t w) noexcept
    {
        return w & SLOT_MASK;
    }

    static SWISS_ALWAYS_INLINE group_mask_t group_match_occupied(group_info_t w) noexcept
    {
        return ~w & SLOT_MASK;
    }
#endif

    alignas(WIDTH) static constexpr int8_t s_ai8EmptyCtrl[WIDTH] = {
        EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY,
#if defined(SWISS_USE_SSE) || defined(SWISS_USE_NEON)
        EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY,
#endif
    };

    static SWISS_ALWAYS_INLINE size_t H1(hash_code_t hash) noexcept
    {
        using uhash_t = std::make_unsigned_t<hash_code_t>;
        return static_cast<size_t>(static_cast<uhash_t>(hash)) >> (7 - WIDTH_SHIFT);
    }

    static SWISS_ALWAYS_INLINE int8_t H2(hash_code_t hash) noexcept
    {
        return static_cast<int8_t>(hash & 0x7F);
    }

    static constexpr ssize_t CapacityToGrowth(size_t stCapacity) noexcept
    {
        return static_cast<ssize_t>(stCapacity - (stCapacity >> 3));
    }

    class AlignedProbeSequence
    {
    public:
        SWISS_ALWAYS_INLINE AlignedProbeSequence(size_t h1, size_t mask) noexcept
            : m_stMask(mask)
            , m_stOffset(h1 & mask & ~(WIDTH - 1))
            , m_stStep(0)
        {
        }

        SWISS_ALWAYS_INLINE size_t offset() const noexcept { return m_stOffset; }
        SWISS_ALWAYS_INLINE size_t step() const noexcept   { return m_stStep; }

        SWISS_ALWAYS_INLINE void next() noexcept
        {
            m_stStep += WIDTH;
            m_stOffset = (m_stOffset + m_stStep) & m_stMask;
        }

    private:
        size_t m_stMask;
        size_t m_stOffset;
        size_t m_stStep;
    };

public:
    SwissTable(SwissTable const & other) = delete;
    SwissTable & operator=(SwissTable const & other) = delete;

    SwissTable(SwissTable && other) noexcept
        : m_stSize(other.m_stSize)
        , m_stMask(other.m_stMask)
        , m_stGrowthLeft(other.m_stGrowthLeft)
        , m_ai8Ctrl(other.m_ai8Ctrl)
        , m_aSlots(other.m_aSlots)
    {
        other.resetEmpty();
    }

    SwissTable & operator=(SwissTable && other) noexcept
    {
        if (this != &other)
        {
            if (m_aSlots != nullptr)
            {
                destroySlots();
                g_oAllocator.deallocate(m_ai8Ctrl);
            }

            m_stSize = other.m_stSize;
            m_stMask = other.m_stMask;
            m_stGrowthLeft = other.m_stGrowthLeft;
            m_ai8Ctrl = other.m_ai8Ctrl;
            m_aSlots = other.m_aSlots;

            other.resetEmpty();
        }
        return *this;
    }

    explicit SwissTable(size_t stCapacity = 64) noexcept
    {
        if (stCapacity < WIDTH)
        {
            stCapacity = WIDTH;
        }

        stCapacity = std::bit_ceil(stCapacity);
        if (!init(stCapacity))
        {
            resetEmpty();
        }
    }

    ~SwissTable() noexcept
    {
        if (m_aSlots != nullptr)
        {
            destroySlots();
            g_oAllocator.deallocate(m_ai8Ctrl);
        }
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        if (m_stSize == 0)
        {
            return nullptr;
        }

        T * pBase = m_aSlots;
        for (size_t g = 0; g <= m_stMask; g += WIDTH, pBase += WIDTH)
        {
            group_mask_t mask = group_match_occupied(group_make(m_ai8Ctrl + g));
            if (mask != 0)
            {
                return pBase + mask_get_lsb(mask);
            }
        }
        return nullptr;
    }

    T * forward(T const * pScan) const noexcept
    {
        size_t const i = static_cast<size_t>(pScan - m_aSlots) + 1;
        if (i > m_stMask) [[unlikely]]
        {
            return nullptr;
        }

        size_t const s = i & (WIDTH - 1);
        size_t g = i & ~(WIDTH - 1);
        if (s != 0) [[likely]]
        {
            if (m_ai8Ctrl[i] >= 0) [[likely]]
            {
                return const_cast<T *>(pScan + 1);
            }

            group_mask_t remMask = group_match_occupied(group_make(m_ai8Ctrl + g)) & mask_from_slot(s);
            if (remMask != 0)
            {
                return m_aSlots + g + mask_get_lsb(remMask);
            }
            g += WIDTH;
        }

        T * pBase = m_aSlots + g;
        for (; g <= m_stMask; g += WIDTH, pBase += WIDTH)
        {
            group_mask_t mask = group_match_occupied(group_make(m_ai8Ctrl + g));
            if (mask != 0)
            {
                return pBase + mask_get_lsb(mask);
            }
        }
        return nullptr;
    }

    bool empty() const noexcept
    {
        return m_stSize == 0;
    }

    size_t size() const noexcept
    {
        return m_stSize;
    }

    size_t capacity() const noexcept
    {
        return m_aSlots == nullptr ? 0 : m_stMask + 1;
    }

    void clear() noexcept
    {
        if (m_aSlots != nullptr)
        {
            destroySlots();
            size_t const stCapacity = m_stMask + 1;
            ::memset(m_ai8Ctrl, EMPTY, stCapacity);
            m_stGrowthLeft = CapacityToGrowth(stCapacity);
        }
    }

    template <typename... Args>
    T * insert(Args&&... args)
    {
        if (m_stGrowthLeft <= 0) [[unlikely]]
        {
            if (!rehashSlow() && (m_aSlots == nullptr || m_stSize > m_stMask)) [[unlikely]]
            {
                return nullptr;
            }
        }

        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        int8_t const h2 = H2(hash);
        AlignedProbeSequence probe(H1(hash), m_stMask);
        size_t const i = findEmptyOrDeleted(probe);
        return insertInternal(i, h2, std::forward<Args>(args)...);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        int8_t const h2 = H2(hash);
        AlignedProbeSequence probe(H1(hash), m_stMask);
        size_t i = size_t(-1);

        do
        {
            size_t const g = probe.offset();
            group_info_t group = group_make(m_ai8Ctrl + g);
            group_mask_t match = group_match(group, h2);
            if (match != 0)
            {
                T * const pBase = m_aSlots + g;
                do
                {
                    T * const pScan = pBase + mask_get_lsb(match);
                    if (N::Match(pScan, static_cast<typename std::remove_reference<Args>::type const &>(args)...)) [[likely]]
                    {
                        N::OnConflict(pvCtx, pScan, std::forward<Args>(args)...);
                        return pScan;
                    }
                    match &= match - 1;
                }
                while (match != 0);
            }

            if (i == size_t(-1))
            {
                group_mask_t const avail = group_match_empty_or_deleted(group);
                if (avail != 0) [[likely]]
                {
                    i = g + mask_get_lsb(avail);
                }
            }

            if (group_match_empty(group) != 0) [[likely]]
            {
                break;
            }

            probe.next();
        }
        while (probe.step() <= m_stMask);

        if (m_stGrowthLeft <= 0) [[unlikely]]
        {
            if (rehashSlow()) [[likely]]
            {
                AlignedProbeSequence newProbe(H1(hash), m_stMask);
                i = findEmptyOrDeleted(newProbe);
            }
            else if (m_aSlots == nullptr || m_stSize > m_stMask) [[unlikely]]
            {
                return nullptr;
            }
        }

        return insertInternal(i, h2, std::forward<Args>(args)...);
    }

    void remove(T * pNode) noexcept
    {
        size_t const idx = static_cast<size_t>(pNode - m_aSlots);
        group_info_t group = group_make(m_ai8Ctrl + (idx & ~(WIDTH - 1)));
        removeInternal(group, idx, pNode);
    }

    template <typename... Args>
    bool erase(Args const &... args)
    {
        hash_code_t const hash = N::Hash(args...);
        int8_t const h2 = H2(hash);
        AlignedProbeSequence probe(H1(hash), m_stMask);

        do
        {
            size_t const g = probe.offset();
            group_info_t group = group_make(m_ai8Ctrl + g);
            group_mask_t match = group_match(group, h2);
            if (match != 0)
            {
                T * const pBase = m_aSlots + g;
                do
                {
                    size_t const s = mask_get_lsb(match);
                    T * const pScan = pBase + s;
                    if (N::Match(pScan, args...)) [[likely]]
                    {
                        removeInternal(group, g + s, pScan);
                        return true;
                    }
                    match &= match - 1;
                }
                while (match != 0);
            }

            if (group_match_empty(group) != 0) [[likely]]
            {
                return false;
            }

            probe.next();
        }
        while (probe.step() <= m_stMask);

        return false;
    }

    template <typename... Args>
    T * search(Args const &... args) const
    {
        hash_code_t const hash = N::Hash(args...);
        int8_t const h2 = H2(hash);
        AlignedProbeSequence probe(H1(hash), m_stMask);

        do
        {
            size_t const g = probe.offset();
            group_info_t group = group_make(m_ai8Ctrl + g);
            group_mask_t match = group_match(group, h2);
            if (match != 0)
            {
                T const * const pBase = m_aSlots + g;
                do
                {
                    T const * const pScan = pBase + mask_get_lsb(match);
                    if (N::Match(pScan, args...)) [[likely]]
                    {
                        return const_cast<T *>(pScan);
                    }
                    match &= match - 1;
                }
                while (match != 0);
            }

            if (group_match_empty(group) != 0) [[likely]]
            {
                return nullptr;
            }

            probe.next();
        }
        while (probe.step() <= m_stMask);

        return nullptr;
    }

private:
    SWISS_ALWAYS_INLINE void resetEmpty() noexcept
    {
        m_stSize = 0;
        m_stMask = 0;
        m_stGrowthLeft = 0;
        m_ai8Ctrl = const_cast<int8_t *>(s_ai8EmptyCtrl);
        m_aSlots = nullptr;
    }

    void destroySlots() noexcept
    {
        if (m_stSize > 0)
        {
            size_t stRem = m_stSize;
            T * pBase = m_aSlots;
            for (size_t g = 0; stRem > 0; g += WIDTH, pBase += WIDTH)
            {
                group_mask_t mask = group_match_occupied(group_make(m_ai8Ctrl + g));
                if (mask != 0)
                {
                    do
                    {
                        destroy(pBase + mask_get_lsb(mask));
                        mask &= mask - 1;
                        --stRem;
                    }
                    while (mask != 0);
                }
            }
            m_stSize = 0;
        }
    }

    bool init(size_t stCapacity) noexcept
    {
        static constexpr size_t SLOT_ALIGN = alignof(T);
        void * pvMem = g_oAllocator.allocate(stCapacity + (SLOT_ALIGN - 1) + stCapacity * sizeof(T));
        if (pvMem == nullptr) [[unlikely]]
        {
            return false;
        }

        m_stSize = 0;
        m_stMask = stCapacity - 1;
        m_stGrowthLeft = CapacityToGrowth(stCapacity);
        m_ai8Ctrl = static_cast<int8_t *>(pvMem);
        m_aSlots = reinterpret_cast<T *>((reinterpret_cast<uintptr_t>(m_ai8Ctrl + stCapacity) + (SLOT_ALIGN - 1)) & ~static_cast<uintptr_t>(SLOT_ALIGN - 1));
        ::memset(m_ai8Ctrl, EMPTY, stCapacity);
        return true;
    }

    template <typename... Args>
    SWISS_ALWAYS_INLINE T * insertInternal(size_t i, int8_t h2, Args&&... args)
    {
        T * const pNode = m_aSlots + i;
        construct<T>(pNode, std::forward<Args>(args)...);
        ++m_stSize;
        m_stGrowthLeft -= static_cast<ssize_t>(m_ai8Ctrl[i] == EMPTY);
        setCtrl(i, h2);
        return pNode;
    }

    SWISS_ALWAYS_INLINE void removeInternal(group_info_t group, size_t i, T * pNode)
    {
        destroy(pNode);
        --m_stSize;
        if (group_match_empty(group) != 0)
        {
            ++m_stGrowthLeft;
            setCtrl(i, EMPTY);
        }
        else
        {
            setCtrl(i, DELETED);
        }
    }

    SWISS_ALWAYS_INLINE void setCtrl(size_t i, int8_t h) noexcept
    {
        m_ai8Ctrl[i] = h;
    }

    SWISS_ALWAYS_INLINE size_t findEmptyOrDeleted(AlignedProbeSequence & probe) const noexcept
    {
        for (;;)
        {
            size_t const g = probe.offset();
            group_info_t group = group_make(m_ai8Ctrl + g);
            group_mask_t match = group_match_empty_or_deleted(group);
            if (match != 0) [[likely]]
            {
                return g + mask_get_lsb(match);
            }
            probe.next();
        }
    }

    SWISS_ALWAYS_INLINE size_t findEmpty(AlignedProbeSequence & probe) const noexcept
    {
        for (;;)
        {
            size_t const g = probe.offset();
            group_info_t group = group_make(m_ai8Ctrl + g);
            group_mask_t match = group_match_empty(group);
            if (match != 0) [[likely]]
            {
                return g + mask_get_lsb(match);
            }
            probe.next();
        }
    }

    SWISS_NOINLINE bool rehashSlow()
    {
        if (m_aSlots == nullptr)
        {
            return init(WIDTH);
        }

        size_t const stCapacity = m_stMask + 1;
        if (m_stSize <= stCapacity - (stCapacity >> 2))
        {
            rehashInPlace();
            return true;
        }

        size_t const stNewCapacity = stCapacity << 1;
        if (stNewCapacity > stCapacity && rehash(stNewCapacity))
        {
            return true;
        }

        if (static_cast<ssize_t>(m_stSize) < CapacityToGrowth(stCapacity) - m_stGrowthLeft)
        {
            rehashInPlace();
            return true;
        }
        return false;
    }

    void rehashInPlace() noexcept
    {
        size_t const stCapacity = m_stMask + 1;
        int8_t * const pCtrl = m_ai8Ctrl;
#if defined(SWISS_USE_SSE)
        __m128i const vZero   = _mm_setzero_si128();
        __m128i const vMask7E = _mm_set1_epi8(0x7E);
        __m128i const vEmpty  = _mm_set1_epi8(EMPTY);
        for (size_t g = 0; g < stCapacity; g += WIDTH)
        {
            __m128i ctrl  = _mm_load_si128(reinterpret_cast<__m128i const *>(pCtrl + g));
            __m128i isNeg = _mm_cmpgt_epi8(vZero, ctrl);
            __m128i res   = _mm_or_si128(_mm_andnot_si128(isNeg, vMask7E), vEmpty);
            _mm_store_si128(reinterpret_cast<__m128i *>(pCtrl + g), res);
        }
#else
        for (size_t i = 0; i < stCapacity; ++i)
        {
            pCtrl[i] = (pCtrl[i] >= 0) ? DELETED : EMPTY;
        }
#endif

        alignas(T) unsigned char tmpBuf[sizeof(T)];
        T * const pTmpSlot = reinterpret_cast<T *>(tmpBuf);
        for (size_t i = 0; i < stCapacity; ++i)
        {
            while (pCtrl[i] == DELETED)
            {
                T * const pCurNode = m_aSlots + i;
                hash_code_t const hash = N::Hash(static_cast<T const *>(pCurNode));
                int8_t const h2 = H2(hash);
                AlignedProbeSequence probe(H1(hash), m_stMask);
                size_t const newIdx = findEmptyOrDeleted(probe);

                if ((newIdx ^ i) < WIDTH)
                {
                    setCtrl(i, h2);
                    break;
                }

                T * const pTargetNode = m_aSlots + newIdx;
                if (pCtrl[newIdx] == EMPTY)
                {
                    setCtrl(newIdx, h2);
                    relocate(pTargetNode, pCurNode);
                    setCtrl(i, EMPTY);
                    break;
                }

                setCtrl(newIdx, h2);
                relocate(pTmpSlot, pTargetNode);
                relocate(pTargetNode, pCurNode);
                relocate(pCurNode, pTmpSlot);
            }
        }

        m_stGrowthLeft = CapacityToGrowth(stCapacity) - static_cast<ssize_t>(m_stSize);
    }

    bool rehash(size_t stNewCapacity)
    {
        int8_t * const pOldCtrl = m_ai8Ctrl;
        T * const pOldSlots = m_aSlots;
        size_t const stOldSize = m_stSize;

        if (!init(stNewCapacity)) [[unlikely]]
        {
            return false;
        }

        size_t stRem = stOldSize;
        for (size_t oldG = 0; stRem > 0; oldG += WIDTH)
        {
            group_info_t group = group_make(pOldCtrl + oldG);
            group_mask_t mask = group_match_occupied(group);
            if (mask != 0)
            {
                T * const pOldBase = pOldSlots + oldG;
                do
                {
                    size_t const oldS = mask_get_lsb(mask);
                    T * const pSrc = pOldBase + oldS;

                    hash_code_t const hash = N::Hash(static_cast<T const *>(pSrc));
                    int8_t const h2 = H2(hash);
                    AlignedProbeSequence probe(H1(hash), m_stMask);
                    size_t const newIdx = findEmpty(probe);

                    relocate(m_aSlots + newIdx, pSrc);
                    setCtrl(newIdx, h2);

                    mask &= mask - 1;
                    --stRem;
                }
                while (mask != 0);
            }
        }

        m_stSize = stOldSize;
        m_stGrowthLeft -= static_cast<ssize_t>(stOldSize);

        g_oAllocator.deallocate(pOldCtrl);
        return true;
    }

private:
    size_t m_stSize;
    size_t m_stMask;
    ssize_t m_stGrowthLeft;
    int8_t * m_ai8Ctrl;
    T * m_aSlots;
};