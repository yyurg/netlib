#pragma once

#include <assert.h>      // assert
#include <stddef.h>      // size_t
#include <stdint.h>      // size_t, uint16_t
#include <string.h>      // ::memcpy, ::memmove
#include <type_traits>   // std::remove_reference
#include <utility>       // std::forward

#include "Memory.h"

#if defined(__GNUC__) || defined(__clang__)
#define BPT_ALWAYS_INLINE inline __attribute__((always_inline))
#define BPT_NOINLINE      __attribute__((noinline))
#elif defined(_MSC_VER)
#define BPT_ALWAYS_INLINE __forceinline
#define BPT_NOINLINE      __declspec(noinline)
#else
#define BPT_ALWAYS_INLINE inline
#define BPT_NOINLINE
#endif

template <typename T, typename N = T, size_t B = 16>
class BPlusTree
{
    static_assert(B >= 4 && (B % 2) == 0, "BPlusTree fanout B must be an even number >= 4");
    static_assert(std::is_trivially_copyable_v<T> || is_trivially_relocatable_v<T>,
                  "BPlusTree element T must be trivially copyable or declared trivially relocatable");

    static constexpr size_t HALF_B = B >> 1;
    static constexpr size_t NULL_IDX = 0xFFFFFFFFU;
    static constexpr size_t LEAF_BIT = 0x80000000U;
    static constexpr size_t IDX_MASK = 0x7FFFFFFFU;

    struct InternalNode
    {
        size_t m_stCount;
        size_t m_stParent;
        uint16_t m_stParentSlot;
        uint16_t m_stPadding[3];
        size_t m_aChildren[B];
        size_t m_aChildSize[B];
        alignas(T) unsigned char m_aMaxStorage[B * sizeof(T)];

        BPT_ALWAYS_INLINE T * maxItems() noexcept
        {
            return reinterpret_cast<T *>(m_aMaxStorage);
        }

        BPT_ALWAYS_INLINE T const * maxItems() const noexcept
        {
            return reinterpret_cast<T const *>(m_aMaxStorage);
        }
    };

    struct LeafNode
    {
        size_t m_stCount;
        size_t m_stParent;
        size_t m_stPrevLeaf;
        size_t m_stNextLeaf;
        uint16_t m_stParentSlot;
        uint16_t m_stPadding[3];
        alignas(T) unsigned char m_aStorage[B * sizeof(T)];

        BPT_ALWAYS_INLINE T * items() noexcept
        {
            return reinterpret_cast<T *>(m_aStorage);
        }

        BPT_ALWAYS_INLINE T const * items() const noexcept
        {
            return reinterpret_cast<T const *>(m_aStorage);
        }
    };

    // 在未初始化的 maxItems 槽位上拷贝构造分隔键副本（不移动/不析构源对象 pSrc）
    static BPT_ALWAYS_INLINE void copyConstructMax(T * pDst, T const * pSrc) noexcept
    {
        construct<T>(pDst, *pSrc);
    }

    // 更新已构造的 maxItems 槽位上的分隔键副本
    static BPT_ALWAYS_INLINE void copyAssignMax(T * pDst, T const * pSrc) noexcept
    {
        if constexpr (std::is_copy_assignable_v<T>)
        {
            *pDst = *pSrc;
        }
        else
        {
            destroy(pDst);
            construct<T>(pDst, *pSrc);
        }
    }

public:
    BPlusTree(BPlusTree const & other) = delete;
    BPlusTree & operator=(BPlusTree const & other) = delete;

    BPlusTree(BPlusTree && other) noexcept
        : m_pInternals(other.m_pInternals)
        , m_pLeaves(other.m_pLeaves)
        , m_stSize(other.m_stSize)
        , m_stRoot(other.m_stRoot)
        , m_stHeadLeaf(other.m_stHeadLeaf)
        , m_stTailLeaf(other.m_stTailLeaf)
        , m_stInternalCap(other.m_stInternalCap)
        , m_stInternalHigh(other.m_stInternalHigh)
        , m_stFreeInternal(other.m_stFreeInternal)
        , m_stFreeInternalCount(other.m_stFreeInternalCount)
        , m_stLeafCap(other.m_stLeafCap)
        , m_stLeafHigh(other.m_stLeafHigh)
        , m_stFreeLeaf(other.m_stFreeLeaf)
    {
        other.m_pInternals = nullptr;
        other.m_pLeaves = nullptr;
        other.m_stSize = 0;
        other.m_stRoot = NULL_IDX;
        other.m_stHeadLeaf = NULL_IDX;
        other.m_stTailLeaf = NULL_IDX;
        other.m_stInternalCap = 0;
        other.m_stInternalHigh = 0;
        other.m_stFreeInternal = NULL_IDX;
        other.m_stFreeInternalCount = 0;
        other.m_stLeafCap = 0;
        other.m_stLeafHigh = 0;
        other.m_stFreeLeaf = NULL_IDX;
    }

    BPlusTree & operator=(BPlusTree && other) noexcept
    {
        if (this != &other)
        {
            releaseAll();

            m_pInternals = other.m_pInternals;
            m_pLeaves = other.m_pLeaves;
            m_stSize = other.m_stSize;
            m_stRoot = other.m_stRoot;
            m_stHeadLeaf = other.m_stHeadLeaf;
            m_stTailLeaf = other.m_stTailLeaf;
            m_stInternalCap = other.m_stInternalCap;
            m_stInternalHigh = other.m_stInternalHigh;
            m_stFreeInternal = other.m_stFreeInternal;
            m_stFreeInternalCount = other.m_stFreeInternalCount;
            m_stLeafCap = other.m_stLeafCap;
            m_stLeafHigh = other.m_stLeafHigh;
            m_stFreeLeaf = other.m_stFreeLeaf;

            other.m_pInternals = nullptr;
            other.m_pLeaves = nullptr;
            other.m_stSize = 0;
            other.m_stRoot = NULL_IDX;
            other.m_stHeadLeaf = NULL_IDX;
            other.m_stTailLeaf = NULL_IDX;
            other.m_stInternalCap = 0;
            other.m_stInternalHigh = 0;
            other.m_stFreeInternal = NULL_IDX;
            other.m_stFreeInternalCount = 0;
            other.m_stLeafCap = 0;
            other.m_stLeafHigh = 0;
            other.m_stFreeLeaf = NULL_IDX;
        }
        return *this;
    }

