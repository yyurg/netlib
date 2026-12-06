#pragma once

#include <assert.h>      // assert
#include <stddef.h>      // size_t
#include <stdint.h>      // uint8_t, uint16_t, size_t, uint64_t
#include <string.h>      // ::memset, ::memcpy
#include <type_traits>   // std::decay_t, std::declval, std::is_signed_v, std::make_unsigned_t
#include <utility>       // std::forward

#if defined(_MSC_VER)
#include <intrin.h>
#endif

#include "Memory.h"

#if defined(__GNUC__) || defined(__clang__)
#define RADIX_ALWAYS_INLINE inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define RADIX_ALWAYS_INLINE __forceinline
#else
#define RADIX_ALWAYS_INLINE inline
#endif

template <typename T, typename N = T, size_t LEAF_CAP = 16>
class RadixTree
{
    static_assert(LEAF_CAP >= 4 && (LEAF_CAP % 2 == 0), "LEAF_CAP must be an even number >= 4");

    using raw_key_t = std::decay_t<decltype(N::Key(std::declval<T const *>()))>;
    using ukey_t = std::make_unsigned_t<raw_key_t>;

    static constexpr size_t   KEY_BYTES = sizeof(ukey_t);
    static constexpr size_t INVALID_IDX = ~size_t(0);
    static constexpr size_t LEAF_BIT = 0x80000000U;
    static constexpr size_t IDX_MASK = 0x7FFFFFFFU;

    static RADIX_ALWAYS_INLINE ukey_t EncodeKey(raw_key_t k) noexcept
    {
        ukey_t u = static_cast<ukey_t>(k);
        if (std::is_signed_v<raw_key_t>)
        {
            constexpr ukey_t SIGN_BIT = ukey_t(1) << (sizeof(ukey_t) * 8 - 1);
            u ^= SIGN_BIT;
        }
        return u;
    }

    template <typename Arg>
        requires requires(Arg const & a) { N::Key(&a); }
    static RADIX_ALWAYS_INLINE raw_key_t ExtractRawKey(Arg const & a) noexcept
    {
        return N::Key(&a);
    }

    template <typename Arg>
        requires (!requires(Arg const & a) { N::Key(&a); } && requires(Arg const & a) { N::Key(a); })
    static RADIX_ALWAYS_INLINE raw_key_t ExtractRawKey(Arg const & a) noexcept
    {
        return N::Key(a);
    }

    template <typename Arg>
        requires (!requires(Arg const & a) { N::Key(&a); } && !requires(Arg const & a) { N::Key(a); })
    static RADIX_ALWAYS_INLINE raw_key_t ExtractRawKey(Arg const & a) noexcept
    {
        return static_cast<raw_key_t>(a);
    }

    static RADIX_ALWAYS_INLINE uint8_t GetByte(ukey_t u, size_t level) noexcept
    {
        size_t const shift = (KEY_BYTES - 1 - level) * 8;
        return static_cast<uint8_t>((u >> shift) & 0xFFU);
    }

    static RADIX_ALWAYS_INLINE size_t ctz64(uint64_t m) noexcept
    {
#if defined(_MSC_VER)
        unsigned long idx;
        _BitScanForward64(&idx, m);
        return static_cast<size_t>(idx);
#else
        return static_cast<size_t>(__builtin_ctzll(m));
#endif
    }

    static RADIX_ALWAYS_INLINE size_t clz64(uint64_t m) noexcept
    {
#if defined(_MSC_VER)
        unsigned long idx;
        _BitScanReverse64(&idx, m);
        return static_cast<size_t>(63 - idx);
#else
        return static_cast<size_t>(__builtin_clzll(m));
#endif
    }

    struct InternalNode
    {
        uint64_t m_au64Bitmap[4];
        size_t m_au32Children[256];
        size_t m_stParent;
        uint16_t m_st16Count;
        uint8_t  m_st8ByteInParent;
        uint8_t  m_st8Pad;

        RADIX_ALWAYS_INLINE bool hasChild(uint8_t b) const noexcept
        {
            return (m_au64Bitmap[b >> 6] & (1ULL << (b & 63))) != 0;
        }

        RADIX_ALWAYS_INLINE void setChild(uint8_t b, size_t uChild) noexcept
        {
            uint64_t const bit = 1ULL << (b & 63);
            if ((m_au64Bitmap[b >> 6] & bit) == 0)
            {
                m_au64Bitmap[b >> 6] |= bit;
                ++m_st16Count;
            }
            m_au32Children[b] = uChild;
        }

        RADIX_ALWAYS_INLINE void clearChild(uint8_t b) noexcept
        {
            uint64_t const bit = 1ULL << (b & 63);
            if ((m_au64Bitmap[b >> 6] & bit) != 0)
            {
                m_au64Bitmap[b >> 6] &= ~bit;
                m_au32Children[b] = INVALID_IDX;
                --m_st16Count;
            }
        }

        RADIX_ALWAYS_INLINE int nextBranch(size_t startByte) const noexcept
        {
            if (startByte >= 256)
            {
                return -1;
            }
            size_t w = startByte >> 6;
            uint64_t mask = m_au64Bitmap[w] & (~0ULL << (startByte & 63));
            if (mask != 0)
            {
                return static_cast<int>((w << 6) + ctz64(mask));
            }
            for (++w; w < 4; ++w)
            {
                if (m_au64Bitmap[w] != 0)
                {
                    return static_cast<int>((w << 6) + ctz64(m_au64Bitmap[w]));
                }
            }
            return -1;
        }

