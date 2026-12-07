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
#define FLAT_USE_SSE
#include <emmintrin.h>
#if defined(__SSSE3__) || defined(__AVX__) || defined(__AVX2__)
#include <tmmintrin.h>
#endif
#elif defined(__ARM_NEON) && !defined(__CUDA_ARCH__) && defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define FLAT_USE_NEON
#include <arm_neon.h>
#endif

#include "Memory.h"

#if defined(__GNUC__) || defined(__clang__)
#define FLAT_ALWAYS_INLINE  inline __attribute__((always_inline))
#define FLAT_NOINLINE       __attribute__((noinline))
#define FLAT_PREFETCH(addr) __builtin_prefetch((addr), 0, 1)
#elif defined(_MSC_VER)
#define FLAT_ALWAYS_INLINE  __forceinline
#define FLAT_NOINLINE       __declspec(noinline)
#if defined(_M_X64) || defined(_M_IX86)
#define FLAT_PREFETCH(addr) _mm_prefetch(reinterpret_cast<char const *>(addr), _MM_HINT_T0)
#else
#define FLAT_PREFETCH(addr) ((void)0)
#endif
#else
#define FLAT_ALWAYS_INLINE  inline
#define FLAT_NOINLINE
#define FLAT_PREFETCH(addr) ((void)0)
#endif

template <typename T, typename N = T>
class SimdFlatTable
{
    using hash_code_t = std::decay_t<decltype(N::Hash(std::declval<T const *>()))>;
    using ssize_t = std::make_signed_t<size_t>;

    static constexpr int8_t EMPTY   = -128; // 0b10000000 (0x80)
    static constexpr int8_t DELETED = -2;   // 0b11111110 (0xFE)

    struct OverflowMeta
    {
#ifdef FLAT_COMPACT_OVERFLOW
        uint8_t m_u8Data;

        static FLAT_ALWAYS_INLINE uint8_t Bit(hash_code_t hash) noexcept
        {
            return static_cast<uint8_t>(0x10U << ((static_cast<size_t>(hash) >> 24) & 3U));
        }

        FLAT_ALWAYS_INLINE bool hasOverflow(hash_code_t hash) const noexcept
        {
#if defined(__GNUC__) || defined(__clang__)
            hash_code_t h = hash;
            __asm__("" : "+r"(h));
            return (m_u8Data & Bit(h)) != 0;
#else
            return (m_u8Data & Bit(hash)) != 0;
#endif
        }

        FLAT_ALWAYS_INLINE void incOverflowBit(uint8_t bit) noexcept
        {
            uint8_t const d = m_u8Data;
            m_u8Data = static_cast<uint8_t>((d | bit) + ((d & 0x0FU) < 0x0FU));
        }

        FLAT_ALWAYS_INLINE void incOverflow(hash_code_t hash) noexcept
        {
            incOverflowBit(Bit(hash));
        }

        FLAT_ALWAYS_INLINE void decOverflow() noexcept
        {
            uint8_t const d = m_u8Data;
            uint8_t const c = d & 0x0FU;
            if (c > 0U && c < 0x0FU) [[likely]]
            {
                m_u8Data = (c == 1U) ? 0U : static_cast<uint8_t>(d - 1U);
            }
        }
#else
        uint8_t m_u8Mask;
        uint8_t m_u8Count;

        static FLAT_ALWAYS_INLINE uint8_t Bit(hash_code_t hash) noexcept
        {
            return static_cast<uint8_t>(1U << ((static_cast<size_t>(hash) >> 24) & 7U));
        }

        FLAT_ALWAYS_INLINE bool hasOverflow(hash_code_t hash) const noexcept
        {
#if defined(__GNUC__) || defined(__clang__)
            hash_code_t h = hash;
            __asm__("" : "+r"(h));
            return (m_u8Mask & Bit(h)) != 0;
#else
            return (m_u8Mask & Bit(hash)) != 0;
#endif
        }

        FLAT_ALWAYS_INLINE void incOverflowBit(uint8_t bit) noexcept
        {
            m_u8Mask |= bit;
            m_u8Count = static_cast<uint8_t>(m_u8Count + (m_u8Count < 0xFFU));
        }