    BPlusTree() noexcept
        : m_pInternals(nullptr)
        , m_pLeaves(nullptr)
        , m_stSize(0)
        , m_stRoot(NULL_IDX)
        , m_stHeadLeaf(NULL_IDX)
        , m_stTailLeaf(NULL_IDX)
        , m_stInternalCap(0)
        , m_stInternalHigh(0)
        , m_stFreeInternal(NULL_IDX)
        , m_stFreeInternalCount(0)
        , m_stLeafCap(0)
        , m_stLeafHigh(0)
        , m_stFreeLeaf(NULL_IDX)
    {
    }

    ~BPlusTree() noexcept
    {
        releaseAll();
    }

    constexpr T const * dirty() const noexcept
    {
        return nullptr;
    }

    T * head() const noexcept
    {
        return m_stHeadLeaf == NULL_IDX ? nullptr : const_cast<T *>(m_pLeaves[m_stHeadLeaf].items());
    }

    T * tail() const noexcept
    {
        if (m_stTailLeaf == NULL_IDX)
        {
            return nullptr;
        }
        LeafNode const & leaf = m_pLeaves[m_stTailLeaf];
        return const_cast<T *>(leaf.items() + (leaf.m_stCount - 1));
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
        size_t uLeaf;
        size_t uSlot;
        ptrToLocation(pScan, uLeaf, uSlot);

        LeafNode const & leaf = m_pLeaves[uLeaf];
        if (uSlot + 1 < leaf.m_stCount) [[likely]]
        {
            return const_cast<T *>(pScan + 1);
        }

        size_t const uNext = leaf.m_stNextLeaf;
        return uNext == NULL_IDX ? nullptr : const_cast<T *>(m_pLeaves[uNext].items());
    }

    T * backward(T const * pScan) const noexcept
    {
        size_t uLeaf;
        size_t uSlot;
        ptrToLocation(pScan, uLeaf, uSlot);

        if (uSlot > 0) [[likely]]
        {
            return const_cast<T *>(pScan - 1);
        }

        size_t const uPrev = m_pLeaves[uLeaf].m_stPrevLeaf;
        if (uPrev == NULL_IDX)
        {
            return nullptr;
        }
        LeafNode const & prevLeaf = m_pLeaves[uPrev];
        return const_cast<T *>(prevLeaf.items() + (prevLeaf.m_stCount - 1));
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
        if constexpr (!std::is_trivially_destructible_v<T>)
        {
            if (m_stHeadLeaf != NULL_IDX)
            {
                for (size_t uLeaf = m_stHeadLeaf; uLeaf != NULL_IDX; uLeaf = m_pLeaves[uLeaf].m_stNextLeaf)
                {
                    LeafNode & leaf = m_pLeaves[uLeaf];
                    destroy(leaf.items(), leaf.m_stCount);
                }
            }
            for (size_t uIdx = 0; uIdx < m_stInternalHigh; ++uIdx)
            {
                InternalNode & node = m_pInternals[uIdx];
                if (node.m_stCount != NULL_IDX)
                {
                    destroy(node.maxItems(), node.m_stCount);
                }
            }
        }

        m_stSize = 0;
        m_stRoot = NULL_IDX;
        m_stHeadLeaf = NULL_IDX;
        m_stTailLeaf = NULL_IDX;
        m_stInternalHigh = 0;
        m_stFreeInternal = NULL_IDX;
        m_stFreeInternalCount = 0;
        m_stLeafHigh = 0;
        m_stFreeLeaf = NULL_IDX;
    }

    template <typename... Args>
    T * insert(Args&&... args)
    {
        if (!ensurePathCapacity()) [[unlikely]]
        {
            return nullptr;
        }

        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            size_t const uLeaf = allocLeaf();
            LeafNode & leaf = m_pLeaves[uLeaf];
            T * pItem = construct<T>(leaf.items(), std::forward<Args>(args)...);
            leaf.m_stCount = 1;
            leaf.m_stParent = NULL_IDX;
            leaf.m_stPrevLeaf = NULL_IDX;
            leaf.m_stNextLeaf = NULL_IDX;
            leaf.m_stParentSlot = 0;

            m_stRoot = uLeaf | LEAF_BIT;
            m_stHeadLeaf = uLeaf;
            m_stTailLeaf = uLeaf;
            m_stSize = 1;
            return pItem;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
            node.m_aChildSize[slot] += 1;
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode & leaf = m_pLeaves[uLeaf];
        size_t const slot = lowerBoundLeaf(leaf, static_cast<typename std::remove_reference<Args>::type const &>(args)...);

        return insertIntoLeaf(uLeaf, slot, std::forward<Args>(args)...);
    }

    template <typename... Args>
    T * assign(void * pvCtx, Args&&... args)
    {
        if (!ensurePathCapacity()) [[unlikely]]
        {
            return nullptr;
        }

        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            if (!canCreate(pvCtx, static_cast<typename std::remove_reference<Args>::type const &>(args)...))
            {
                return nullptr;
            }

            size_t const uLeaf = allocLeaf();
            LeafNode & leaf = m_pLeaves[uLeaf];
            T * pItem = construct<T>(leaf.items(), std::forward<Args>(args)...);
            leaf.m_stCount = 1;
            leaf.m_stParent = NULL_IDX;
            leaf.m_stPrevLeaf = NULL_IDX;
            leaf.m_stNextLeaf = NULL_IDX;
            leaf.m_stParentSlot = 0;

            m_stRoot = uLeaf | LEAF_BIT;
            m_stHeadLeaf = uLeaf;
            m_stTailLeaf = uLeaf;
            m_stSize = 1;
            return pItem;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, static_cast<typename std::remove_reference<Args>::type const &>(args)...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode & leaf = m_pLeaves[uLeaf];
        T * const pItems = leaf.items();
        size_t const count = leaf.m_stCount;
        size_t const slot = lowerBoundLeaf(leaf, static_cast<typename std::remove_reference<Args>::type const &>(args)...);

        if (slot < count && N::Compare(pItems + slot, static_cast<typename std::remove_reference<Args>::type const &>(args)...) == 0)
        {
            N::OnConflict(pvCtx, pItems + slot, std::forward<Args>(args)...);
            return pItems + slot;
        }

        if (!canCreate(pvCtx, static_cast<typename std::remove_reference<Args>::type const &>(args)...))
        {
            return nullptr;
        }

        for (size_t uP = leaf.m_stParent, uS = leaf.m_stParentSlot; uP != NULL_IDX;)
        {
            InternalNode & pNode = m_pInternals[uP];
            pNode.m_aChildSize[uS] += 1;
            uS = pNode.m_stParentSlot;
            uP = pNode.m_stParent;
        }

        return insertIntoLeaf(uLeaf, slot, std::forward<Args>(args)...);
    }