        RADIX_ALWAYS_INLINE int prevBranch(int startByte) const noexcept
        {
            if (startByte < 0)
            {
                return -1;
            }
            int w = startByte >> 6;
            size_t bit = static_cast<size_t>(startByte & 63);
            uint64_t mask = m_au64Bitmap[w] & (bit == 63 ? ~0ULL : ((1ULL << (bit + 1)) - 1ULL));
            if (mask != 0)
            {
                return (w << 6) + static_cast<int>(63U - clz64(mask));
            }
            for (--w; w >= 0; --w)
            {
                if (m_au64Bitmap[w] != 0)
                {
                    return (w << 6) + static_cast<int>(63U - clz64(m_au64Bitmap[w]));
                }
            }
            return -1;
        }
    };

    struct LeafNode
    {
        size_t m_stParent;
        size_t m_stPrev;
        size_t m_stNext;
        size_t m_stBucketHead;
        uint16_t m_st16Count;
        uint8_t  m_st8ByteInParent;
        uint8_t  m_st8IsBucketHead;
        ukey_t   m_aUKeys[LEAF_CAP];
        alignas(T) unsigned char m_aStorage[LEAF_CAP * sizeof(T)];

        RADIX_ALWAYS_INLINE T * slots() noexcept
        {
            return reinterpret_cast<T *>(m_aStorage);
        }

        RADIX_ALWAYS_INLINE T const * slots() const noexcept
        {
            return reinterpret_cast<T const *>(m_aStorage);
        }
    };

    static constexpr size_t RADIX_LEVELS = KEY_BYTES > 1 ? (KEY_BYTES - 1) : 1;

public:
    RadixTree(RadixTree const & other) = delete;
    RadixTree & operator=(RadixTree const & other) = delete;

    RadixTree(RadixTree && other) noexcept
        : m_pInternals(other.m_pInternals)
        , m_pLeaves(other.m_pLeaves)
        , m_stSize(other.m_stSize)
        , m_stRoot(other.m_stRoot)
        , m_stHeadLeaf(other.m_stHeadLeaf)
        , m_stTailLeaf(other.m_stTailLeaf)
        , m_stInternalCount(other.m_stInternalCount)
        , m_stInternalCap(other.m_stInternalCap)
        , m_stFreeInternal(other.m_stFreeInternal)
        , m_stLeafCount(other.m_stLeafCount)
        , m_stLeafCap(other.m_stLeafCap)
        , m_stFreeLeaf(other.m_stFreeLeaf)
    {
        other.m_pInternals = nullptr;
        other.m_pLeaves = nullptr;
        other.m_stSize = 0;
        other.m_stRoot = INVALID_IDX;
        other.m_stHeadLeaf = INVALID_IDX;
        other.m_stTailLeaf = INVALID_IDX;
        other.m_stInternalCount = 0;
        other.m_stInternalCap = 0;
        other.m_stFreeInternal = INVALID_IDX;
        other.m_stLeafCount = 0;
        other.m_stLeafCap = 0;
        other.m_stFreeLeaf = INVALID_IDX;
    }

    RadixTree & operator=(RadixTree && other) noexcept
    {
        if (this != &other)
        {
            clear();
            if (m_pInternals != nullptr)
            {
                g_oAllocator.deallocate(m_pInternals);
            }
            if (m_pLeaves != nullptr)
            {
                g_oAllocator.deallocate(m_pLeaves);
            }

            m_pInternals = other.m_pInternals;
            m_pLeaves = other.m_pLeaves;
            m_stSize = other.m_stSize;
            m_stRoot = other.m_stRoot;
            m_stHeadLeaf = other.m_stHeadLeaf;
            m_stTailLeaf = other.m_stTailLeaf;
            m_stInternalCount = other.m_stInternalCount;
            m_stInternalCap = other.m_stInternalCap;
            m_stFreeInternal = other.m_stFreeInternal;
            m_stLeafCount = other.m_stLeafCount;
            m_stLeafCap = other.m_stLeafCap;
            m_stFreeLeaf = other.m_stFreeLeaf;

            other.m_pInternals = nullptr;
            other.m_pLeaves = nullptr;
            other.m_stSize = 0;
            other.m_stRoot = INVALID_IDX;
            other.m_stHeadLeaf = INVALID_IDX;
            other.m_stTailLeaf = INVALID_IDX;
            other.m_stInternalCount = 0;
            other.m_stInternalCap = 0;
            other.m_stFreeInternal = INVALID_IDX;
            other.m_stLeafCount = 0;
            other.m_stLeafCap = 0;
            other.m_stFreeLeaf = INVALID_IDX;
        }
        return *this;
    }

    explicit RadixTree(size_t stExpectedElements = 64)
    {
        if (stExpectedElements < 64)
        {
            stExpectedElements = 64;
        }
        size_t uInitLeaves = static_cast<size_t>((stExpectedElements + LEAF_CAP - 1) / LEAF_CAP + 4);
        size_t uInitInternals = uInitLeaves / 4 + 16;

        m_pInternals = static_cast<InternalNode *>(g_oAllocator.allocate(uInitInternals * sizeof(InternalNode)));
        m_pLeaves = static_cast<LeafNode *>(g_oAllocator.allocate(uInitLeaves * sizeof(LeafNode)));
        assert(m_pInternals != nullptr && m_pLeaves != nullptr);

        m_stInternalCap = uInitInternals;
        m_stLeafCap = uInitLeaves;
    }