        FLAT_ALWAYS_INLINE void incOverflow(hash_code_t hash) noexcept
        {
            incOverflowBit(Bit(hash));
        }

        FLAT_ALWAYS_INLINE void decOverflow() noexcept
        {
            uint8_t const c = m_u8Count;
            if (c > 0U && c < 0xFFU) [[likely]]
            {
                m_u8Count = static_cast<uint8_t>(c - 1U);
                if (c == 1U)
                {
                    m_u8Mask = 0U;
                }
            }
        }
#endif
    };

    static FLAT_ALWAYS_INLINE size_t ctz32(uint32_t m) noexcept
    {
#if defined(_MSC_VER)
        unsigned long idx;
        _BitScanForward(&idx, m);
        return static_cast<size_t>(idx);
#else
        return static_cast<size_t>(__builtin_ctz(m));
#endif
    }

    static FLAT_ALWAYS_INLINE size_t ctz64(uint64_t m) noexcept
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

#if defined(FLAT_USE_SSE)
    static constexpr size_t   WIDTH = 16;
    static constexpr size_t   WIDTH_SHIFT = 4;
    static constexpr uint32_t SLOT_MASK = 0xFFFFU;

    using group_mask_t = uint32_t;
    using group_info_t = __m128i;

    static FLAT_ALWAYS_INLINE size_t mask_get_lsb(group_mask_t m) noexcept
    {
        return ctz32(m);
    }

    static FLAT_ALWAYS_INLINE group_mask_t mask_from_slot(size_t s) noexcept
    {
        return (~0U << s) & SLOT_MASK;
    }

    static FLAT_ALWAYS_INLINE group_info_t group_make(int8_t const * c) noexcept
    {
        return _mm_load_si128(reinterpret_cast<__m128i const *>(c));
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match(group_info_t ctrl, int8_t h2) noexcept
    {
        __m128i match = _mm_set1_epi8(h2);
        return static_cast<group_mask_t>(_mm_movemask_epi8(_mm_cmpeq_epi8(ctrl, match)));
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match_empty(group_info_t ctrl) noexcept
    {
#ifdef FLAT_8BIT_FINGERPRINT
#if defined(__SSSE3__) || defined(__AVX__) || defined(__AVX2__)
        return static_cast<group_mask_t>(_mm_movemask_epi8(_mm_sign_epi8(ctrl, ctrl)));
#else
        return group_match(ctrl, EMPTY);
#endif
#else
        return static_cast<group_mask_t>(_mm_movemask_epi8(ctrl));
#endif
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match_occupied(group_info_t ctrl) noexcept
    {
        return group_match_empty(ctrl) ^ SLOT_MASK;
    }

#elif defined(FLAT_USE_NEON)
    static constexpr size_t   WIDTH = 16;
    static constexpr size_t   WIDTH_SHIFT = 4;
    static constexpr uint64_t SLOT_MASK = 0x8888888888888888ULL;

    using group_mask_t = uint64_t;
    using group_info_t = uint8x16_t;

    static FLAT_ALWAYS_INLINE size_t mask_get_lsb(group_mask_t m) noexcept
    {
        return ctz64(m) >> 2;
    }

    static FLAT_ALWAYS_INLINE group_mask_t mask_from_slot(size_t s) noexcept
    {
        return (~0ULL << (s << 2)) & SLOT_MASK;
    }

    static FLAT_ALWAYS_INLINE group_info_t group_make(int8_t const * c) noexcept
    {
        return vld1q_u8(reinterpret_cast<uint8_t const *>(c));
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match(group_info_t ctrl, int8_t h2) noexcept
    {
        uint8x16_t cmp = vceqq_u8(ctrl, vdupq_n_u8(static_cast<uint8_t>(h2)));
        uint64_t mask = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(cmp), 4)), 0);
        return mask & SLOT_MASK;
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match_empty(group_info_t ctrl) noexcept
    {
#ifdef FLAT_8BIT_FINGERPRINT
        return group_match(ctrl, EMPTY);
#else
        int8x16_t sctrl = vreinterpretq_s8_u8(ctrl);
        uint8x16_t cmp = vcltq_s8(sctrl, vdupq_n_s8(0));
        uint64_t mask = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(cmp), 4)), 0);
        return mask & SLOT_MASK;
#endif
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match_occupied(group_info_t ctrl) noexcept
    {
#ifdef FLAT_8BIT_FINGERPRINT
        return group_match_empty(ctrl) ^ SLOT_MASK;
#else
        int8x16_t sctrl = vreinterpretq_s8_u8(ctrl);
        uint8x16_t cmp = vcgeq_s8(sctrl, vdupq_n_s8(0));
        uint64_t mask = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(cmp), 4)), 0);
        return mask & SLOT_MASK;