    void remove(T * pNode) noexcept
    {
        size_t uLeaf;
        size_t uSlot;
        ptrToLocation(pNode, uLeaf, uSlot);
        removeFromLeaf(uLeaf, uSlot);
    }

    template <typename... Args>
    bool erase(Args const &... args) noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return false;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, args...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode & leaf = m_pLeaves[uLeaf];
        size_t const slot = lowerBoundLeaf(leaf, args...);
        if (slot >= leaf.m_stCount || N::Compare(leaf.items() + slot, args...) != 0)
        {
            return false;
        }

        removeFromLeaf(uLeaf, slot);
        return true;
    }

    template <typename... Args>
    T * search(Args const &... args) const noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return nullptr;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, args...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode const & leaf = m_pLeaves[uLeaf];
        T const * const pItems = leaf.items();
        size_t const slot = lowerBoundLeaf(leaf, args...);
        if (slot < leaf.m_stCount && N::Compare(pItems + slot, args...) == 0) [[likely]]
        {
            return const_cast<T *>(pItems + slot);
        }
        return nullptr;
    }

    template <typename... Args>
    T * greaterEqualBound(Args const &... args) const noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return nullptr;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, args...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode const & leaf = m_pLeaves[uLeaf];
        size_t const slot = lowerBoundLeaf(leaf, args...);
        if (slot < leaf.m_stCount) [[likely]]
        {
            return const_cast<T *>(leaf.items() + slot);
        }

        size_t const uNext = leaf.m_stNextLeaf;
        return uNext == NULL_IDX ? nullptr : const_cast<T *>(m_pLeaves[uNext].items());
    }

    template <typename... Args>
    T * greaterThanBound(Args const &... args) const noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return nullptr;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = upperBoundInternal(node, args...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode const & leaf = m_pLeaves[uLeaf];
        size_t const slot = upperBoundLeaf(leaf, args...);
        if (slot < leaf.m_stCount) [[likely]]
        {
            return const_cast<T *>(leaf.items() + slot);
        }

        size_t const uNext = leaf.m_stNextLeaf;
        return uNext == NULL_IDX ? nullptr : const_cast<T *>(m_pLeaves[uNext].items());
    }

    template <typename... Args>
    T * lessEqualBound(Args const &... args) const noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return nullptr;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = upperBoundInternal(node, args...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode const & leaf = m_pLeaves[uLeaf];
        size_t const slot = upperBoundLeaf(leaf, args...);
        if (slot > 0) [[likely]]
        {
            return const_cast<T *>(leaf.items() + (slot - 1));
        }

        size_t const uPrev = leaf.m_stPrevLeaf;
        if (uPrev == NULL_IDX)
        {
            return nullptr;
        }
        LeafNode const & prevLeaf = m_pLeaves[uPrev];
        return const_cast<T *>(prevLeaf.items() + (prevLeaf.m_stCount - 1));
    }

    template <typename... Args>
    T * lessThanBound(Args const &... args) const noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return nullptr;
        }

        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, args...);
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode const & leaf = m_pLeaves[uLeaf];
        size_t const slot = lowerBoundLeaf(leaf, args...);
        if (slot > 0) [[likely]]
        {
            return const_cast<T *>(leaf.items() + (slot - 1));
        }

        size_t const uPrev = leaf.m_stPrevLeaf;
        if (uPrev == NULL_IDX)
        {
            return nullptr;
        }
        LeafNode const & prevLeaf = m_pLeaves[uPrev];
        return const_cast<T *>(prevLeaf.items() + (prevLeaf.m_stCount - 1));
    }

    T * at(size_t stIndex) const noexcept
    {
        if (stIndex >= m_stSize) [[unlikely]]
        {
            return nullptr;
        }

        size_t uRem = static_cast<size_t>(stIndex);
        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t slot = 0;
            while (uRem >= node.m_aChildSize[slot])
            {
                uRem -= node.m_aChildSize[slot];
                ++slot;
            }
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        return const_cast<T *>(m_pLeaves[uLeaf].items() + uRem);
    }

    template <typename... Args>
    size_t rank(Args const &... args) const noexcept
    {
        if (m_stRoot == NULL_IDX) [[unlikely]]
        {
            return static_cast<size_t>(-1);
        }

        size_t stRank = 0;
        size_t uCurr = m_stRoot;
        while ((uCurr & LEAF_BIT) == 0)
        {
            InternalNode const & node = m_pInternals[uCurr];
            size_t const slot = lowerBoundInternal(node, args...);
            for (size_t i = 0; i < slot; ++i)
            {
                stRank += node.m_aChildSize[i];
            }
            uCurr = node.m_aChildren[slot];
        }

        size_t const uLeaf = uCurr & IDX_MASK;
        LeafNode const & leaf = m_pLeaves[uLeaf];
        T const * const pItems = leaf.items();
        size_t const slot = lowerBoundLeaf(leaf, args...);
        if (slot < leaf.m_stCount && N::Compare(pItems + slot, args...) == 0) [[likely]]
        {
            return stRank + slot;
        }
        return static_cast<size_t>(-1);
    }

    bool validateInvariants() const noexcept
    {
        if (m_stSize == 0)
        {
            return m_stRoot == NULL_IDX && m_stHeadLeaf == NULL_IDX && m_stTailLeaf == NULL_IDX;
        }

        size_t stCount = 0;
        T const * pPrevItem = nullptr;
        size_t uPrevLeaf = NULL_IDX;

        for (size_t uLeaf = m_stHeadLeaf; uLeaf != NULL_IDX; uLeaf = m_pLeaves[uLeaf].m_stNextLeaf)
        {
            LeafNode const & leaf = m_pLeaves[uLeaf];
            if (leaf.m_stPrevLeaf != uPrevLeaf || leaf.m_stCount == 0 || leaf.m_stCount > B)
            {
                return false;
            }
            if (m_stRoot != (uLeaf | LEAF_BIT) && leaf.m_stCount < HALF_B)
            {
                return false;
            }

            T const * const pItems = leaf.items();
            for (size_t i = 0; i < leaf.m_stCount; ++i)
            {
                if (pPrevItem != nullptr && N::Compare(pPrevItem, pItems + i) >= 0)
                {
                    return false;
                }
                pPrevItem = pItems + i;
                ++stCount;
            }
            uPrevLeaf = uLeaf;
        }

        if (uPrevLeaf != m_stTailLeaf || stCount != m_stSize)
        {
            return false;
        }

        return checkSubtree(m_stRoot, NULL_IDX, 0) == m_stSize;
    }