    ~RadixTree() noexcept
    {
        clear();
        if (m_pInternals != nullptr)
        {
            g_oAllocator.deallocate(m_pInternals);
            m_pInternals = nullptr;
        }
        if (m_pLeaves != nullptr)
        {
            g_oAllocator.deallocate(m_pLeaves);
            m_pLeaves = nullptr;
        }
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return m_stHeadLeaf != INVALID_IDX ? m_pLeaves[m_stHeadLeaf].slots() : nullptr;
    }

    T * tail() const noexcept
    {
        if (m_stTailLeaf == INVALID_IDX)
        {
            return nullptr;
        }
        LeafNode & leaf = m_pLeaves[m_stTailLeaf];
        return leaf.slots() + (leaf.m_st16Count - 1);
    }

    T * min() const noexcept
    {
        return head();
    }

    T * max() const noexcept
    {
        return tail();
    }

    T * forward(T const * pScan) const noexcept
    {
        size_t uLeaf = 0, uSlot = 0;
        ptrToLocation(pScan, uLeaf, uSlot);
        LeafNode & leaf = m_pLeaves[uLeaf];
        if (uSlot + 1 < leaf.m_st16Count) [[likely]]
        {
            return leaf.slots() + (uSlot + 1);
        }
        size_t const uNext = leaf.m_stNext;
        return uNext != INVALID_IDX ? m_pLeaves[uNext].slots() : nullptr;
    }

    T * backward(T const * pScan) const noexcept
    {
        size_t uLeaf = 0, uSlot = 0;
        ptrToLocation(pScan, uLeaf, uSlot);
        if (uSlot > 0) [[likely]]
        {
            return m_pLeaves[uLeaf].slots() + (uSlot - 1);
        }
        size_t const uPrev = m_pLeaves[uLeaf].m_stPrev;
        if (uPrev == INVALID_IDX)
        {
            return nullptr;
        }
        LeafNode & prevLeaf = m_pLeaves[uPrev];
        return prevLeaf.slots() + (prevLeaf.m_st16Count - 1);
    }

    bool empty() const noexcept
    {
        return m_stSize == 0;
    }

    size_t size() const noexcept
    {
        return m_stSize;
    }

    void clear() noexcept
    {
        if (m_stSize > 0)
        {
            size_t uCur = m_stHeadLeaf;
            while (uCur != INVALID_IDX)
            {
                LeafNode & leaf = m_pLeaves[uCur];
                T * pSlots = leaf.slots();
                for (uint16_t i = 0; i < leaf.m_st16Count; ++i)
                {
                    destroy(pSlots + i);
                }
                uCur = leaf.m_stNext;
            }
            m_stSize = 0;
        }

        m_stRoot = INVALID_IDX;
        m_stHeadLeaf = INVALID_IDX;
        m_stTailLeaf = INVALID_IDX;
        m_stInternalCount = 0;
        m_stFreeInternal = INVALID_IDX;
        m_stLeafCount = 0;
        m_stFreeLeaf = INVALID_IDX;
    }

    template <typename... Args>
    T * insert(Args&&... args)
    {
        alignas(T) unsigned char aTempStorage[sizeof(T)];
        T * const pTemp = construct<T>(aTempStorage, std::forward<Args>(args)...);
        ukey_t const uKey = EncodeKey(N::Key(pTemp));
        T * const pSlot = allocateSlot(uKey);
        relocate(pSlot, pTemp);
        return pSlot;
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        ukey_t const uKey = EncodeKey(ExtractRawKey(std::forward<Args>(args)...));

        if (m_stRoot != INVALID_IDX)
        {
            size_t uCur = findExactBucket(uKey);
            if (uCur != INVALID_IDX)
            {
                size_t const uBucketHead = uCur;
                while (uCur != INVALID_IDX && m_pLeaves[uCur].m_stBucketHead == uBucketHead)
                {
                    LeafNode & leaf = m_pLeaves[uCur];
                    uint16_t const count = leaf.m_st16Count;
                    if (uKey <= leaf.m_aUKeys[count - 1])
                    {
                        for (uint16_t i = 0; i < count; ++i)
                        {
                            if (leaf.m_aUKeys[i] == uKey)
                            {
                                T * const pExisting = leaf.slots() + i;
                                N::OnConflict(pvCtx, pExisting, std::forward<Args>(args)...);
                                return pExisting;
                            }
                            if (leaf.m_aUKeys[i] > uKey)
                            {
                                break;
                            }
                        }
                        break;
                    }
                    uCur = leaf.m_stNext;
                }
            }
        }

        auto && oResult = N::OnCreate(pvCtx, std::forward<Args>(args)...);
        if (!oResult) [[unlikely]]
        {
            return nullptr;
        }

        T * const pSlot = allocateSlot(uKey);
        return construct<T>(pSlot, static_cast<decltype(oResult) &&>(oResult));
    }

    void remove(T * pNode) noexcept
    {
        size_t uLeaf = 0, uSlot = 0;
        ptrToLocation(pNode, uLeaf, uSlot);
        removeAtLeafSlot(uLeaf, uSlot);
    }