#endif
    }

#else
    static constexpr size_t   WIDTH = 8;
    static constexpr size_t   WIDTH_SHIFT = 3;
    static constexpr uint64_t SLOT_MASK = 0x8080808080808080ULL;

    using group_mask_t = uint64_t;
    using group_info_t = uint64_t;

    static FLAT_ALWAYS_INLINE size_t mask_get_lsb(group_mask_t m) noexcept
    {
        return ctz64(m) >> 3;
    }

    static FLAT_ALWAYS_INLINE group_mask_t mask_from_slot(size_t s) noexcept
    {
        return (~0ULL << (s << 3)) & SLOT_MASK;
    }

    static FLAT_ALWAYS_INLINE group_info_t group_make(int8_t const * c) noexcept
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

    static FLAT_ALWAYS_INLINE group_mask_t group_match(group_info_t w, int8_t h2) noexcept
    {
        uint64_t cmp = w ^ (0x0101010101010101ULL * static_cast<uint8_t>(h2));
        return ~(((cmp & 0x7F7F7F7F7F7F7F7FULL) + 0x7F7F7F7F7F7F7F7FULL) | cmp | 0x7F7F7F7F7F7F7F7FULL);
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match_empty(group_info_t w) noexcept
    {
#ifdef FLAT_8BIT_FINGERPRINT
        return w & ~((w & 0x7F7F7F7F7F7F7F7FULL) + 0x7F7F7F7F7F7F7F7FULL) & SLOT_MASK;
#else
        return w & SLOT_MASK;
#endif
    }

    static FLAT_ALWAYS_INLINE group_mask_t group_match_occupied(group_info_t w) noexcept
    {
        return group_match_empty(w) ^ SLOT_MASK;
    }
#endif

    alignas(WIDTH) static constexpr int8_t s_ai8EmptyCtrl[WIDTH] = {
        EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY,
#if defined(FLAT_USE_SSE) || defined(FLAT_USE_NEON)
        EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY,
#endif
    };
    static constexpr OverflowMeta s_oEmptyOverflow = {};

    static FLAT_ALWAYS_INLINE size_t H1(hash_code_t hash) noexcept
    {
        using uhash_t = std::make_unsigned_t<hash_code_t>;
#ifdef FLAT_8BIT_FINGERPRINT
        return static_cast<size_t>(static_cast<uhash_t>(hash)) >> (8 - WIDTH_SHIFT);
#else 
        return static_cast<size_t>(static_cast<uhash_t>(hash)) >> (7 - WIDTH_SHIFT);
#endif
    }

    static FLAT_ALWAYS_INLINE int8_t H2(hash_code_t hash) noexcept
    {
#ifdef FLAT_8BIT_FINGERPRINT
        int8_t const h2 = static_cast<int8_t>(hash);
        return (h2 == EMPTY || h2 == DELETED) ? static_cast<int8_t>(0) : h2;
#else 
        return static_cast<int8_t>(hash & 0x7F);
#endif
    }

    static constexpr ssize_t CapacityToGrowth(size_t stCapacity) noexcept
    {
        return static_cast<ssize_t>(stCapacity - (stCapacity >> 3));
    }

    class AlignedProbeSequence
    {
    public:
        FLAT_ALWAYS_INLINE AlignedProbeSequence(size_t h1, size_t mask) noexcept
            : m_stMask(mask)
            , m_stOffset(h1 & mask & ~(WIDTH - 1))
            , m_stStep(0)
        {
        }

        FLAT_ALWAYS_INLINE size_t offset() const noexcept { return m_stOffset; }
        FLAT_ALWAYS_INLINE size_t step() const noexcept   { return m_stStep; }

        FLAT_ALWAYS_INLINE void next() noexcept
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
    SimdFlatTable(SimdFlatTable const & other) = delete;
    SimdFlatTable & operator=(SimdFlatTable const & other) = delete;

    SimdFlatTable(SimdFlatTable && other) noexcept
        : m_stSize(other.m_stSize)
        , m_stMask(other.m_stMask)
        , m_stGrowthLeft(other.m_stGrowthLeft)
        , m_ai8Ctrl(other.m_ai8Ctrl)
        , m_pOverflow(other.m_pOverflow)
        , m_aSlots(other.m_aSlots)
    {
        other.resetEmpty();
    }

    SimdFlatTable & operator=(SimdFlatTable && other) noexcept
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
            m_pOverflow = other.m_pOverflow;
            m_aSlots = other.m_aSlots;

            other.resetEmpty();
        }
        return *this;
    }

    explicit SimdFlatTable(size_t stCapacity = 64) noexcept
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

    ~SimdFlatTable() noexcept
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
            if (m_ai8Ctrl[i] != EMPTY) [[likely]]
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
            ::memset(m_pOverflow, 0, (stCapacity >> WIDTH_SHIFT) * sizeof(OverflowMeta));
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
        size_t const i = findEmptyAndIncOverflow(probe, OverflowMeta::Bit(hash));
        return insertInternal(i, h2, std::forward<Args>(args)...);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        hash_code_t const hash = N::Hash(static_cast<typename std::remove_reference<Args>::type const &>(args)...);
        int8_t const h2 = H2(hash);
        size_t const h1 = H1(hash);
        AlignedProbeSequence probe(h1, m_stMask);
        size_t const homeG = probe.offset();
        size_t i = size_t(-1);
        size_t g;
        do
        {
            g = probe.offset();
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
                group_mask_t const avail = group_match_empty(group);
                if (avail != 0) [[likely]]
                {
                    i = g + mask_get_lsb(avail);
                }
            }

            if (!m_pOverflow[g >> WIDTH_SHIFT].hasOverflow(hash)) [[likely]]
            {
                break;
            }

            probe.next();
        }
        while (probe.step() <= m_stMask);

        uint8_t const ovfBit = OverflowMeta::Bit(hash);
        if (m_stGrowthLeft <= 0) [[unlikely]]
        {
            if (rehashSlow()) [[likely]]
            {
                AlignedProbeSequence newProbe(h1, m_stMask);
                i = findEmptyAndIncOverflow(newProbe, ovfBit);
            }
            else if (m_aSlots == nullptr || m_stSize > m_stMask) [[unlikely]]
            {
                return nullptr;
            }
            else if (i == size_t(-1)) [[unlikely]]
            {
                goto label_continue_find_empty;
            }
            else
            {
                goto label_mark_found_path;
            }
        }
        else if (i == size_t(-1)) [[unlikely]]
        {
label_continue_find_empty:
            if (probe.step() != 0) [[unlikely]]
            {
                incOverflowAlongPath(h1, homeG, g, ovfBit);
            }
            m_pOverflow[g >> WIDTH_SHIFT].incOverflowBit(ovfBit);
            probe.next();
            i = findEmptyAndIncOverflow(probe, ovfBit);
        }
        else
        {
label_mark_found_path:
            size_t const targetG = i & ~(WIDTH - 1);
            if (homeG != targetG) [[unlikely]]
            {
                incOverflowAlongPath(h1, homeG, targetG, ovfBit);
            }
        }

        return insertInternal(i, h2, std::forward<Args>(args)...);
    }

    void remove(T * pNode) noexcept
    {
        size_t const idx = static_cast<size_t>(pNode - m_aSlots);
        hash_code_t const hash = N::Hash(static_cast<T const *>(pNode));
        size_t const h1 = H1(hash);
        size_t const homeG = h1 & m_stMask & ~(WIDTH - 1);
        size_t const targetG = idx & ~(WIDTH - 1);
        if (homeG != targetG) [[unlikely]]
        {
            decOverflowAlongPath(h1, homeG, targetG);
        }
        removeSlotOnly(idx, pNode);
    }

    template <typename... Args>
    bool erase(Args const &... args)
    {
        hash_code_t const hash = N::Hash(args...);
        int8_t const h2 = H2(hash);
        size_t const h1 = H1(hash);
        AlignedProbeSequence probe(h1, m_stMask);
        size_t const homeG = probe.offset();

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
                        if (probe.step() != 0) [[unlikely]]
                        {
                            decOverflowAlongPath(h1, homeG, g);
                        }
                        removeSlotOnly(g + s, pScan);
                        return true;
                    }
                    match &= match - 1;
                }
                while (match != 0);
            }

            if (!m_pOverflow[g >> WIDTH_SHIFT].hasOverflow(hash)) [[likely]]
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

            if (!m_pOverflow[g >> WIDTH_SHIFT].hasOverflow(hash)) [[likely]]
            {
                return nullptr;
            }

            probe.next();
        }
        while (probe.step() <= m_stMask);

        return nullptr;
    }