private:
    template <typename... Args>
    static BPT_ALWAYS_INLINE bool canCreate(void * pvCtx, Args const &... args) noexcept
    {
        if constexpr (requires { N::OnCreate(pvCtx, args...); })
        {
            return N::OnCreate(pvCtx, args...) != nullptr;
        }
        else
        {
            return true;
        }
    }

    void releaseAll() noexcept
    {
        clear();
        if (m_pInternals != nullptr)
        {
            g_oAllocator.deallocate(m_pInternals);
            m_pInternals = nullptr;
            m_stInternalCap = 0;
        }
        if (m_pLeaves != nullptr)
        {
            g_oAllocator.deallocate(m_pLeaves);
            m_pLeaves = nullptr;
            m_stLeafCap = 0;
        }
    }

    BPT_ALWAYS_INLINE void ptrToLocation(T const * pItem, size_t & uLeaf, size_t & uSlot) const noexcept
    {
        size_t const byteOffset = static_cast<size_t>(
            reinterpret_cast<unsigned char const *>(pItem) - reinterpret_cast<unsigned char const *>(m_pLeaves));
        uLeaf = static_cast<size_t>(byteOffset / sizeof(LeafNode));
        uSlot = static_cast<size_t>(pItem - m_pLeaves[uLeaf].items());
    }

    template <typename... Args>
    static BPT_ALWAYS_INLINE size_t lowerBoundInternal(InternalNode const & node, Args const &... args) noexcept
    {
        size_t const numSep = node.m_stCount - 1;
        T const * const pMaxList = node.maxItems();
        size_t i = 0;
        while (i < numSep && N::Compare(pMaxList + i, args...) < 0)
        {
            ++i;
        }
        return i;
    }

    template <typename... Args>
    static BPT_ALWAYS_INLINE size_t upperBoundInternal(InternalNode const & node, Args const &... args) noexcept
    {
        size_t const numSep = node.m_stCount - 1;
        T const * const pMaxList = node.maxItems();
        size_t i = 0;
        while (i < numSep && N::Compare(pMaxList + i, args...) <= 0)
        {
            ++i;
        }
        return i;
    }

    template <typename... Args>
    static BPT_ALWAYS_INLINE size_t lowerBoundLeaf(LeafNode const & leaf, Args const &... args) noexcept
    {
        T const * const pItems = leaf.items();
        size_t const count = leaf.m_stCount;
        size_t i = 0;
        while (i < count && N::Compare(pItems + i, args...) < 0)
        {
            ++i;
        }
        return i;
    }

    template <typename... Args>
    static BPT_ALWAYS_INLINE size_t upperBoundLeaf(LeafNode const & leaf, Args const &... args) noexcept
    {
        T const * const pItems = leaf.items();
        size_t const count = leaf.m_stCount;
        size_t i = 0;
        while (i < count && N::Compare(pItems + i, args...) <= 0)
        {
            ++i;
        }
        return i;
    }

    BPT_ALWAYS_INLINE bool ensurePathCapacity() noexcept
    {
        if (m_stFreeLeaf == NULL_IDX && m_stLeafHigh + 2 > m_stLeafCap) [[unlikely]]
        {
            if (!growLeaves())
            {
                return false;
            }
        }
        // 精确统计（未分配槽位 + 空闲链表节点数），保证级联分裂所需的最多 16 个内部节点绝不越界
        if ((m_stInternalCap - m_stInternalHigh) + m_stFreeInternalCount < 16) [[unlikely]]
        {
            if (!growInternals())
            {
                return false;
            }
        }
        return true;
    }

    BPT_NOINLINE bool growLeaves() noexcept
    {
        size_t const uNewCap = m_stLeafCap == 0 ? 64 : (m_stLeafCap << 1);
        LeafNode * pNew = static_cast<LeafNode *>(g_oAllocator.allocate(static_cast<size_t>(uNewCap) * sizeof(LeafNode)));
        if (pNew == nullptr)
        {
            return false;
        }

        if (m_pLeaves != nullptr)
        {
            ::memcpy(static_cast<void *>(pNew), static_cast<void const *>(m_pLeaves), static_cast<size_t>(m_stLeafHigh) * sizeof(LeafNode));
            g_oAllocator.deallocate(m_pLeaves);
        }

        m_pLeaves = pNew;
        m_stLeafCap = uNewCap;
        return true;
    }

    BPT_NOINLINE bool growInternals() noexcept
    {
        size_t const uNewCap = m_stInternalCap == 0 ? 64 : (m_stInternalCap << 1);
        InternalNode * pNew = static_cast<InternalNode *>(g_oAllocator.allocate(static_cast<size_t>(uNewCap) * sizeof(InternalNode)));
        if (pNew == nullptr)
        {
            return false;
        }

        if (m_pInternals != nullptr)
        {
            ::memcpy(static_cast<void *>(pNew), static_cast<void const *>(m_pInternals), static_cast<size_t>(m_stInternalHigh) * sizeof(InternalNode));
            g_oAllocator.deallocate(m_pInternals);
        }

        m_pInternals = pNew;
        m_stInternalCap = uNewCap;
        return true;
    }

    BPT_ALWAYS_INLINE size_t allocLeaf() noexcept
    {
        if (m_stFreeLeaf != NULL_IDX)
        {
            size_t const uIdx = m_stFreeLeaf;
            m_stFreeLeaf = m_pLeaves[uIdx].m_stNextLeaf;
            return uIdx;
        }
        return m_stLeafHigh++;
    }

    BPT_ALWAYS_INLINE void freeLeaf(size_t uIdx) noexcept
    {
        m_pLeaves[uIdx].m_stCount = NULL_IDX;
        m_pLeaves[uIdx].m_stNextLeaf = m_stFreeLeaf;
        m_stFreeLeaf = uIdx;
    }

    BPT_ALWAYS_INLINE size_t allocInternal() noexcept
    {
        if (m_stFreeInternal != NULL_IDX)
        {
            size_t const uIdx = m_stFreeInternal;
            m_stFreeInternal = m_pInternals[uIdx].m_stParent;
            --m_stFreeInternalCount;
            return uIdx;
        }
        return m_stInternalHigh++;
    }

    BPT_ALWAYS_INLINE void freeInternal(size_t uIdx) noexcept
    {
        m_pInternals[uIdx].m_stCount = NULL_IDX;
        m_pInternals[uIdx].m_stParent = m_stFreeInternal;
        m_stFreeInternal = uIdx;
        ++m_stFreeInternalCount;
    }

    BPT_ALWAYS_INLINE void setChildParent(size_t uChild, size_t uParent, uint16_t uSlot) noexcept
    {
        if ((uChild & LEAF_BIT) != 0)
        {
            LeafNode & leaf = m_pLeaves[uChild & IDX_MASK];
            leaf.m_stParent = uParent;
            leaf.m_stParentSlot = uSlot;
        }
        else
        {
            InternalNode & node = m_pInternals[uChild];
            node.m_stParent = uParent;
            node.m_stParentSlot = uSlot;
        }
    }

    BPT_ALWAYS_INLINE void updateAncestorMaxItem(size_t uParent, size_t uSlot, T const * pNewMax) noexcept
    {
        while (uParent != NULL_IDX)
        {
            InternalNode & pNode = m_pInternals[uParent];
            copyAssignMax(pNode.maxItems() + uSlot, pNewMax);
            if (uSlot + 1 < pNode.m_stCount)
            {
                break;
            }
            uSlot = pNode.m_stParentSlot;
            uParent = pNode.m_stParent;
        }
    }

    template <typename... Args>
    T * insertIntoLeaf(size_t uLeaf, size_t slot, Args&&... args)
    {
        ++m_stSize;
        LeafNode & leaf = m_pLeaves[uLeaf];
        size_t const count = leaf.m_stCount;
        T * const pItems = leaf.items();

        if (count < B) [[likely]]
        {
            if (slot < count)
            {
                relocate(pItems + slot + 1, pItems + slot, count - slot);
            }
            T * pCreated = construct<T>(pItems + slot, std::forward<Args>(args)...);
            leaf.m_stCount = count + 1;

            if (slot == count && leaf.m_stParent != NULL_IDX)
            {
                updateAncestorMaxItem(leaf.m_stParent, leaf.m_stParentSlot, pCreated);
            }
            return pCreated;
        }

        // Split full leaf node (B + 1 items -> HALF_B + (B + 1 - HALF_B))
        size_t const uRightLeaf = allocLeaf();
        LeafNode & left = m_pLeaves[uLeaf];
        LeafNode & right = m_pLeaves[uRightLeaf];
        T * const pLeftItems = left.items();
        T * const pRightItems = right.items();

        right.m_stPrevLeaf = uLeaf;
        right.m_stNextLeaf = left.m_stNextLeaf;
        if (left.m_stNextLeaf != NULL_IDX)
        {
            m_pLeaves[left.m_stNextLeaf].m_stPrevLeaf = uRightLeaf;
        }
        else
        {
            m_stTailLeaf = uRightLeaf;
        }
        left.m_stNextLeaf = uRightLeaf;

        T * pCreated;
        if (slot < HALF_B)
        {
            size_t const rightCount = B - HALF_B + 1;
            relocate(pRightItems, pLeftItems + (HALF_B - 1), rightCount);
            right.m_stCount = rightCount;

            size_t const leftRemain = HALF_B - 1;
            if (slot < leftRemain)
            {
                relocate(pLeftItems + slot + 1, pLeftItems + slot, leftRemain - slot);
            }
            pCreated = construct<T>(pLeftItems + slot, std::forward<Args>(args)...);
            left.m_stCount = HALF_B;
        }
        else
        {
            size_t const rSlot = slot - HALF_B;
            size_t const moveBefore = rSlot;
            size_t const moveAfter = B - slot;

            if (moveBefore > 0)
            {
                relocate(pRightItems, pLeftItems + HALF_B, moveBefore);
            }
            pCreated = construct<T>(pRightItems + rSlot, std::forward<Args>(args)...);
            if (moveAfter > 0)
            {
                relocate(pRightItems + rSlot + 1, pLeftItems + slot, moveAfter);
            }

            left.m_stCount = HALF_B;
            right.m_stCount = B + 1 - HALF_B;
        }

        T const * const pLeftMax = pLeftItems + (left.m_stCount - 1);
        T const * const pRightMax = pRightItems + (right.m_stCount - 1);

        insertChildIntoParent(
            left.m_stParent,
            left.m_stParentSlot,
            uLeaf | LEAF_BIT,
            pLeftMax,
            left.m_stCount,
            uRightLeaf | LEAF_BIT,
            pRightMax,
            right.m_stCount);

        return pCreated;
    }

    void insertChildIntoParent(
        size_t  uParent,
        size_t  uSlot,
        size_t  uLeftChild,
        T const * pLeftMax,
        size_t  leftSize,
        size_t  uRightChild,
        T const * pRightMax,
        size_t  rightSize) noexcept
    {
        if (uParent == NULL_IDX)
        {
            size_t const uNewRoot = allocInternal();
            InternalNode & root = m_pInternals[uNewRoot];
            T * const pRootMax = root.maxItems();
            root.m_stCount = 2;
            root.m_stParent = NULL_IDX;
            root.m_stParentSlot = 0;
            root.m_aChildren[0] = uLeftChild;
            root.m_aChildren[1] = uRightChild;
            root.m_aChildSize[0] = leftSize;
            root.m_aChildSize[1] = rightSize;
            copyConstructMax(pRootMax,     pLeftMax);
            copyConstructMax(pRootMax + 1, pRightMax);

            setChildParent(uLeftChild, uNewRoot, 0);
            setChildParent(uRightChild, uNewRoot, 1);
            m_stRoot = uNewRoot;
            return;
        }

        InternalNode & pNode = m_pInternals[uParent];
        T * const pMaxItems = pNode.maxItems();
        size_t const count = pNode.m_stCount;

        copyAssignMax(pMaxItems + uSlot, pLeftMax);
        pNode.m_aChildSize[uSlot] = leftSize;

        if (count < B) [[likely]]
        {
            size_t const rSlot = uSlot + 1;
            if (rSlot < count)
            {
                size_t const moveCount = count - rSlot;
                relocate(pMaxItems + rSlot + 1, pMaxItems + rSlot, moveCount);
                ::memmove(&pNode.m_aChildren[rSlot + 1], &pNode.m_aChildren[rSlot], moveCount * sizeof(size_t));
                ::memmove(&pNode.m_aChildSize[rSlot + 1], &pNode.m_aChildSize[rSlot], moveCount * sizeof(size_t));
                for (size_t i = rSlot + 1; i <= count; ++i)
                {
                    setChildParent(pNode.m_aChildren[i], uParent, static_cast<uint16_t>(i));
                }
            }

            copyConstructMax(pMaxItems + rSlot, pRightMax);
            pNode.m_aChildren[rSlot] = uRightChild;
            pNode.m_aChildSize[rSlot] = rightSize;
            pNode.m_stCount = count + 1;
            setChildParent(uRightChild, uParent, static_cast<uint16_t>(rSlot));

            if (rSlot == count && pNode.m_stParent != NULL_IDX)
            {
                updateAncestorMaxItem(pNode.m_stParent, pNode.m_stParentSlot, pMaxItems + rSlot);
            }
            return;
        }

        // Split full internal node (B + 1 children -> HALF_B + (B + 1 - HALF_B))
        alignas(T) unsigned char tmpMaxBuf[(B + 1) * sizeof(T)];
        T * const tmpMax = reinterpret_cast<T *>(tmpMaxBuf);
        size_t tmpChildren[B + 1];
        size_t tmpSizes[B + 1];

        size_t const rSlot = uSlot + 1;
        relocate(tmpMax, pMaxItems, rSlot);
        ::memcpy(tmpChildren, pNode.m_aChildren, rSlot * sizeof(size_t));
        ::memcpy(tmpSizes, pNode.m_aChildSize, rSlot * sizeof(size_t));

        copyConstructMax(tmpMax + rSlot, pRightMax);
        tmpChildren[rSlot] = uRightChild;
        tmpSizes[rSlot] = rightSize;

        if (rSlot < B)
        {
            size_t const moveCount = B - rSlot;
            relocate(tmpMax + rSlot + 1, pMaxItems + rSlot, moveCount);
            ::memcpy(&tmpChildren[rSlot + 1], &pNode.m_aChildren[rSlot], moveCount * sizeof(size_t));
            ::memcpy(&tmpSizes[rSlot + 1], &pNode.m_aChildSize[rSlot], moveCount * sizeof(size_t));
        }

        size_t const uRightInternal = allocInternal();
        InternalNode & left = m_pInternals[uParent];
        InternalNode & right = m_pInternals[uRightInternal];

        left.m_stCount = HALF_B;
        relocate(left.maxItems(), tmpMax, HALF_B);
        ::memcpy(left.m_aChildren, tmpChildren, HALF_B * sizeof(size_t));
        ::memcpy(left.m_aChildSize, tmpSizes, HALF_B * sizeof(size_t));

        size_t newLeftSize = 0;
        for (size_t i = 0; i < HALF_B; ++i)
        {
            setChildParent(left.m_aChildren[i], uParent, static_cast<uint16_t>(i));
            newLeftSize += left.m_aChildSize[i];
        }

        size_t const rightCount = B + 1 - HALF_B;
        right.m_stCount = rightCount;
        relocate(right.maxItems(), tmpMax + HALF_B, rightCount);
        ::memcpy(right.m_aChildren, &tmpChildren[HALF_B], rightCount * sizeof(size_t));
        ::memcpy(right.m_aChildSize, &tmpSizes[HALF_B], rightCount * sizeof(size_t));

        size_t newRightSize = 0;
        for (size_t i = 0; i < rightCount; ++i)
        {
            setChildParent(right.m_aChildren[i], uRightInternal, static_cast<uint16_t>(i));
            newRightSize += right.m_aChildSize[i];
        }

        insertChildIntoParent(
            left.m_stParent,
            left.m_stParentSlot,
            uParent,
            left.maxItems() + (HALF_B - 1),
            newLeftSize,
            uRightInternal,
            right.maxItems() + (rightCount - 1),
            newRightSize);
    }

    void removeFromLeaf(size_t uLeaf, size_t slot) noexcept
    {
        --m_stSize;
        LeafNode & leaf = m_pLeaves[uLeaf];

        for (size_t uP = leaf.m_stParent, uS = leaf.m_stParentSlot; uP != NULL_IDX;)
        {
            InternalNode & pNode = m_pInternals[uP];
            pNode.m_aChildSize[uS] -= 1;
            uS = pNode.m_stParentSlot;
            uP = pNode.m_stParent;
        }

        size_t const count = leaf.m_stCount;
        T * const pItems = leaf.items();
        destroy(pItems + slot);
        if (slot + 1 < count)
        {
            relocate(pItems + slot, pItems + slot + 1, count - slot - 1);
        }

        size_t const newCount = count - 1;
        leaf.m_stCount = newCount;

        if (m_stRoot == (uLeaf | LEAF_BIT)) [[unlikely]]
        {
            if (newCount == 0)
            {
                freeLeaf(uLeaf);
                m_stRoot = NULL_IDX;
                m_stHeadLeaf = NULL_IDX;
                m_stTailLeaf = NULL_IDX;
            }
            return;
        }

        if (slot == newCount && newCount > 0)
        {
            updateAncestorMaxItem(leaf.m_stParent, leaf.m_stParentSlot, pItems + (newCount - 1));
        }

        if (newCount >= HALF_B) [[likely]]
        {
            return;
        }

        rebalanceLeaf(uLeaf);
    }

    void rebalanceLeaf(size_t uLeaf) noexcept
    {
        LeafNode & leaf = m_pLeaves[uLeaf];
        size_t const uParent = leaf.m_stParent;
        size_t const uSlot = leaf.m_stParentSlot;
        InternalNode & pNode = m_pInternals[uParent];

        // 1. Try borrowing from left sibling
        if (uSlot > 0)
        {
            size_t const uLeftLeaf = pNode.m_aChildren[uSlot - 1] & IDX_MASK;
            LeafNode & left = m_pLeaves[uLeftLeaf];
            if (left.m_stCount > HALF_B)
            {
                size_t const lLast = left.m_stCount - 1;
                T * const pLeafItems = leaf.items();
                T * const pLeftItems = left.items();

                relocate(pLeafItems + 1, pLeafItems, leaf.m_stCount);
                relocate(pLeafItems, pLeftItems + lLast);

                left.m_stCount = lLast;
                leaf.m_stCount += 1;

                copyAssignMax(pNode.maxItems() + (uSlot - 1), pLeftItems + (lLast - 1));
                pNode.m_aChildSize[uSlot - 1] -= 1;
                pNode.m_aChildSize[uSlot]     += 1;
                return;
            }
        }

        // 2. Try borrowing from right sibling
        if (uSlot + 1 < pNode.m_stCount)
        {
            size_t const uRightLeaf = pNode.m_aChildren[uSlot + 1] & IDX_MASK;
            LeafNode & right = m_pLeaves[uRightLeaf];
            if (right.m_stCount > HALF_B)
            {
                size_t const curCount = leaf.m_stCount;
                T * const pLeafItems = leaf.items();
                T * const pRightItems = right.items();

                relocate(pLeafItems + curCount, pRightItems);
                relocate(pRightItems, pRightItems + 1, right.m_stCount - 1);

                leaf.m_stCount = curCount + 1;
                right.m_stCount -= 1;

                copyAssignMax(pNode.maxItems() + uSlot, pLeafItems + curCount);
                pNode.m_aChildSize[uSlot]     += 1;
                pNode.m_aChildSize[uSlot + 1] -= 1;
                return;
            }
        }

        // 3. Merge with left or right sibling
        if (uSlot > 0)
        {
            mergeLeaves(uParent, uSlot - 1);
        }
        else
        {
            mergeLeaves(uParent, uSlot);
        }
    }

    void mergeLeaves(size_t uParent, size_t uLeftSlot) noexcept
    {
        InternalNode & pNode = m_pInternals[uParent];
        size_t const uLeftLeaf = pNode.m_aChildren[uLeftSlot] & IDX_MASK;
        size_t const uRightLeaf = pNode.m_aChildren[uLeftSlot + 1] & IDX_MASK;

        LeafNode & left = m_pLeaves[uLeftLeaf];
        LeafNode & right = m_pLeaves[uRightLeaf];

        size_t const lCount = left.m_stCount;
        size_t const rCount = right.m_stCount;
        relocate(left.items() + lCount, right.items(), rCount);
        left.m_stCount = lCount + rCount;

        left.m_stNextLeaf = right.m_stNextLeaf;
        if (right.m_stNextLeaf != NULL_IDX)
        {
            m_pLeaves[right.m_stNextLeaf].m_stPrevLeaf = uLeftLeaf;
        }
        else
        {
            m_stTailLeaf = uLeftLeaf;
        }

        freeLeaf(uRightLeaf);

        copyAssignMax(pNode.maxItems() + uLeftSlot, left.items() + (left.m_stCount - 1));
        pNode.m_aChildSize[uLeftSlot] = left.m_stCount;

        removeChildFromInternal(uParent, uLeftSlot + 1);
    }

    void removeChildFromInternal(size_t uNode, size_t uRemoveSlot) noexcept
    {
        InternalNode & node = m_pInternals[uNode];
        T * const pMaxItems = node.maxItems();
        size_t const count = node.m_stCount;

        destroy(pMaxItems + uRemoveSlot);
        if (uRemoveSlot + 1 < count)
        {
            size_t const moveCount = count - uRemoveSlot - 1;
            relocate(pMaxItems + uRemoveSlot, pMaxItems + uRemoveSlot + 1, moveCount);
            ::memmove(&node.m_aChildren[uRemoveSlot], &node.m_aChildren[uRemoveSlot + 1], moveCount * sizeof(size_t));
            ::memmove(&node.m_aChildSize[uRemoveSlot], &node.m_aChildSize[uRemoveSlot + 1], moveCount * sizeof(size_t));
            for (size_t i = uRemoveSlot; i < count - 1; ++i)
            {
                setChildParent(node.m_aChildren[i], uNode, static_cast<uint16_t>(i));
            }
        }

        size_t const newCount = count - 1;
        node.m_stCount = newCount;

        if (uNode == m_stRoot)
        {
            if (newCount == 1)
            {
                size_t const uOnlyChild = node.m_aChildren[0];
                destroy(pMaxItems);
                freeInternal(uNode);
                m_stRoot = uOnlyChild;
                setChildParent(uOnlyChild, NULL_IDX, 0);
            }
            return;
        }

        if (uRemoveSlot == newCount && newCount > 0)
        {
            updateAncestorMaxItem(node.m_stParent, node.m_stParentSlot, pMaxItems + (newCount - 1));
        }

        if (newCount >= HALF_B) [[likely]]
        {
            return;
        }

        rebalanceInternal(uNode);
    }

    void rebalanceInternal(size_t uNode) noexcept
    {
        InternalNode & node = m_pInternals[uNode];
        size_t const uParent = node.m_stParent;
        size_t const uSlot = node.m_stParentSlot;
        InternalNode & pNode = m_pInternals[uParent];

        // 1. Try borrowing from left internal sibling
        if (uSlot > 0)
        {
            size_t const uLeft = pNode.m_aChildren[uSlot - 1];
            InternalNode & left = m_pInternals[uLeft];
            if (left.m_stCount > HALF_B)
            {
                size_t const lLast = left.m_stCount - 1;
                size_t const curCount = node.m_stCount;
                T * const pNodeMax = node.maxItems();
                T * const pLeftMax = left.maxItems();

                relocate(pNodeMax + 1, pNodeMax, curCount);
                ::memmove(&node.m_aChildren[1], &node.m_aChildren[0], curCount * sizeof(size_t));
                ::memmove(&node.m_aChildSize[1], &node.m_aChildSize[0], curCount * sizeof(size_t));

                relocate(pNodeMax, pLeftMax + lLast);
                node.m_aChildren[0] = left.m_aChildren[lLast];
                node.m_aChildSize[0] = left.m_aChildSize[lLast];

                size_t const movedSize = left.m_aChildSize[lLast];
                left.m_stCount = lLast;
                node.m_stCount = curCount + 1;

                for (size_t i = 0; i <= curCount; ++i)
                {
                    setChildParent(node.m_aChildren[i], uNode, static_cast<uint16_t>(i));
                }

                copyAssignMax(pNode.maxItems() + (uSlot - 1), pLeftMax + (lLast - 1));
                pNode.m_aChildSize[uSlot - 1] -= movedSize;
                pNode.m_aChildSize[uSlot]     += movedSize;
                return;
            }
        }

        // 2. Try borrowing from right internal sibling
        if (uSlot + 1 < pNode.m_stCount)
        {
            size_t const uRight = pNode.m_aChildren[uSlot + 1];
            InternalNode & right = m_pInternals[uRight];
            if (right.m_stCount > HALF_B)
            {
                size_t const curCount = node.m_stCount;
                size_t const movedSize = right.m_aChildSize[0];
                T * const pNodeMax = node.maxItems();
                T * const pRightMax = right.maxItems();

                relocate(pNodeMax + curCount, pRightMax);
                node.m_aChildren[curCount] = right.m_aChildren[0];
                node.m_aChildSize[curCount] = movedSize;
                setChildParent(right.m_aChildren[0], uNode, static_cast<uint16_t>(curCount));
                node.m_stCount = curCount + 1;

                size_t const rNewCount = right.m_stCount - 1;
                relocate(pRightMax, pRightMax + 1, rNewCount);
                ::memmove(&right.m_aChildren[0], &right.m_aChildren[1], rNewCount * sizeof(size_t));
                ::memmove(&right.m_aChildSize[0], &right.m_aChildSize[1], rNewCount * sizeof(size_t));
                right.m_stCount = rNewCount;

                for (size_t i = 0; i < rNewCount; ++i)
                {
                    setChildParent(right.m_aChildren[i], uRight, static_cast<uint16_t>(i));
                }

                copyAssignMax(pNode.maxItems() + uSlot, pNodeMax + curCount);
                pNode.m_aChildSize[uSlot]     += movedSize;
                pNode.m_aChildSize[uSlot + 1] -= movedSize;
                return;
            }
        }

        // 3. Merge internal nodes
        if (uSlot > 0)
        {
            mergeInternals(uParent, uSlot - 1);
        }
        else
        {
            mergeInternals(uParent, uSlot);
        }
    }

    void mergeInternals(size_t uParent, size_t uLeftSlot) noexcept
    {
        InternalNode & pNode = m_pInternals[uParent];
        size_t const uLeft = pNode.m_aChildren[uLeftSlot];
        size_t const uRight = pNode.m_aChildren[uLeftSlot + 1];

        InternalNode & left = m_pInternals[uLeft];
        InternalNode & right = m_pInternals[uRight];

        size_t const lCount = left.m_stCount;
        size_t const rCount = right.m_stCount;

        relocate(left.maxItems() + lCount, right.maxItems(), rCount);
        ::memcpy(&left.m_aChildren[lCount], &right.m_aChildren[0], rCount * sizeof(size_t));
        ::memcpy(&left.m_aChildSize[lCount], &right.m_aChildSize[0], rCount * sizeof(size_t));

        for (size_t i = 0; i < rCount; ++i)
        {
            setChildParent(left.m_aChildren[lCount + i], uLeft, static_cast<uint16_t>(lCount + i));
        }

        size_t const totalCount = lCount + rCount;
        left.m_stCount = totalCount;
        freeInternal(uRight);

        copyAssignMax(pNode.maxItems() + uLeftSlot, left.maxItems() + (totalCount - 1));
        pNode.m_aChildSize[uLeftSlot] += pNode.m_aChildSize[uLeftSlot + 1];

        removeChildFromInternal(uParent, uLeftSlot + 1);
    }

    size_t checkSubtree(size_t uNode, size_t uExpectedParent, uint16_t uExpectedSlot) const noexcept
    {
        if ((uNode & LEAF_BIT) != 0)
        {
            LeafNode const & leaf = m_pLeaves[uNode & IDX_MASK];
            if (leaf.m_stParent != uExpectedParent || (uExpectedParent != NULL_IDX && leaf.m_stParentSlot != uExpectedSlot))
            {
                return 0;
            }
            return leaf.m_stCount;
        }

        InternalNode const & node = m_pInternals[uNode];
        if (node.m_stParent != uExpectedParent || (uExpectedParent != NULL_IDX && node.m_stParentSlot != uExpectedSlot))
        {
            return 0;
        }
        if (uNode != m_stRoot && node.m_stCount < HALF_B)
        {
            return 0;
        }

        T const * const pNodeMax = node.maxItems();
        size_t stTotal = 0;
        for (size_t i = 0; i < node.m_stCount; ++i)
        {
            size_t const uChild = node.m_aChildren[i];
            size_t const stChild = checkSubtree(uChild, uNode, static_cast<uint16_t>(i));
            if (stChild == 0 || stChild != node.m_aChildSize[i])
            {
                return 0;
            }

            T const * pActualMax;
            if ((uChild & LEAF_BIT) != 0)
            {
                LeafNode const & cLeaf = m_pLeaves[uChild & IDX_MASK];
                pActualMax = cLeaf.items() + (cLeaf.m_stCount - 1);
            }
            else
            {
                InternalNode const & cNode = m_pInternals[uChild];
                pActualMax = cNode.maxItems() + (cNode.m_stCount - 1);
            }

            if (N::Compare(pNodeMax + i, pActualMax) != 0)
            {
                return 0;
            }

            stTotal += stChild;
        }
        return stTotal;
    }

private:
    InternalNode * m_pInternals;
    LeafNode * m_pLeaves;
    size_t m_stSize;
    size_t m_stRoot;
    size_t m_stHeadLeaf;
    size_t m_stTailLeaf;
    size_t m_stInternalCap;
    size_t m_stInternalHigh;
    size_t m_stFreeInternal;
    size_t m_stFreeInternalCount;
    size_t m_stLeafCap;
    size_t m_stLeafHigh;
    size_t m_stFreeLeaf;
};