    template <typename Arg>
    bool erase(Arg&& arg) noexcept
    {
        if (m_stRoot == INVALID_IDX)
        {
            return false;
        }

        ukey_t const uTarget = EncodeKey(ExtractRawKey(arg));
        size_t uCur = findExactBucket(uTarget);
        if (uCur == INVALID_IDX)
        {
            return false;
        }

        size_t const uBucketHead = uCur;
        while (uCur != INVALID_IDX && m_pLeaves[uCur].m_stBucketHead == uBucketHead)
        {
            LeafNode & leaf = m_pLeaves[uCur];
            uint16_t const count = leaf.m_st16Count;
            if (uTarget <= leaf.m_aUKeys[count - 1])
            {
                for (uint16_t i = 0; i < count; ++i)
                {
                    if (leaf.m_aUKeys[i] == uTarget)
                    {
                        removeAtLeafSlot(uCur, i);
                        return true;
                    }
                    if (leaf.m_aUKeys[i] > uTarget)
                    {
                        return false;
                    }
                }
            }
            uCur = leaf.m_stNext;
        }
        return false;
    }

    template <typename Arg>
    T * search(Arg&& arg) const noexcept
    {
        if (m_stRoot == INVALID_IDX) [[unlikely]]
        {
            return nullptr;
        }

        ukey_t const uTarget = EncodeKey(ExtractRawKey(arg));
        size_t uCur = findExactBucket(uTarget);
        if (uCur == INVALID_IDX)
        {
            return nullptr;
        }

        size_t const uBucketHead = uCur;
        while (uCur != INVALID_IDX && m_pLeaves[uCur].m_stBucketHead == uBucketHead)
        {
            LeafNode const & leaf = m_pLeaves[uCur];
            uint16_t const count = leaf.m_st16Count;
            if (uTarget <= leaf.m_aUKeys[count - 1])
            {
                for (uint16_t i = 0; i < count; ++i)
                {
                    if (leaf.m_aUKeys[i] == uTarget)
                    {
                        return const_cast<T *>(leaf.slots() + i);
                    }
                    if (leaf.m_aUKeys[i] > uTarget)
                    {
                        return nullptr;
                    }
                }
            }
            uCur = leaf.m_stNext;
        }
        return nullptr;
    }

    template <typename Arg>
    T * greaterEqualBound(Arg&& arg) const noexcept
    {
        if (m_stRoot == INVALID_IDX) [[unlikely]]
        {
            return nullptr;
        }

        ukey_t const uTarget = EncodeKey(ExtractRawKey(arg));
        size_t uCur = findGEBucket(uTarget);
        if (uCur == INVALID_IDX)
        {
            return nullptr;
        }

        while (uCur != INVALID_IDX)
        {
            LeafNode const & leaf = m_pLeaves[uCur];
            uint16_t const count = leaf.m_st16Count;
            if (leaf.m_aUKeys[count - 1] >= uTarget)
            {
                for (uint16_t i = 0; i < count; ++i)
                {
                    if (leaf.m_aUKeys[i] >= uTarget)
                    {
                        return const_cast<T *>(leaf.slots() + i);
                    }
                }
            }
            uCur = leaf.m_stNext;
        }
        return nullptr;
    }

    template <typename Arg>
    T * greaterThanBound(Arg&& arg) const noexcept
    {
        if (m_stRoot == INVALID_IDX) [[unlikely]]
        {
            return nullptr;
        }

        ukey_t const uTarget = EncodeKey(ExtractRawKey(arg));
        size_t uCur = findGEBucket(uTarget);
        if (uCur == INVALID_IDX)
        {
            return nullptr;
        }

        while (uCur != INVALID_IDX)
        {
            LeafNode const & leaf = m_pLeaves[uCur];
            uint16_t const count = leaf.m_st16Count;
            if (leaf.m_aUKeys[count - 1] > uTarget)
            {
                for (uint16_t i = 0; i < count; ++i)
                {
                    if (leaf.m_aUKeys[i] > uTarget)
                    {
                        return const_cast<T *>(leaf.slots() + i);
                    }
                }
            }
            uCur = leaf.m_stNext;
        }
        return nullptr;
    }

    template <typename Arg>
    T * lessEqualBound(Arg&& arg) const noexcept
    {
        if (m_stRoot == INVALID_IDX) [[unlikely]]
        {
            return nullptr;
        }

        ukey_t const uTarget = EncodeKey(ExtractRawKey(arg));
        size_t uCur = findLEBucket(uTarget);
        if (uCur == INVALID_IDX)
        {
            return nullptr;
        }

        while (m_pLeaves[uCur].m_stNext != INVALID_IDX &&
               m_pLeaves[m_pLeaves[uCur].m_stNext].m_aUKeys[0] <= uTarget)
        {
            uCur = m_pLeaves[uCur].m_stNext;
        }

        while (uCur != INVALID_IDX)
        {
            LeafNode const & leaf = m_pLeaves[uCur];
            if (leaf.m_aUKeys[0] <= uTarget)
            {
                for (int i = static_cast<int>(leaf.m_st16Count) - 1; i >= 0; --i)
                {
                    if (leaf.m_aUKeys[i] <= uTarget)
                    {
                        return const_cast<T *>(leaf.slots() + i);
                    }
                }
            }
            uCur = leaf.m_stPrev;
        }
        return nullptr;
    }