private:
    FLAT_ALWAYS_INLINE void resetEmpty() noexcept
    {
        m_stSize = 0;
        m_stMask = 0;
        m_stGrowthLeft = 0;
        m_ai8Ctrl = const_cast<int8_t *>(s_ai8EmptyCtrl);
        m_pOverflow = const_cast<OverflowMeta *>(&s_oEmptyOverflow);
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
        static constexpr size_t OVERFLOW_ALIGN = alignof(OverflowMeta);
        static constexpr size_t SLOT_ALIGN = alignof(T);
        size_t const stGroupCount = stCapacity >> WIDTH_SHIFT;
        size_t const stOvfOffset  = (stCapacity + (OVERFLOW_ALIGN - 1)) & ~(OVERFLOW_ALIGN - 1);
        size_t const stMetaBytes  = stOvfOffset + stGroupCount * sizeof(OverflowMeta);
        void * pvMem = g_oAllocator.allocate(stMetaBytes + (SLOT_ALIGN - 1) + stCapacity * sizeof(T));
        if (pvMem == nullptr) [[unlikely]]
        {
            return false;
        }

        m_stSize = 0;
        m_stMask = stCapacity - 1;
        m_stGrowthLeft = CapacityToGrowth(stCapacity);
        m_ai8Ctrl = static_cast<int8_t *>(pvMem);
        m_pOverflow = reinterpret_cast<OverflowMeta *>(m_ai8Ctrl + stOvfOffset);
        m_aSlots = reinterpret_cast<T *>((reinterpret_cast<uintptr_t>(m_ai8Ctrl) + stMetaBytes + (SLOT_ALIGN - 1)) & ~static_cast<uintptr_t>(SLOT_ALIGN - 1));
        ::memset(m_ai8Ctrl, EMPTY, stCapacity);
        ::memset(m_pOverflow, 0, stGroupCount * sizeof(OverflowMeta));
        return true;
    }

    template <typename... Args>
    FLAT_ALWAYS_INLINE T * insertInternal(size_t i, int8_t h2, Args&&... args)
    {
        T * const pNode = m_aSlots + i;
        construct<T>(pNode, std::forward<Args>(args)...);
        ++m_stSize;
        --m_stGrowthLeft;
        setCtrl(i, h2);
        return pNode;
    }

    FLAT_ALWAYS_INLINE void removeSlotOnly(size_t i, T * pNode) noexcept
    {
        destroy(pNode);
        --m_stSize;
        ++m_stGrowthLeft;
        setCtrl(i, EMPTY);
    }

    FLAT_ALWAYS_INLINE void setCtrl(size_t i, int8_t h) noexcept
    {
        m_ai8Ctrl[i] = h;
    }

    FLAT_ALWAYS_INLINE void incOverflowAlongPath(size_t h1, size_t homeG, size_t targetG, uint8_t ovfBit) noexcept
    {
        if (((homeG + WIDTH) & m_stMask) == targetG) [[likely]]
        {
            m_pOverflow[homeG >> WIDTH_SHIFT].incOverflowBit(ovfBit);
        }
        else
        {
            AlignedProbeSequence probe(h1, m_stMask);
            do
            {
                size_t const g = probe.offset();
                if (g == targetG)
                {
                    break;
                }
                m_pOverflow[g >> WIDTH_SHIFT].incOverflowBit(ovfBit);
                probe.next();
            }
            while (probe.step() <= m_stMask);
        }
    }

    FLAT_ALWAYS_INLINE void decOverflowAlongPath(size_t h1, size_t homeG, size_t targetG) noexcept
    {
        if (((homeG + WIDTH) & m_stMask) == targetG) [[likely]]
        {
            m_pOverflow[homeG >> WIDTH_SHIFT].decOverflow();
        }
        else
        {
            AlignedProbeSequence probe(h1, m_stMask);
            do
            {
                size_t const g = probe.offset();
                if (g == targetG)
                {
                    break;
                }
                m_pOverflow[g >> WIDTH_SHIFT].decOverflow();
                probe.next();
            }
            while (probe.step() <= m_stMask);
        }
    }

    FLAT_ALWAYS_INLINE size_t findEmptyAndIncOverflow(AlignedProbeSequence & probe, uint8_t ovfBit) noexcept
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
            m_pOverflow[g >> WIDTH_SHIFT].incOverflowBit(ovfBit);
            probe.next();
        }
    }

    FLAT_ALWAYS_INLINE size_t findEmptyOrDeletedAndIncOverflow(AlignedProbeSequence & probe, uint8_t ovfBit) noexcept
    {
        for (;;)
        {
            size_t const g = probe.offset();
            group_info_t group = group_make(m_ai8Ctrl + g);
#ifdef FLAT_8BIT_FINGERPRINT
            group_mask_t match = group_match(group, EMPTY) | group_match(group, DELETED);
#else
            group_mask_t match = group_match_empty(group);
#endif
            if (match != 0) [[likely]]
            {
                return g + mask_get_lsb(match);
            }
            m_pOverflow[g >> WIDTH_SHIFT].incOverflowBit(ovfBit);
            probe.next();
        }
    }

    FLAT_NOINLINE bool rehashSlow()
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
        ::memset(m_pOverflow, 0, (stCapacity >> WIDTH_SHIFT) * sizeof(OverflowMeta));

        int8_t * const pCtrl = m_ai8Ctrl;