    template <typename Arg>
    T * lessThanBound(Arg&& arg) const noexcept
    {
        if (m_stRoot == INVALID_IDX) [[unlikely]]
        {
            return nullptr;
        }

        ukey_t const uTarget = EncodeKey(ExtractRawKey(arg));
        size_t uCur = findLEBucket(uTarget);
        if (uCur == INVALID_IDX)
        {
            return nullptr;
        }

        while (m_pLeaves[uCur].m_stNext != INVALID_IDX &&
               m_pLeaves[m_pLeaves[uCur].m_stNext].m_aUKeys[0] < uTarget)
        {
            uCur = m_pLeaves[uCur].m_stNext;
        }

        while (uCur != INVALID_IDX)
        {
            LeafNode const & leaf = m_pLeaves[uCur];
            if (leaf.m_aUKeys[0] < uTarget)
            {
                for (int i = static_cast<int>(leaf.m_st16Count) - 1; i >= 0; --i)
                {
                    if (leaf.m_aUKeys[i] < uTarget)
                    {
                        return const_cast<T *>(leaf.slots() + i);
                    }
                }
            }
            uCur = leaf.m_stPrev;
        }
        return nullptr;
    }

    bool validateInvariants() const noexcept
    {
        if (m_stSize == 0)
        {
            return m_stRoot == INVALID_IDX && m_stHeadLeaf == INVALID_IDX && m_stTailLeaf == INVALID_IDX;
        }
        if (m_stRoot == INVALID_IDX || m_stHeadLeaf == INVALID_IDX || m_stTailLeaf == INVALID_IDX)
        {
            return false;
        }
        if (m_pLeaves[m_stHeadLeaf].m_stPrev != INVALID_IDX || m_pLeaves[m_stTailLeaf].m_stNext != INVALID_IDX)
        {
            return false;
        }

        size_t stCount = 0;
        size_t uPrev = INVALID_IDX;
        size_t uCur = m_stHeadLeaf;
        ukey_t prevUKey = 0;
        bool hasPrevKey = false;

        while (uCur != INVALID_IDX)
        {
            LeafNode const & leaf = m_pLeaves[uCur];
            if (leaf.m_stPrev != uPrev || leaf.m_st16Count == 0 || leaf.m_st16Count > LEAF_CAP)
            {
                return false;
            }
            for (uint16_t i = 0; i < leaf.m_st16Count; ++i)
            {
                ukey_t const curUKey = leaf.m_aUKeys[i];
                if (EncodeKey(N::Key(leaf.slots() + i)) != curUKey)
                {
                    return false;
                }
                if (hasPrevKey && curUKey < prevUKey)
                {
                    return false;
                }
                prevUKey = curUKey;
                hasPrevKey = true;
                ++stCount;
            }
            uPrev = uCur;
            uCur = leaf.m_stNext;
        }

        return stCount == m_stSize && uPrev == m_stTailLeaf;
    }

private:
    RADIX_ALWAYS_INLINE void ptrToLocation(T const * pNode, size_t & uLeaf, size_t & uSlot) const noexcept
    {
        size_t const byteOffset = static_cast<size_t>(
            reinterpret_cast<unsigned char const *>(pNode) - reinterpret_cast<unsigned char const *>(m_pLeaves));
        uLeaf = static_cast<size_t>(byteOffset / sizeof(LeafNode));
        uSlot = static_cast<size_t>(pNode - m_pLeaves[uLeaf].slots());
    }

    size_t allocInternal(size_t uParent, uint8_t u8ByteInParent) noexcept
    {
        size_t uIdx;
        if (m_stFreeInternal != INVALID_IDX)
        {
            uIdx = m_stFreeInternal;
            m_stFreeInternal = m_pInternals[uIdx].m_stParent;
        }
        else
        {
            if (m_stInternalCount >= m_stInternalCap) [[unlikely]]
            {
                size_t const uNewCap = m_stInternalCap * 2;
                InternalNode * pNew = static_cast<InternalNode *>(g_oAllocator.allocate(
                    uNewCap * sizeof(InternalNode)));
                assert(pNew != nullptr);
                ::memcpy(pNew, m_pInternals, m_stInternalCount * sizeof(InternalNode));
                g_oAllocator.deallocate(m_pInternals);
                m_pInternals = pNew;
                m_stInternalCap = uNewCap;
            }
            uIdx = m_stInternalCount++;
        }

        InternalNode & node = m_pInternals[uIdx];
        ::memset(node.m_au64Bitmap, 0, sizeof(node.m_au64Bitmap));
        node.m_stParent = uParent;
        node.m_st16Count = 0;
        node.m_st8ByteInParent = u8ByteInParent;
        return uIdx;
    }

    void freeInternal(size_t uIdx) noexcept
    {
        m_pInternals[uIdx].m_stParent = m_stFreeInternal;
        m_stFreeInternal = uIdx;
    }

    size_t allocLeaf(size_t uParent, uint8_t u8ByteInParent, uint8_t u8IsBucketHead) noexcept
    {
        size_t uIdx;
        if (m_stFreeLeaf != INVALID_IDX)
        {
            uIdx = m_stFreeLeaf;
            m_stFreeLeaf = m_pLeaves[uIdx].m_stParent;
        }
        else
        {
            if (m_stLeafCount >= m_stLeafCap) [[unlikely]]
            {
                size_t const uNewCap = m_stLeafCap * 2;
                LeafNode * pNew = static_cast<LeafNode *>(g_oAllocator.allocate(
                    uNewCap * sizeof(LeafNode)));
                assert(pNew != nullptr);
                for (size_t i = 0; i < m_stLeafCount; ++i)
                {
                    pNew[i].m_stParent = m_pLeaves[i].m_stParent;
                    pNew[i].m_stPrev = m_pLeaves[i].m_stPrev;
                    pNew[i].m_stNext = m_pLeaves[i].m_stNext;
                    pNew[i].m_stBucketHead = m_pLeaves[i].m_stBucketHead;
                    pNew[i].m_st16Count = m_pLeaves[i].m_st16Count;
                    pNew[i].m_st8ByteInParent = m_pLeaves[i].m_st8ByteInParent;
                    pNew[i].m_st8IsBucketHead = m_pLeaves[i].m_st8IsBucketHead;
                    if (m_pLeaves[i].m_st16Count > 0 && m_pLeaves[i].m_st16Count <= LEAF_CAP)
                    {
                        ::memcpy(pNew[i].m_aUKeys, m_pLeaves[i].m_aUKeys, m_pLeaves[i].m_st16Count * sizeof(ukey_t));
                        for (uint16_t s = 0; s < m_pLeaves[i].m_st16Count; ++s)
                        {
                            relocate(pNew[i].slots() + s, m_pLeaves[i].slots() + s);
                        }
                    }
                }
                g_oAllocator.deallocate(m_pLeaves);
                m_pLeaves = pNew;
                m_stLeafCap = uNewCap;
            }
            uIdx = m_stLeafCount++;
        }

        LeafNode & leaf = m_pLeaves[uIdx];
        leaf.m_stParent = uParent;
        leaf.m_stPrev = INVALID_IDX;
        leaf.m_stNext = INVALID_IDX;
        leaf.m_stBucketHead = uIdx;
        leaf.m_st16Count = 0;
        leaf.m_st8ByteInParent = u8ByteInParent;
        leaf.m_st8IsBucketHead = u8IsBucketHead;
        return uIdx;
    }

    void freeLeaf(size_t uIdx) noexcept
    {
        m_pLeaves[uIdx].m_st16Count = 0;
        m_pLeaves[uIdx].m_stParent = m_stFreeLeaf;
        m_stFreeLeaf = uIdx;
    }

    RADIX_ALWAYS_INLINE size_t findExactBucket(ukey_t uKey) const noexcept
    {
        size_t uNode = m_stRoot;
        for (size_t lvl = 0; lvl < RADIX_LEVELS; ++lvl)
        {
            uint8_t const b = GetByte(uKey, lvl);
            InternalNode const & node = m_pInternals[uNode];
            if (!node.hasChild(b))
            {
                return INVALID_IDX;
            }
            uNode = node.m_au32Children[b];
        }
        return uNode & IDX_MASK;
    }

    RADIX_ALWAYS_INLINE size_t minLeafInSubtree(size_t uSubtree, size_t level) const noexcept
    {
        size_t uCur = uSubtree;
        for (size_t lvl = level; lvl < RADIX_LEVELS; ++lvl)
        {
            InternalNode const & node = m_pInternals[uCur];
            int const firstBranch = node.nextBranch(0);
            uCur = node.m_au32Children[firstBranch];
        }
        return uCur & IDX_MASK;
    }

    RADIX_ALWAYS_INLINE size_t maxLeafInSubtree(size_t uSubtree, size_t level) const noexcept
    {
        size_t uCur = uSubtree;
        for (size_t lvl = level; lvl < RADIX_LEVELS; ++lvl)
        {
            InternalNode const & node = m_pInternals[uCur];
            int const lastBranch = node.prevBranch(255);
            uCur = node.m_au32Children[lastBranch];
        }
        return uCur & IDX_MASK;
    }

    RADIX_ALWAYS_INLINE size_t findGEBucket(ukey_t uKey) const noexcept
    {
        size_t uNode = m_stRoot;
        size_t auPathNodes[RADIX_LEVELS];
        uint8_t  auPathBytes[RADIX_LEVELS];
        size_t   depth = 0;

        for (size_t lvl = 0; lvl < RADIX_LEVELS; ++lvl)
        {
            uint8_t const b = GetByte(uKey, lvl);
            auPathNodes[lvl] = uNode;
            auPathBytes[lvl] = b;
            depth = lvl + 1;
            InternalNode const & node = m_pInternals[uNode];
            if (!node.hasChild(b))
            {
                break;
            }
            if (lvl + 1 == RADIX_LEVELS)
            {
                return node.m_au32Children[b] & IDX_MASK;
            }
            uNode = node.m_au32Children[b];
        }

        while (depth > 0)
        {
            --depth;
            InternalNode const & node = m_pInternals[auPathNodes[depth]];
            int const nextB = node.nextBranch(static_cast<size_t>(auPathBytes[depth]) + 1U);
            if (nextB >= 0)
            {
                size_t const uChild = node.m_au32Children[nextB];
                if (depth + 1 == RADIX_LEVELS)
                {
                    return uChild & IDX_MASK;
                }
                return minLeafInSubtree(uChild, depth + 1);
            }
        }
        return INVALID_IDX;
    }