#if defined(FLAT_USE_SSE)
        __m128i const vEmpty  = _mm_set1_epi8(EMPTY);
        __m128i const vMask7E = _mm_set1_epi8(0x7E);
        for (size_t g = 0; g < stCapacity; g += WIDTH)
        {
            __m128i ctrl    = _mm_load_si128(reinterpret_cast<__m128i const *>(pCtrl + g));
            __m128i isEmpty = _mm_cmpeq_epi8(ctrl, vEmpty);
            __m128i res     = _mm_or_si128(_mm_andnot_si128(isEmpty, vMask7E), vEmpty);
            _mm_store_si128(reinterpret_cast<__m128i *>(pCtrl + g), res);
        }
#elif defined(FLAT_USE_NEON)
        uint8x16_t const vEmpty  = vdupq_n_u8(static_cast<uint8_t>(EMPTY));
        uint8x16_t const vMask7E = vdupq_n_u8(0x7EU);
        for (size_t g = 0; g < stCapacity; g += WIDTH)
        {
            uint8x16_t ctrl    = vld1q_u8(reinterpret_cast<uint8_t const *>(pCtrl + g));
            uint8x16_t isEmpty = vceqq_u8(ctrl, vEmpty);
            uint8x16_t res     = vorrq_u8(vbicq_u8(vMask7E, isEmpty), vEmpty);
            vst1q_u8(reinterpret_cast<uint8_t *>(pCtrl + g), res);
        }
#else
        for (size_t i = 0; i < stCapacity; ++i)
        {
            pCtrl[i] = (pCtrl[i] != EMPTY) ? DELETED : EMPTY;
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
                size_t const newIdx = findEmptyOrDeletedAndIncOverflow(probe, OverflowMeta::Bit(hash));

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
                    size_t const newIdx = findEmptyAndIncOverflow(probe, OverflowMeta::Bit(hash));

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
    OverflowMeta * m_pOverflow;
    T * m_aSlots;
};