    RADIX_ALWAYS_INLINE size_t findLEBucket(ukey_t uKey) const noexcept
    {
        size_t uNode = m_stRoot;
        size_t auPathNodes[RADIX_LEVELS];
        uint8_t  auPathBytes[RADIX_LEVELS];
        size_t   depth = 0;

        for (size_t lvl = 0; lvl < RADIX_LEVELS; ++lvl)
        {
            uint8_t const b = GetByte(uKey, lvl);
            auPathNodes[lvl] = uNode;
            auPathBytes[lvl] = b;
            depth = lvl + 1;
            InternalNode const & node = m_pInternals[uNode];
            if (!node.hasChild(b))
            {
                break;
            }
            if (lvl + 1 == RADIX_LEVELS)
            {
                return node.m_au32Children[b] & IDX_MASK;
            }
            uNode = node.m_au32Children[b];
        }

        while (depth > 0)
        {
            --depth;
            InternalNode const & node = m_pInternals[auPathNodes[depth]];
            int const prevB = node.prevBranch(static_cast<int>(auPathBytes[depth]) - 1);
            if (prevB >= 0)
            {
                size_t const uChild = node.m_au32Children[prevB];
                if (depth + 1 == RADIX_LEVELS)
                {
                    return uChild & IDX_MASK;
                }
                return maxLeafInSubtree(uChild, depth + 1);
            }
        }
        return INVALID_IDX;
    }

    void linkLeafAfter(size_t uNewLeaf, size_t uPrevLeaf) noexcept
    {
        LeafNode & newLeaf = m_pLeaves[uNewLeaf];
        if (uPrevLeaf == INVALID_IDX)
        {
            newLeaf.m_stPrev = INVALID_IDX;
            newLeaf.m_stNext = m_stHeadLeaf;
            if (m_stHeadLeaf != INVALID_IDX)
            {
                m_pLeaves[m_stHeadLeaf].m_stPrev = uNewLeaf;
            }
            else
            {
                m_stTailLeaf = uNewLeaf;
            }
            m_stHeadLeaf = uNewLeaf;
        }
        else
        {
            size_t const uNext = m_pLeaves[uPrevLeaf].m_stNext;
            newLeaf.m_stPrev = uPrevLeaf;
            newLeaf.m_stNext = uNext;
            m_pLeaves[uPrevLeaf].m_stNext = uNewLeaf;
            if (uNext != INVALID_IDX)
            {
                m_pLeaves[uNext].m_stPrev = uNewLeaf;
            }
            else
            {
                m_stTailLeaf = uNewLeaf;
            }
        }
    }

    void unlinkLeaf(size_t uLeaf) noexcept
    {
        LeafNode & leaf = m_pLeaves[uLeaf];
        size_t const uPrev = leaf.m_stPrev;
        size_t const uNext = leaf.m_stNext;

        if (uPrev != INVALID_IDX)
        {
            m_pLeaves[uPrev].m_stNext = uNext;
        }
        else
        {
            m_stHeadLeaf = uNext;
        }

        if (uNext != INVALID_IDX)
        {
            m_pLeaves[uNext].m_stPrev = uPrev;
        }
        else
        {
            m_stTailLeaf = uPrev;
        }
    }

    T * allocateSlot(ukey_t uKey) noexcept
    {
        if (m_stRoot == INVALID_IDX) [[unlikely]]
        {
            m_stRoot = allocInternal(INVALID_IDX, 0);
        }

        size_t uNode = m_stRoot;
        for (size_t lvl = 0; lvl + 1 < RADIX_LEVELS; ++lvl)
        {
            uint8_t const b = GetByte(uKey, lvl);
            if (!m_pInternals[uNode].hasChild(b))
            {
                size_t const uNewChild = allocInternal(uNode, b);
                m_pInternals[uNode].setChild(b, uNewChild);
            }
            uNode = m_pInternals[uNode].m_au32Children[b];
        }

        uint8_t const lastB = GetByte(uKey, RADIX_LEVELS - 1);
        if (!m_pInternals[uNode].hasChild(lastB))
        {
            size_t const uPrevBucketHead = findLEBucket(uKey);
            size_t uPrevLeaf = uPrevBucketHead;
            if (uPrevLeaf != INVALID_IDX)
            {
                while (m_pLeaves[uPrevLeaf].m_stNext != INVALID_IDX &&
                       m_pLeaves[m_pLeaves[uPrevLeaf].m_stNext].m_stBucketHead == uPrevBucketHead)
                {
                    uPrevLeaf = m_pLeaves[uPrevLeaf].m_stNext;
                }
            }

            size_t const uNewLeaf = allocLeaf(uNode, lastB, 1);
            m_pInternals[uNode].setChild(lastB, uNewLeaf | LEAF_BIT);
            linkLeafAfter(uNewLeaf, uPrevLeaf);

            LeafNode & leaf = m_pLeaves[uNewLeaf];
            leaf.m_aUKeys[0] = uKey;
            leaf.m_st16Count = 1;
            ++m_stSize;
            return leaf.slots();
        }

        size_t const uBucketHead = m_pInternals[uNode].m_au32Children[lastB] & IDX_MASK;
        size_t uTargetLeaf = uBucketHead;

        for (;;)
        {
            LeafNode & leaf = m_pLeaves[uTargetLeaf];
            size_t const uNext = leaf.m_stNext;
            if (uNext == INVALID_IDX || m_pLeaves[uNext].m_stBucketHead != uBucketHead ||
                uKey < m_pLeaves[uNext].m_aUKeys[0])
            {
                break;
            }
            uTargetLeaf = uNext;
        }

        if (m_pLeaves[uTargetLeaf].m_st16Count == LEAF_CAP) [[unlikely]]
        {
            size_t const uNewRight = allocLeaf(uNode, lastB, 0);
            m_pLeaves[uNewRight].m_stBucketHead = uBucketHead;
            linkLeafAfter(uNewRight, uTargetLeaf);

            LeafNode & left = m_pLeaves[uTargetLeaf];
            LeafNode & right = m_pLeaves[uNewRight];
            constexpr uint16_t MID = LEAF_CAP / 2;

            ::memcpy(right.m_aUKeys, left.m_aUKeys + MID, (LEAF_CAP - MID) * sizeof(ukey_t));
            for (uint16_t i = MID; i < LEAF_CAP; ++i)
            {
                relocate(right.slots() + (i - MID), left.slots() + i);
            }
            left.m_st16Count = MID;
            right.m_st16Count = LEAF_CAP - MID;

            if (uKey >= right.m_aUKeys[0])
            {
                uTargetLeaf = uNewRight;
            }
        }

        LeafNode & targetLeaf = m_pLeaves[uTargetLeaf];
        uint16_t const count = targetLeaf.m_st16Count;
        uint16_t pos = count;
        for (uint16_t i = 0; i < count; ++i)
        {
            if (uKey < targetLeaf.m_aUKeys[i])
            {
                pos = i;
                break;
            }
        }

        for (uint16_t i = count; i > pos; --i)
        {
            targetLeaf.m_aUKeys[i] = targetLeaf.m_aUKeys[i - 1];
            relocate(targetLeaf.slots() + i, targetLeaf.slots() + (i - 1));
        }

        targetLeaf.m_aUKeys[pos] = uKey;
        targetLeaf.m_st16Count = count + 1;
        ++m_stSize;
        return targetLeaf.slots() + pos;
    }

    void removeAtLeafSlot(size_t uLeaf, size_t uSlot) noexcept
    {
        LeafNode & leaf = m_pLeaves[uLeaf];
        T * const pSlots = leaf.slots();
        uint16_t const count = leaf.m_st16Count;

        destroy(pSlots + uSlot);
        for (uint16_t i = static_cast<uint16_t>(uSlot); i + 1 < count; ++i)
        {
            leaf.m_aUKeys[i] = leaf.m_aUKeys[i + 1];
            relocate(pSlots + i, pSlots + (i + 1));
        }
        leaf.m_st16Count = count - 1;
        --m_stSize;

        if (leaf.m_st16Count > 0) [[likely]]
        {
            return;
        }

        size_t const uParent = leaf.m_stParent;
        uint8_t const  u8Byte = leaf.m_st8ByteInParent;
        size_t const uNext = leaf.m_stNext;
        size_t const uBucketHead = leaf.m_stBucketHead;

        if (leaf.m_st8IsBucketHead)
        {
            if (uNext != INVALID_IDX && m_pLeaves[uNext].m_stBucketHead == uBucketHead)
            {
                m_pLeaves[uNext].m_st8IsBucketHead = 1;
                m_pInternals[uParent].m_au32Children[u8Byte] = uNext | LEAF_BIT;
                size_t uWalk = uNext;
                while (uWalk != INVALID_IDX && m_pLeaves[uWalk].m_stBucketHead == uBucketHead)
                {
                    m_pLeaves[uWalk].m_stBucketHead = uNext;
                    uWalk = m_pLeaves[uWalk].m_stNext;
                }
                unlinkLeaf(uLeaf);
                freeLeaf(uLeaf);
                return;
            }

            unlinkLeaf(uLeaf);
            freeLeaf(uLeaf);

            size_t uCurInternal = uParent;
            uint8_t  curByte = u8Byte;
            while (uCurInternal != INVALID_IDX)
            {
                InternalNode & internalNode = m_pInternals[uCurInternal];
                internalNode.clearChild(curByte);
                if (internalNode.m_st16Count > 0)
                {
                    break;
                }

                size_t const uNextParent = internalNode.m_stParent;
                uint8_t const  nextByte = internalNode.m_st8ByteInParent;
                freeInternal(uCurInternal);
                if (uNextParent == INVALID_IDX)
                {
                    m_stRoot = INVALID_IDX;
                    break;
                }
                uCurInternal = uNextParent;
                curByte = nextByte;
            }
        }
        else
        {
            unlinkLeaf(uLeaf);
            freeLeaf(uLeaf);
        }
    }

    InternalNode * m_pInternals = nullptr;
    LeafNode *     m_pLeaves = nullptr;
    size_t         m_stSize = 0;
    size_t         m_stRoot = INVALID_IDX;
    size_t         m_stHeadLeaf = INVALID_IDX;
    size_t         m_stTailLeaf = INVALID_IDX;
    size_t         m_stInternalCount = 0;
    size_t         m_stInternalCap = 0;
    size_t         m_stFreeInternal = INVALID_IDX;
    size_t         m_stLeafCount = 0;
    size_t         m_stLeafCap = 0;
    size_t         m_stFreeLeaf = INVALID_IDX;
};