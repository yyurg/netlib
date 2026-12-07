#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <time.h>
#include <sys/time.h>
#include <type_traits>

#if defined(__linux__)
#include <sched.h>
#include <unistd.h>
#include <sys/mman.h>
#endif

#include "Random.h"
#include "Hash.h"
#include "Memory.h"
#include "List.h"
#include "FlushQueue.h"
#include "LF48Stack.h"
#include "BinaryHeap.h"
#include "PairingHeap.h"
#include "UlistTable.h"
#include "HlistTable.h"
#include "SlistTable.h"
#include "SwissTable.h"
#include "SimdFlatTable.h"
#include "RobinHoodTable.h"
#include "SplayTree.h"
#include "RedBlackTree.h"
#include "AVLTree.h"
#include "ScapeGoatTree.h"
#include "SizeBalancedTree.h"
#include "WeightBalancedTree.h"
#include "SpanSkipList.h"
#include "SingleSkipList.h"
#include "BPlusTree.h"
#include "RadixTree.h"

// 永不因 -DNDEBUG 而被预处理器剥离的硬校验宏，确保在 -O3 -DNDEBUG 下依然执行所有副作用与正确性断言
#define VERIFY(expr)                                                                             \
    do                                                                                           \
    {                                                                                            \
        if (!(expr)) [[unlikely]]                                                                \
        {                                                                                        \
            fprintf(stderr, "VERIFY FAILED: (%s) at %s:%d\n", #expr, __FILE__, __LINE__);        \
            abort();                                                                             \
        }                                                                                        \
    } while (0)

// 编译器乱序隔离屏障：严禁编译器将指令跨计时器边界重排
#if defined(__GNUC__) || defined(__clang__)
#define BENCH_BARRIER() __asm__ __volatile__("" ::: "memory")
#elif defined(_MSC_VER)
#include <intrin.h>
#define BENCH_BARRIER() _ReadWriteBarrier()
#else
#define BENCH_BARRIER() ((void)0)
#endif

// 压测规模定义：百万级全量压测 & 性质校验规模
#define MILLION_DATA_SIZE 1000000
#define VERIFY_DATA_SIZE  2000

// 抗抖动多轮采样次数：取 BENCH_REPEAT_ROUNDS 轮中的最小无干扰耗时（滤除 OS 中断毛刺）
#ifndef BENCH_REPEAT_ROUNDS
#define BENCH_REPEAT_ROUNDS 1
#endif

// 哈希冲突三档位定义
enum class HashCollisionTier
{
    TIER1_LOW    = 0, // 档位 1：基本零冲突 (Shift = 0, 1 Key / Hash)
    TIER2_NORMAL = 1, // 档位 2：中等冲突   (Shift = 7, ~7.5 Keys / Hash)
    TIER3_SEVERE = 2  // 档位 3：严重冲突   (Shift = 9, ~30.1 Keys / Hash)
};

// 全局无分支移位量：单条 shr 指令，零分支、零除法
static unsigned int g_uHashKeyShift = 0;

inline size_t ComputeTierHash(int key) noexcept
{
    return ::Hash<size_t>(static_cast<size_t>(static_cast<unsigned int>(key)) >> g_uHashKeyShift);
}

struct AssignContext
{
    bool allowCreate;
    int  conflictCount;
};

struct alignas(8) Data
{
    int    key;
    int    value;
    size_t hash;
    size_t skipCap; // 节点分配时拥有的跳表层高容量（柔性数组精确分配）

    union
    {
        SpanSkipListNode<Data>   m_oSpanSkipListNode;
        SingleSkipListNode<Data> m_oSingleSkipListNode;
        struct
        {
            Data * m_pChild;
            Data * m_pSibling;
            Data * m_pHeapParent;
            size_t m_stHeapIndex;
        };
        struct
        {
            union
            {
                struct
                {
                    union
                    {
                        bool   m_bTreeColor;
                        int8_t m_iTreeBalance;
                    };
                    union
                    {
                        Data *    m_pParent;
                        uintptr_t m_parentColor;
                    };
                };
                struct
                {
                    Data * m_pNext;
                    union
                    {
                        Data *  m_pPrev;
                        Data ** m_ppPrev;
                    };
                };
            };
            Data * m_pLeft;
            Data * m_pRight;
            size_t m_stTreeSize;
        };
    };

    static bool Greater(Data const & r1, Data const & r2) noexcept
    {
        return r1.value > r2.value;
    }

    static bool Greater(Data const * p1, Data const * p2) noexcept
    {
        return p1->value > p2->value;
    }

    static int Compare(Data const * p1, Data const * p2) noexcept
    {
        return (p1->key > p2->key) - (p1->key < p2->key);
    }

    static int Compare(Data const * p, int k) noexcept
    {
        return (p->key > k) - (p->key < k);
    }

    static bool Match(Data const * p1, Data const * p2) noexcept
    {
        return p1->key == p2->key;
    }

    static bool Match(Data const * p, int k) noexcept
    {
        return p->key == k;
    }

    static size_t Hash(Data const * p) noexcept
    {
        return p->hash;
    }

    static size_t Hash(int k) noexcept
    {
        return ComputeTierHash(k);
    }

    static Data * OnCreate(void * pvCtx, Data * p) noexcept
    {
        if (pvCtx != nullptr)
        {
            AssignContext * pCtx = static_cast<AssignContext *>(pvCtx);
            if (!pCtx->allowCreate)
            {
                return nullptr;
            }
        }
        return p;
    }

    static void OnConflict(void * pvCtx, Data * p1, Data * p2) noexcept
    {
        VERIFY(p1->key == p2->key);
        if (pvCtx != nullptr)
        {
            AssignContext * pCtx = static_cast<AssignContext *>(pvCtx);
            ++pCtx->conflictCount;
            return;
        }
        VERIFY(false);
    }
};

struct DataProxy
{
    int    key;
    size_t hash;
    Data * m_pData;

    DataProxy(Data * p) noexcept
        : key(p->key), hash(p->hash), m_pData(p)
    {
    }

    DataProxy(DataProxy const & other) noexcept = default;
    DataProxy(DataProxy && other) noexcept = default;
    DataProxy & operator=(DataProxy const & other) noexcept = default;
    DataProxy & operator=(DataProxy && other) noexcept = default;

    static int Compare(DataProxy const * p1, DataProxy const * p2) noexcept
    {
        return (p1->key > p2->key) - (p1->key < p2->key);
    }

    static int Compare(DataProxy const * p1, Data const * p2) noexcept
    {
        return (p1->key > p2->key) - (p1->key < p2->key);
    }

    static int Compare(DataProxy const * p, int k) noexcept
    {
        return (p->key > k) - (p->key < k);
    }

    static int Key(DataProxy const * p) noexcept
    {
        return p->key;
    }

    static int Key(Data const * p) noexcept
    {
        return p->key;
    }

    static int Key(int k) noexcept
    {
        return k;
    }

    static bool Match(DataProxy const * p1, DataProxy const * p2) noexcept
    {
        return p1->key == p2->key;
    }

    static bool Match(DataProxy const * p1, Data const * p2) noexcept
    {
        return p1->key == p2->key;
    }

    static bool Match(DataProxy const * p, int k) noexcept
    {
        return p->key == k;
    }

    static size_t Hash(DataProxy const & p) noexcept
    {
        return p.hash;
    }

    static size_t Hash(DataProxy const * p) noexcept
    {
        return p->hash;
    }

    static size_t Hash(Data const * p) noexcept
    {
        return p->hash;
    }

    static size_t Hash(int k) noexcept
    {
        return ComputeTierHash(k);
    }

    static Data * OnCreate(void * pvCtx, Data * p) noexcept
    {
        if (pvCtx != nullptr)
        {
            AssignContext * pCtx = static_cast<AssignContext *>(pvCtx);
            if (!pCtx->allowCreate)
            {
                return nullptr;
            }
        }
        return p;
    }

    static void OnConflict(void * pvCtx, DataProxy * p1, Data * p2) noexcept
    {
        VERIFY(p1->key == p2->key);
        if (pvCtx != nullptr)
        {
            AssignContext * pCtx = static_cast<AssignContext *>(pvCtx);
            ++pCtx->conflictCount;
            return;
        }
        VERIFY(false);
    }
};

DECLARE_TRIVIALLY_RELOCATABLE(DataProxy);

struct StackDataNode
{
    alignas(Data) unsigned char m_buf[256];

    StackDataNode(int k, int v, size_t skipLevel = 4) noexcept
    {
        ::memset(m_buf, 0, sizeof(m_buf));
        Data * p = ptr();
        p->key = k;
        p->value = v;
        p->hash = ComputeTierHash(k);
        p->skipCap = skipLevel;
        p->m_oSpanSkipListNode.m_stLength = skipLevel;
    }

    Data * ptr() noexcept
    {
        return reinterpret_cast<Data *>(m_buf);
    }
};

// ============================================================================
// 抗机器抖动环境初始化：绑核、锁页、睿频预热、分配器热身、纳秒级硬件单调时钟
// ============================================================================

struct AntiJitterEnvironment
{
    static void StabilizeSystem() noexcept
    {
#if defined(__linux__)
        // 1. 绑定当前线程到单个独立物理核（优先选择最后一个可用核，避开 Core 0 系统中断风暴）
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        long numCores = sysconf(_SC_NPROCESSORS_ONLN);
        int targetCore = (numCores > 1) ? static_cast<int>(numCores - 1) : 0;
        if (sched_getaffinity(0, sizeof(cpuset), &cpuset) == 0)
        {
            for (int c = static_cast<int>(numCores) - 1; c >= 0; --c)
            {
                if (CPU_ISSET(c, &cpuset))
                {
                    targetCore = c;
                    break;
                }
            }
        }
        cpu_set_t pinned;
        CPU_ZERO(&pinned);
        CPU_SET(targetCore, &pinned);
        (void)sched_setaffinity(0, sizeof(pinned), &pinned);

        // 2. 尝试锁定虚拟内存页，消除运行期缺页异常与 Swap 抖动（非特权下忽略返回值）
        (void)mlockall(MCL_CURRENT | MCL_FUTURE);
#endif

        // 3. 预热全局内存分配器与 OS 大块物理页（避免首次评测容器承受 brk/mmap 缺页惩罚）
        constexpr size_t WARMUP_BYTES = 64ULL * 1024ULL * 1024ULL; // 64 MB
        void * pWarmMem = g_oAllocator.allocate(WARMUP_BYTES);
        if (pWarmMem != nullptr)
        {
            ::memset(pWarmMem, 0x5A, WARMUP_BYTES);
            BENCH_BARRIER();
            g_oAllocator.deallocate(pWarmMem);
        }

        // 4. CPU 睿频拉升预热（让 CPU 从 C-State / P-State 节能频段稳定爬升至最高满血频率）
        uint64_t acc = 0x123456789ABCDEF0ULL;
        for (uint64_t i = 0; i < 25000000ULL; ++i)
        {
            acc ^= (acc << 13) + i;
            acc ^= (acc >> 7);
        }
        BENCH_BARRIER();
        if (acc == 0) printf(" ");
    }

    // 把节点数组预热进 L2/L3 Cache，确保每次测评容器前的输入数据缓存热度完全一致
    static void WarmInputNodes(Data * const arr[], int length) noexcept
    {
        size_t sum = 0;
        for (int i = 0; i < length; ++i)
        {
            sum += static_cast<size_t>(arr[i]->key) ^ arr[i]->hash;
        }
        BENCH_BARRIER();
        if (sum == 123456789UL)
        {
            BENCH_BARRIER();
        }
    }
};

// 高精度纳秒级单调时钟（优先使用 CLOCK_MONOTONIC_RAW 绕过 NTP 频率微调）
inline double NowMilliseconds() noexcept
{
#if defined(CLOCK_MONOTONIC_RAW)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) * 1e-6;
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) * 1000.0 + static_cast<double>(ts.tv_nsec) * 1e-6;
#else
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (tv.tv_sec * 1000.0) + (tv.tv_usec / 1000.0);
#endif
}

template <typename Fn>
double MeasureMs(Fn fn)
{
    BENCH_BARRIER();
    double t1 = NowMilliseconds();
    BENCH_BARRIER();
    fn();
    BENCH_BARRIER();
    double t2 = NowMilliseconds();
    BENCH_BARRIER();
    return t2 - t1;
}

template <typename Fn>
void RunWithClock(char const * desc, Fn fn)
{
    double cost = MeasureMs(fn);
    printf("    %-22s : %9.3f ms\n", desc, cost);
    fflush(stdout);
}

// ============================================================================
// 树、跳表、哈希表、堆 —— 严格数据结构性质检查器 (Property & Invariant Checkers)
// ============================================================================

struct RBTreeChecker
{
    static size_t CheckSubtree(Data const * pNode, Data const * pExpectedParent,
                               long long minKey, long long maxKey, size_t & outCount)
    {
        if (pNode == nullptr)
        {
            return 1;
        }

        VERIFY(pNode->m_pParent == pExpectedParent);
        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);
        ++outCount;

        bool const isBlack = pNode->m_bTreeColor;
        if (!isBlack)
        {
            VERIFY(pExpectedParent != nullptr && pExpectedParent->m_bTreeColor == true);
            VERIFY(pNode->m_pLeft == nullptr  || pNode->m_pLeft->m_bTreeColor == true);
            VERIFY(pNode->m_pRight == nullptr || pNode->m_pRight->m_bTreeColor == true);
        }

        size_t lh = CheckSubtree(pNode->m_pLeft,  pNode, minKey, pNode->key, outCount);
        size_t rh = CheckSubtree(pNode->m_pRight, pNode, pNode->key, maxKey, outCount);
        VERIFY(lh == rh && "RedBlackTree black-height invariant violated!");

        return lh + (isBlack ? 1 : 0);
    }

    static void Validate(RedBlackTree<Data> const & tree)
    {
        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == nullptr && tree.tail() == nullptr);
            return;
        }

        Data const * pRoot = tree.head();
        while (pRoot->m_pParent != nullptr)
        {
            pRoot = pRoot->m_pParent;
        }

        VERIFY(pRoot->m_bTreeColor == true);
        size_t count = 0;
        CheckSubtree(pRoot, nullptr, LLONG_MIN, LLONG_MAX, count);
        VERIFY(count == tree.size());
    }
};

struct RBTree1Checker
{
    static constexpr uintptr_t COLOR_BLACK = 0x1;
    static constexpr uintptr_t COLOR_MASK = 0x1;
    static constexpr uintptr_t PTR_MASK = ~static_cast<uintptr_t>(0x1);

    static Data const * GetParent(Data const * pNode) noexcept
    {
        return reinterpret_cast<Data const *>(pNode->m_parentColor & PTR_MASK);
    }

    static bool IsBlack(Data const * pNode) noexcept
    {
        return pNode == nullptr || (pNode->m_parentColor & COLOR_MASK) == COLOR_BLACK;
    }

    static size_t CheckSubtree(Data const * pNode, Data const * pExpectedParent,
                               long long minKey, long long maxKey, size_t & outCount)
    {
        if (pNode == nullptr)
        {
            return 1;
        }

        VERIFY(GetParent(pNode) == pExpectedParent);
        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);
        ++outCount;

        bool const isBlack = IsBlack(pNode);
        if (!isBlack)
        {
            VERIFY(pExpectedParent != nullptr && IsBlack(pExpectedParent));
            VERIFY(IsBlack(pNode->m_pLeft) && IsBlack(pNode->m_pRight));
        }

        size_t lh = CheckSubtree(pNode->m_pLeft,  pNode, minKey, pNode->key, outCount);
        size_t rh = CheckSubtree(pNode->m_pRight, pNode, pNode->key, maxKey, outCount);
        VERIFY(lh == rh && "RedBlackTree1 black-height invariant violated!");

        return lh + (isBlack ? 1 : 0);
    }

    static void Validate(RedBlackTree1<Data> const & tree)
    {
        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == nullptr && tree.tail() == nullptr);
            return;
        }

        Data const * pRoot = tree.head();
        while (GetParent(pRoot) != nullptr)
        {
            pRoot = GetParent(pRoot);
        }

        VERIFY(IsBlack(pRoot));
        size_t count = 0;
        CheckSubtree(pRoot, nullptr, LLONG_MIN, LLONG_MAX, count);
        VERIFY(count == tree.size());
    }
};

struct AVLTreeChecker
{
    static int CheckSubtree(Data const * pNode, Data const * pExpectedParent,
                            long long minKey, long long maxKey, size_t & outCount)
    {
        if (pNode == nullptr)
        {
            return 0;
        }

        VERIFY(pNode->m_pParent == pExpectedParent);
        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);
        ++outCount;

        int lh = CheckSubtree(pNode->m_pLeft,  pNode, minKey, pNode->key, outCount);
        int rh = CheckSubtree(pNode->m_pRight, pNode, pNode->key, maxKey, outCount);
        int bf = rh - lh;
        VERIFY(bf >= -1 && bf <= 1 && "AVLTree height-balance invariant violated!");
        VERIFY(static_cast<int>(pNode->m_iTreeBalance) == bf && "AVLTree balance factor mismatch!");

        return (lh > rh ? lh : rh) + 1;
    }

    static void Validate(AVLTree<Data> const & tree)
    {
        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == nullptr && tree.tail() == nullptr);
            return;
        }

        Data const * pRoot = tree.head();
        while (pRoot->m_pParent != nullptr)
        {
            pRoot = pRoot->m_pParent;
        }

        size_t count = 0;
        CheckSubtree(pRoot, nullptr, LLONG_MIN, LLONG_MAX, count);
        VERIFY(count == tree.size());
    }
};

struct AVLTree1Checker
{
    static constexpr uintptr_t BF_BALANCED = 0x0;
    static constexpr uintptr_t BF_RIGHT = 0x1;
    static constexpr uintptr_t BF_LEFT = 0x2;
    static constexpr uintptr_t BF_MASK = 0x3;
    static constexpr uintptr_t PTR_MASK = ~static_cast<uintptr_t>(0x3);

    static Data const * GetParent(Data const * pNode) noexcept
    {
        return reinterpret_cast<Data const *>(pNode->m_parentColor & PTR_MASK);
    }

    static int GetBalance(Data const * pNode) noexcept
    {
        uintptr_t uBF = pNode->m_parentColor & BF_MASK;
        if (uBF == BF_BALANCED) return 0;
        if (uBF == BF_RIGHT)    return 1;
        if (uBF == BF_LEFT)     return -1;
        VERIFY(false && "AVLTree1 invalid balance tag 0x3!");
        return 0;
    }

    static int CheckSubtree(Data const * pNode, Data const * pExpectedParent,
                            long long minKey, long long maxKey, size_t & outCount)
    {
        if (pNode == nullptr)
        {
            return 0;
        }

        VERIFY(GetParent(pNode) == pExpectedParent);
        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);
        ++outCount;

        int lh = CheckSubtree(pNode->m_pLeft,  pNode, minKey, pNode->key, outCount);
        int rh = CheckSubtree(pNode->m_pRight, pNode, pNode->key, maxKey, outCount);
        int bf = rh - lh;
        VERIFY(bf >= -1 && bf <= 1 && "AVLTree1 height-balance invariant violated!");
        VERIFY(GetBalance(pNode) == bf && "AVLTree1 tagged balance factor mismatch!");

        return (lh > rh ? lh : rh) + 1;
    }

    static void Validate(AVLTree1<Data> const & tree)
    {
        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == nullptr && tree.tail() == nullptr);
            return;
        }

        Data const * pRoot = tree.head();
        while (GetParent(pRoot) != nullptr)
        {
            pRoot = GetParent(pRoot);
        }

        size_t count = 0;
        CheckSubtree(pRoot, nullptr, LLONG_MIN, LLONG_MAX, count);
        VERIFY(count == tree.size());
    }
};

struct SBTChecker
{
    static size_t CheckSubtree(Data const * pNode, Data const * pDirty,
                               long long minKey, long long maxKey,
                               Data const *& pInOrderCursor, size_t depth, size_t & maxDepth)
    {
        if (pNode == pDirty)
        {
            return 0;
        }

        if (depth > maxDepth) maxDepth = depth;
        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);

        size_t lSize = CheckSubtree(pNode->m_pLeft, pDirty, minKey, pNode->key, pInOrderCursor, depth + 1, maxDepth);
        VERIFY(pNode == pInOrderCursor);
        pInOrderCursor = pInOrderCursor->m_pNext;
        size_t rSize = CheckSubtree(pNode->m_pRight, pDirty, pNode->key, maxKey, pInOrderCursor, depth + 1, maxDepth);

        VERIFY(pNode->m_stTreeSize == lSize + rSize + 1 && "SBT node size mismatch!");
        VERIFY(pNode->m_stTreeSize <= 3 * lSize + 2 && "SBT right-heavy balance invariant violated!");
        VERIFY(pNode->m_stTreeSize <= 3 * rSize + 2 && "SBT left-heavy balance invariant violated!");

        return pNode->m_stTreeSize;
    }

    template <typename SBTTree>
    static void Validate(SBTTree const & tree)
    {
        Data const * pDirty = tree.dirty();
        if (pDirty != nullptr)
        {
            VERIFY(pDirty->m_stTreeSize == 0);
            VERIFY(pDirty->m_pLeft == pDirty && pDirty->m_pRight == pDirty);
        }

        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == pDirty && tree.tail() == pDirty);
            return;
        }

        Data const * pRoot = nullptr;
        size_t listCount = 0;
        Data const * pPrev = (pDirty != nullptr) ? pDirty : nullptr;
        for (Data * p = tree.head(); p != pDirty; p = tree.forward(p))
        {
            VERIFY(p->m_pPrev == pPrev);
            pPrev = p;
            if (p->m_stTreeSize == tree.size())
            {
                pRoot = p;
            }
            ++listCount;
        }
        VERIFY(listCount == tree.size() && pRoot != nullptr);

        Data const * pCursor = tree.head();
        size_t maxDepth = 0;
        size_t total = CheckSubtree(pRoot, pDirty, LLONG_MIN, LLONG_MAX, pCursor, 1, maxDepth);
        VERIFY(total == tree.size() && pCursor == pDirty);
        VERIFY(maxDepth <= 40);
    }
};

struct WBTChecker
{
    static size_t CheckSubtree(Data const * pNode, Data const * pDirty,
                               long long minKey, long long maxKey,
                               Data const *& pInOrderCursor, size_t depth, size_t & maxDepth)
    {
        if (pNode == pDirty)
        {
            return 0;
        }

        if (depth > maxDepth)
        {
            maxDepth = depth;
        }

        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);

        size_t lSize = CheckSubtree(pNode->m_pLeft, pDirty, minKey, pNode->key, pInOrderCursor, depth + 1, maxDepth);
        VERIFY(pNode == pInOrderCursor && "WBT in-order list cursor mismatch!");
        pInOrderCursor = pInOrderCursor->m_pNext;

        size_t rSize = CheckSubtree(pNode->m_pRight, pDirty, pNode->key, maxKey, pInOrderCursor, depth + 1, maxDepth);

        VERIFY(pNode->m_stTreeSize == lSize + rSize + 1 && "WBT node size mismatch!");
        VERIFY(pNode->m_stTreeSize <= 4 * lSize + 3 && "WBT right-heavy balance invariant violated!");
        VERIFY(pNode->m_stTreeSize <= 4 * rSize + 3 && "WBT left-heavy balance invariant violated!");

        return pNode->m_stTreeSize;
    }

    template <typename WBTTree>
    static void Validate(WBTTree const & tree)
    {
        Data const * pDirty = tree.dirty();
        if (pDirty != nullptr)
        {
            VERIFY(pDirty->m_stTreeSize == 0);
            VERIFY(pDirty->m_pLeft == pDirty && pDirty->m_pRight == pDirty);
        }

        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == pDirty && tree.tail() == pDirty);
            return;
        }

        Data const * pRoot = nullptr;
        size_t listCount = 0;
        Data const * pPrev = pDirty;
        for (Data * p = tree.head(); p != pDirty; p = tree.forward(p))
        {
            VERIFY(p->m_pPrev == pPrev && "WBT doubly-linked list m_pPrev corrupted!");
            pPrev = p;
            if (p->m_stTreeSize == tree.size())
            {
                VERIFY(pRoot == nullptr && "Multiple nodes have root size!");
                pRoot = p;
            }
            ++listCount;
        }
        VERIFY(pPrev == tree.tail() && "WBT tail pointer mismatch!");
        VERIFY(tree.tail()->m_pNext == pDirty && "WBT tail->m_pNext must point to pDirty!");
        VERIFY(listCount == tree.size() && pRoot != nullptr);

        Data const * pCursor = tree.head();
        size_t maxDepth = 0;
        size_t total = CheckSubtree(pRoot, pDirty, LLONG_MIN, LLONG_MAX, pCursor, 1, maxDepth);
        VERIFY(total == tree.size() && pCursor == pDirty);
        VERIFY(maxDepth <= 48 && "WBT depth exceeded theoretical bound!");
    }
};

struct ScapeGoatChecker
{
    static constexpr size_t AlphaLimit(size_t stSize) noexcept
    {
        return stSize - ((stSize + 3) >> 2);
    }

    static size_t CheckSubtree(Data const * pNode, long long minKey, long long maxKey,
                               Data const *& pInOrderCursor)
    {
        if (pNode == nullptr)
        {
            return 0;
        }

        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);

        size_t lSize = CheckSubtree(pNode->m_pLeft, minKey, pNode->key, pInOrderCursor);
        VERIFY(pNode == pInOrderCursor);
        pInOrderCursor = pInOrderCursor->m_pNext;
        size_t rSize = CheckSubtree(pNode->m_pRight, pNode->key, maxKey, pInOrderCursor);

        VERIFY(pNode->m_stTreeSize == lSize + rSize + 1);
        VERIFY(lSize <= AlphaLimit(pNode->m_stTreeSize) && "ScapeGoatTree left child violates alpha-weight-balance!");
        VERIFY(rSize <= AlphaLimit(pNode->m_stTreeSize) && "ScapeGoatTree right child violates alpha-weight-balance!");

        return pNode->m_stTreeSize;
    }

    static void Validate(ScapeGoatTree<Data> const & tree)
    {
        if (tree.empty())
        {
            VERIFY(tree.size() == 0 && tree.head() == nullptr && tree.tail() == nullptr);
            return;
        }

        Data const * pRoot = nullptr;
        size_t listCount = 0;
        Data const * pPrev = nullptr;
        for (Data * p = tree.head(); p != tree.dirty(); p = tree.forward(p))
        {
            VERIFY(p->m_pPrev == pPrev);
            pPrev = p;
            if (p->m_stTreeSize == tree.size())
            {
                pRoot = p;
            }
            ++listCount;
        }
        VERIFY(listCount == tree.size() && pRoot != nullptr);

        Data const * pCursor = tree.head();
        size_t total = CheckSubtree(pRoot, LLONG_MIN, LLONG_MAX, pCursor);
        VERIFY(total == tree.size() && pCursor == nullptr);
    }
};

struct SplayTreeChecker
{
    static size_t CheckSubtree(Data const * pNode, long long minKey, long long maxKey)
    {
        if (pNode == nullptr)
        {
            return 0;
        }

        VERIFY(static_cast<long long>(pNode->key) > minKey && static_cast<long long>(pNode->key) < maxKey);
        return 1 + CheckSubtree(pNode->m_pLeft, minKey, pNode->key)
                 + CheckSubtree(pNode->m_pRight, pNode->key, maxKey);
    }

    static void Validate(SplayTree<Data> const & tree, size_t expectedSize)
    {
        if (expectedSize == 0)
        {
            VERIFY(tree.empty() && tree.root() == nullptr);
            return;
        }
        VERIFY(!tree.empty() && tree.root() != nullptr);
        size_t actualSize = CheckSubtree(tree.root(), LLONG_MIN, LLONG_MAX);
        VERIFY(actualSize == expectedSize);
    }
};

struct SpanSkipListChecker
{
    static void Validate(SpanSkipList<Data> const & list)
    {
        if (list.empty())
        {
            VERIFY(list.size() == 0 && list.head() == nullptr && list.tail() == nullptr);
            return;
        }

        size_t count = 0;
        Data * pPrev = nullptr;
        for (Data * p = list.head(); p != list.dirty(); p = list.forward(p))
        {
            VERIFY(list.backward(p) == pPrev);
            if (pPrev != nullptr)
            {
                VERIFY(pPrev->key < p->key);
            }

            SpanSkipListNode<Data> const & oNode = p->m_oSpanSkipListNode;
            VERIFY(oNode.m_stLength >= 1 && oNode.m_stLength <= 64);
            for (size_t lvl = 1; lvl < oNode.m_stLength; ++lvl)
            {
                Data * pTarget = oNode.m_aLevels[lvl].m_pNext;
                if (pTarget == nullptr)
                {
                    continue;
                }
                size_t span = oNode.m_aLevels[lvl].m_stSpan;
                size_t walk = 0;
                Data * pCur = p;
                while (pCur != pTarget)
                {
                    VERIFY(pCur != nullptr);
                    pCur = list.forward(pCur);
                    ++walk;
                }
                VERIFY(walk == span && "SpanSkipList level span invariant violated!");
            }

            if ((count & 15) == 0 || count + 1 == list.size())
            {
                VERIFY(list.at(count) == p);
                VERIFY(list.rank(p->key) == count);
            }

            pPrev = p;
            ++count;
        }
        VERIFY(count == list.size() && pPrev == list.tail());
    }
};

struct SingleSkipListChecker
{
    static void Validate(SingleSkipList<Data> const & list)
    {
        if (list.empty())
        {
            VERIFY(list.size() == 0 && list.head() == nullptr);
            return;
        }

        size_t count = 0;
        Data * pPrev = nullptr;
        for (Data * p = list.head(); p != list.dirty(); p = list.forward(p))
        {
            if (pPrev != nullptr)
            {
                VERIFY(pPrev->key < p->key);
            }

            SingleSkipListNode<Data> const & oNode = p->m_oSingleSkipListNode;
            VERIFY(oNode.m_stLength >= 1 && oNode.m_stLength <= 64);
            for (size_t lvl = 1; lvl < oNode.m_stLength; ++lvl)
            {
                Data * pUpperNext = oNode.m_apLevels[lvl];
                Data * pLowerScan = oNode.m_apLevels[lvl - 1];
                while (pLowerScan != pUpperNext)
                {
                    VERIFY(pLowerScan != nullptr && (pUpperNext == nullptr || pLowerScan->key < pUpperNext->key));
                    pLowerScan = pLowerScan->m_oSingleSkipListNode.m_apLevels[lvl - 1];
                }
            }

            pPrev = p;
            ++count;
        }
        VERIFY(count == list.size());
    }
};

struct BPlusTreeChecker
{
    static void Validate(BPlusTree<DataProxy> const & tree)
    {
        VERIFY(tree.validateInvariants() && "BPlusTree structural invariant violated!");
    }
};

struct RadixTreeChecker
{
    static void Validate(RadixTree<DataProxy> const & tree)
    {
        VERIFY(tree.validateInvariants() && "RadixTree structural invariant violated!");
    }
};

struct HashTableChecker
{
    static void ValidateUlistTable(UlistTable<Data> const & map)
    {
        size_t count = 0;
        for (Data * p = map.head(); p != map.dirty(); p = map.forward(p))
        {
            VERIFY(map.search(p->key) == p);
            ++count;
        }
        VERIFY(count == map.size());
    }

    static void ValidateHlistTable(HlistTable<Data> const & table)
    {
        size_t total = 0;
        size_t const cap = table.capacity();
        size_t const mask = cap - 1;
        VERIFY((cap & mask) == 0);

        for (size_t i = 0; i < cap; ++i)
        {
            auto const & b = table.bucket(i);
            Data * const * ppExpectedPrev = nullptr;
            for (Data * p = b.head(); p != b.dirty(); p = b.forward(p))
            {
                VERIFY((Data::Hash(p) & mask) == i);
                if (ppExpectedPrev != nullptr)
                {
                    VERIFY(p->m_ppPrev == const_cast<Data **>(ppExpectedPrev));
                }
                ppExpectedPrev = &(p->m_pNext);
                ++total;
            }
        }
        VERIFY(total == table.size());
    }

    static void ValidateSlistTable(SlistTable<Data> const & table)
    {
        size_t total = 0;
        size_t const cap = table.capacity();
        size_t const mask = cap - 1;
        VERIFY((cap & mask) == 0);

        for (size_t i = 0; i < cap; ++i)
        {
            auto const & b = table.bucket(i);
            for (Data * p = b.head(); p != b.dirty(); p = b.forward(p))
            {
                VERIFY((Data::Hash(p) & mask) == i);
                ++total;
            }
        }
        VERIFY(total == table.size());
    }

    static void ValidateSwissTable(SwissTable<DataProxy> const & table)
    {
        size_t const sz = table.size();
        size_t const cap = table.capacity();
        VERIFY(sz <= cap);
        if (cap > 0)
        {
            VERIFY((cap & (cap - 1)) == 0);
        }

        size_t count = 0;
        for (DataProxy * p = table.head(); p != table.dirty(); p = table.forward(p))
        {
            VERIFY(table.search(p->key) == p);
            ++count;
        }
        VERIFY(count == sz);
    }

    static void ValidateSimdFlatTable(SimdFlatTable<DataProxy> const & table)
    {
        size_t const sz = table.size();
        size_t const cap = table.capacity();
        VERIFY(sz <= cap);

        size_t count = 0;
        for (DataProxy * p = table.head(); p != table.dirty(); p = table.forward(p))
        {
            VERIFY(table.search(p->key) == p);
            ++count;
        }
        VERIFY(count == sz);
    }

    static void ValidateRobinHoodTable(RobinHoodTable<DataProxy> const & table)
    {
        size_t const sz = table.size();
        size_t const cap = table.capacity();
        VERIFY(sz <= cap);

        size_t count = 0;
        for (DataProxy * p = table.head(); p != table.dirty(); p = table.forward(p))
        {
            VERIFY(table.at(count) == p);
            VERIFY(table.search(p->key) == p);
            ++count;
        }
        VERIFY(count == sz);
    }
};

struct HeapChecker
{
    template <size_t D, auto Index>
    static void ValidateBinaryHeap(BinaryHeap<Data *, Data, D, Index> const & heap, size_t expectedSize)
    {
        VERIFY(heap.size() == expectedSize);
        VERIFY(heap.size() <= heap.capacity());
        if (expectedSize == 0)
        {
            VERIFY(heap.empty());
            return;
        }

        VERIFY(!heap.empty());
        Data * const * pArr = &heap.top();
        if constexpr (Index != nullptr)
        {
            VERIFY(pArr[0]->*Index == 0 && "BinaryHeap root index tracking mismatch!");
        }
        for (size_t i = 1; i < expectedSize; ++i)
        {
            size_t parent = (i - 1) / D;
            VERIFY(!Data::Greater(pArr[parent], pArr[i]) && "BinaryHeap array min-heap invariant violated!");
            if constexpr (Index != nullptr)
            {
                VERIFY(pArr[i]->*Index == i && "BinaryHeap element index tracking mismatch!");
            }
        }
    }

    template <Data * Data::* Parent>
    static size_t CheckPairingNode(Data const * pTreeParent, Data const * pExpectedPrev, Data const * pChild)
    {
        if (pChild == nullptr)
        {
            return 0;
        }
        VERIFY(!Data::Greater(pTreeParent, pChild) && "PairingHeap min-heap property violated!");
        if constexpr (Parent != nullptr)
        {
            VERIFY(pChild->*Parent == pExpectedPrev && "PairingHeap parent/prev link invariant violated!");
        }
        return 1 + CheckPairingNode<Parent>(pChild, pChild, pChild->m_pChild)
                 + CheckPairingNode<Parent>(pTreeParent, pChild, pChild->m_pSibling);
    }

    template <Data * Data::* Parent = nullptr>
    static void ValidatePairingHeap(
        PairingHeap<Data, Data, Parent> const & heap,
        size_t expectedSize)
    {
        if (expectedSize == 0)
        {
            VERIFY(heap.empty() && heap.top() == nullptr);
            return;
        }
        Data const * pTop = heap.top();
        VERIFY(!heap.empty() && pTop != nullptr);
        VERIFY(pTop->m_pSibling == nullptr);
        if constexpr (Parent != nullptr)
        {
            VERIFY(pTop->*Parent == nullptr && "PairingHeap root parent must be nullptr!");
        }
        size_t count = 1 + CheckPairingNode<Parent>(pTop, pTop, pTop->m_pChild);
        VERIFY(count == expectedSize);
    }
};

// ============================================================================
// 五大特化数据集生成器（Random / Sequential / ZigZag / BitRev / ZipfHot）
// ============================================================================

void RestoreSkipListLevels(Data * nodes[], int length) noexcept
{
    for (int i = 0; i < length; ++i)
    {
        nodes[i]->m_oSpanSkipListNode.m_stLength = nodes[i]->skipCap;
    }
}

void SwitchHashCollisionTier(HashCollisionTier tier, Data * nodes[], int length) noexcept
{
    switch (tier)
    {
        case HashCollisionTier::TIER1_LOW:
            g_uHashKeyShift = 0;
            break;
        case HashCollisionTier::TIER2_NORMAL:
            g_uHashKeyShift = 7;
            break;
        case HashCollisionTier::TIER3_SEVERE:
            g_uHashKeyShift = 9;
            break;
    }
    for (int i = 0; i < length; ++i)
    {
        nodes[i]->hash = ComputeTierHash(nodes[i]->key);
    }
}

template <typename T>
void ShuffleArray(MT19937_32 & rng, int rounds, T arr[], int length) noexcept
{
    UniformDistribution<MT19937_32> dist;
    for (; rounds > 0; --rounds)
    {
        for (int i = length - 1; i > 0; --i)
        {
            int j = static_cast<int>(dist.randomInteger(rng, static_cast<uint32_t>(i + 1)));
            T tmp = arr[i];
            arr[i] = arr[j];
            arr[j] = tmp;
        }
    }
}

inline uint32_t BitReverse32(uint32_t x, uint32_t bits) noexcept
{
    x = ((x & 0x55555555U) << 1) | ((x >> 1) & 0x55555555U);
    x = ((x & 0x33333333U) << 2) | ((x >> 2) & 0x33333333U);
    x = ((x & 0x0F0F0F0FU) << 4) | ((x >> 4) & 0x0F0F0F0FU);
    x = ((x & 0x00FF00FFU) << 8) | ((x >> 8) & 0x00FF00FFU);
    x = (x << 16) | (x >> 16);
    return x >> (32U - bits);
}

struct BenchmarkDatasets
{
    int     length;
    Data ** randomOrder;   // 1. [Rand]    均匀随机序列 (Uniform Random)
    Data ** sortedOrder;   // 2. [Seq]     严格单调递增序列 (Monotonic Sequential)
    Data ** zigzagOrder;   // 3. [ZigZag]  首尾交替拉链序列 (0, N-1, 1, N-2, 2, N-3...)
    Data ** bitRevOrder;   // 4. [BitRev]  位逆序范德科皮特序列 (Van der Corput)
    Data ** chunkedOrder;  // 5. [ZipfHot] 64节点局部微乱序插入排列 + 90/10 帕累托热点查询序列
    Data ** zipfQueryOrder;
};

void AllocateDatasets(MT19937_32 & rng, int length, BenchmarkDatasets & ds)
{
    UniformDistribution<MT19937_32> dist;
    ds.length = length;
    ds.randomOrder = static_cast<Data **>(g_oAllocator.allocate(static_cast<size_t>(length) * sizeof(Data *)));
    ds.sortedOrder = static_cast<Data **>(g_oAllocator.allocate(static_cast<size_t>(length) * sizeof(Data *)));
    ds.zigzagOrder = static_cast<Data **>(g_oAllocator.allocate(static_cast<size_t>(length) * sizeof(Data *)));
    ds.bitRevOrder = static_cast<Data **>(g_oAllocator.allocate(static_cast<size_t>(length) * sizeof(Data *)));
    ds.chunkedOrder = static_cast<Data **>(g_oAllocator.allocate(static_cast<size_t>(length) * sizeof(Data *)));
    ds.zipfQueryOrder = static_cast<Data **>(g_oAllocator.allocate(static_cast<size_t>(length) * sizeof(Data *)));

    for (int i = 0; i < length; ++i)
    {
        size_t stLen = 1;
        while ((rng.generate() & 0xFFFFU) < 0x8000U && stLen < 32)
        {
            ++stLen;
        }
        size_t allocBytes = sizeof(Data) + stLen * sizeof(SpanSkipListLevel<Data>);
        ds.randomOrder[i] = static_cast<Data *>(g_oAllocator.allocate(allocBytes));
        ::memset(ds.randomOrder[i], 0, allocBytes);
        ds.randomOrder[i]->skipCap = stLen;
        ds.randomOrder[i]->m_oSpanSkipListNode.m_stLength = stLen;
    }

    ShuffleArray(rng, 3, ds.randomOrder, length);

    g_uHashKeyShift = 0;
    int start = 100;
    int span = 17;
    for (int i = 0; i < length; ++i)
    {
        ds.randomOrder[i]->key = start + static_cast<int>(dist.randomInteger(rng, static_cast<uint32_t>(span - 1)));
        ds.randomOrder[i]->value = i;
        ds.randomOrder[i]->hash = ComputeTierHash(ds.randomOrder[i]->key);
        ds.sortedOrder[i] = ds.randomOrder[i];
        start += span;
    }

    // 1. 生成均匀随机序列 [Rand]
    ShuffleArray(rng, 3, ds.randomOrder, length);

    // 2. 生成首尾交替拉链序列 [ZigZag]: K_0, K_{N-1}, K_1, K_{N-2}, K_2, K_{N-3}...
    {
        int lo = 0, hi = length - 1;
        for (int i = 0; i < length; ++i)
        {
            ds.zigzagOrder[i] = ((i & 1) == 0) ? ds.sortedOrder[lo++] : ds.sortedOrder[hi--];
        }
    }

    // 3. 生成位逆序范德科皮特序列 [BitRev]: Van der Corput Sequence
    {
        uint32_t bits = 1;
        while ((1U << bits) < static_cast<uint32_t>(length))
        {
            ++bits;
        }
        uint32_t limit = 1U << bits;
        int outIdx = 0;
        for (uint32_t k = 0; k < limit; ++k)
        {
            uint32_t rev = BitReverse32(k, bits);
            if (rev < static_cast<uint32_t>(length))
            {
                ds.bitRevOrder[outIdx++] = ds.sortedOrder[rev];
            }
        }
        VERIFY(outIdx == length);
    }

    // 4. 生成分块局部性 + 90/10 帕累托热点工作集序列 [ZipfHot]
    {
        constexpr int CHUNK_SIZE = 64;
        for (int i = 0; i < length; ++i)
        {
            ds.chunkedOrder[i] = ds.sortedOrder[i];
        }
        for (int base = 0; base < length; base += CHUNK_SIZE)
        {
            int len = (base + CHUNK_SIZE <= length) ? CHUNK_SIZE : (length - base);
            ShuffleArray(rng, 1, ds.chunkedOrder + base, len);
        }

        int hotCount = length / 100;
        if (hotCount < 1) hotCount = 1;
        int hotStart = (length - hotCount) / 2;
        for (int i = 0; i < length; ++i)
        {
            if (dist.randomInteger(rng, 100U) < 90U)
            {
                int offset = static_cast<int>(dist.randomInteger(rng, static_cast<uint32_t>(hotCount)));
                ds.zipfQueryOrder[i] = ds.sortedOrder[hotStart + offset];
            }
            else
            {
                int offset = static_cast<int>(dist.randomInteger(rng, static_cast<uint32_t>(length)));
                ds.zipfQueryOrder[i] = ds.sortedOrder[offset];
            }
        }
    }
}

void FreeDatasets(BenchmarkDatasets & ds)
{
    for (int i = 0; i < ds.length; ++i)
    {
        g_oAllocator.deallocate(ds.randomOrder[i]);
    }
    g_oAllocator.deallocate(ds.randomOrder);
    g_oAllocator.deallocate(ds.sortedOrder);
    g_oAllocator.deallocate(ds.zigzagOrder);
    g_oAllocator.deallocate(ds.bitRevOrder);
    g_oAllocator.deallocate(ds.chunkedOrder);
    g_oAllocator.deallocate(ds.zipfQueryOrder);
}

// ============================================================================
// PHASE 1: 全容器接口覆盖、边界测试、5 大特化序列及理论级联拓扑性质校验
// ============================================================================

void TestListsAndQueues(Data * nodes[], int n)
{
    printf("[Phase 1.1] Lists, Stacks & Lock-Free Queues Verification...\n");
    (void)n;

    // 1. SlistStack
    {
        SlistStack<Data> s;
        VERIFY(s.empty() && s.head() == s.dirty());
        s.reverse();
        VERIFY(s.empty());

        s.push(nodes[0]);
        VERIFY(!s.empty() && s.head() == nodes[0]);
        s.reverse();
        VERIFY(s.head() == nodes[0]);

        SlistStack<Data> sMoved(static_cast<SlistStack<Data> &&>(s));
        VERIFY(s.empty() && sMoved.head() == nodes[0]);
        VERIFY(sMoved.pop() == nodes[0] && sMoved.empty());

        nodes[0]->m_pNext = nodes[1];
        nodes[1]->m_pNext = nodes[2];
        s.push(nodes[0], nodes[2]);
        s.reverse();
        VERIFY(s.pop() == nodes[2]);
        VERIFY(s.pop() == nodes[1]);
        VERIFY(s.pop() == nodes[0]);
        VERIFY(s.empty());
    }

    // 2. HlistStack
    {
        HlistStack<Data> hs;
        VERIFY(hs.empty() && hs.head() == hs.dirty());
        hs.push(nodes[1]);
        hs.chainBefore(nodes[1], nodes[0]);
        hs.chainBehind(nodes[1], nodes[2]);

        HlistStack<Data> hs2(static_cast<HlistStack<Data> &&>(hs));
        VERIFY(hs.empty() && hs2.head() == nodes[0]);
        HlistStack<Data>::Dechain(nodes[0]);
        VERIFY(hs2.head() == nodes[1]);
        hs2.dechain(nodes[1], nodes[2]);
        VERIFY(hs2.empty());
    }

    // 3. LF48Stack
    {
        LF48Stack<Data> lfs;
        VERIFY(lfs.pop() == nullptr && lfs.flush() == nullptr);
        VERIFY(lfs.push(nodes[0]) == nullptr);
        VERIFY(lfs.push(nodes[1]) == nodes[0]);
        VERIFY(lfs.pop() == nodes[1]);
        VERIFY(lfs.pop() == nodes[0]);
        VERIFY(lfs.pop() == nullptr);

        nodes[0]->m_pNext = nodes[1];
        nodes[1]->m_pNext = nodes[2];
        lfs.push(nodes[0], nodes[2]);
        Data * pFlushed = lfs.flush();
        VERIFY(pFlushed == nodes[0] && lfs.pop() == nullptr);
    }

    // 4. FlushQueue
    {
        FlushQueue<Data> fq;
        VERIFY(fq.flush() == nullptr);
        VERIFY(fq.detach() == true);
        VERIFY(fq.detach() == false);
        VERIFY(fq.attach() == true);
        VERIFY(fq.attach() == false);

        VERIFY(fq.detach() == true);
        VERIFY(fq.push(nodes[0]) == true);
        VERIFY(fq.push(nodes[1]) == false);
        Data * pList = fq.flush();
        VERIFY(pList == nodes[0] && pList->m_pNext == nodes[1] && nodes[1]->m_pNext == nullptr);
    }

    // 5. SlistQueue / DlistQueue / DlistCircle
    {
        SlistQueue<Data> sq;
        VERIFY(sq.empty() && sq.head() == nullptr && sq.tail() == nullptr);
        sq.pushHead(nodes[1]);
        sq.pushHead(nodes[0]);
        sq.pushTail(nodes[2]);
        VERIFY(sq.popHead() == nodes[0]);
        VERIFY(sq.popHead() == nodes[1]);
        VERIFY(sq.popHead() == nodes[2]);
        VERIFY(sq.empty() && sq.tail() == nullptr);

        DlistQueue<Data> dq;
        dq.pushHead(nodes[1]);
        dq.chainBefore(nodes[1], nodes[0]);
        dq.chainBehind(nodes[1], nodes[2]);
        DlistQueue<Data> dq2(static_cast<DlistQueue<Data> &&>(dq));
        VERIFY(dq.empty() && dq2.head() == nodes[0] && dq2.tail() == nodes[2]);
        dq2.dechain(nodes[1]);
        VERIFY(dq2.popHead() == nodes[0]);
        VERIFY(dq2.popTail() == nodes[2]);
        VERIFY(dq2.empty());

        DlistCircle<Data> dc;
        VERIFY(dc.empty() && dc.head() == dc.dirty() && dc.tail() == dc.dirty());
        dc.pushTail(nodes[0]);
        dc.pushTail(nodes[1]);
        DlistCircle<Data> dc2(static_cast<DlistCircle<Data> &&>(dc));
        VERIFY(dc.empty() && dc2.head() == nodes[0] && dc2.tail() == nodes[1]);
        VERIFY(dc2.popTail() == nodes[1]);
        VERIFY(dc2.popHead() == nodes[0]);
        VERIFY(dc2.empty());
    }
}

template <size_t D>
void VerifyBinaryHeapVariant(Data * nodes[], int n)
{
    // A. 无索引模式 (Index == nullptr)
    {
        BinaryHeap<Data *, Data, D, nullptr> bh(0);
        HeapChecker::ValidateBinaryHeap(bh, 0);
        VERIFY(bh.capacity() == 0);

        bh.push(nodes[0]);
        HeapChecker::ValidateBinaryHeap(bh, 1);
        VERIFY(bh.top() == nodes[0] && bh.capacity() == 16);
        bh.pop();
        HeapChecker::ValidateBinaryHeap(bh, 0);

        for (int i = 0; i < n; ++i)
        {
            VERIFY(bh.push(nodes[i]) == true);
            if (i < 64 || (i & 255) == 0)
            {
                HeapChecker::ValidateBinaryHeap(bh, static_cast<size_t>(i + 1));
            }
        }
        HeapChecker::ValidateBinaryHeap(bh, static_cast<size_t>(n));

        BinaryHeap<Data *, Data, D, nullptr> bhMoved(static_cast<BinaryHeap<Data *, Data, D, nullptr> &&>(bh));
        HeapChecker::ValidateBinaryHeap(bh, 0);
        HeapChecker::ValidateBinaryHeap(bhMoved, static_cast<size_t>(n));

        int lastVal = -1;
        for (int i = 0; i < n; ++i)
        {
            Data * pTop = bhMoved.top();
            VERIFY(pTop->value > lastVal);
            lastVal = pTop->value;
            bhMoved.pop();
            if ((i & 255) == 0 || n - 1 - i <= 16)
            {
                HeapChecker::ValidateBinaryHeap(bhMoved, static_cast<size_t>(n - 1 - i));
            }
        }
        HeapChecker::ValidateBinaryHeap(bhMoved, 0);
    }

    // B. 带索引追踪模式 (Index == &Data::m_stHeapIndex): 测试 push / decrease / erase / pop
    {
        BinaryHeap<Data *, Data, D, &Data::m_stHeapIndex> bh;
        for (int i = 0; i < n; ++i)
        {
            VERIFY(bh.push(nodes[i]) == true);
        }
        HeapChecker::ValidateBinaryHeap(bh, static_cast<size_t>(n));

        for (int i = 0; i < n; i += 17)
        {
            nodes[i]->value -= (n * 2);
            bh.decrease(nodes[i]);
            HeapChecker::ValidateBinaryHeap(bh, static_cast<size_t>(n));
        }

        size_t curSize = static_cast<size_t>(n);
        for (int i = 0; i < n; i += 3)
        {
            VERIFY(bh.erase(nodes[i]) == true);
            --curSize;
            if ((i & 63) == 0 || curSize <= 32)
            {
                HeapChecker::ValidateBinaryHeap(bh, curSize);
            }
        }
        HeapChecker::ValidateBinaryHeap(bh, curSize);

        int lastVal = INT_MIN;
        while (!bh.empty())
        {
            Data * pTop = bh.top();
            VERIFY(pTop->value >= lastVal);
            lastVal = pTop->value;
            bh.pop();
            --curSize;
            if ((curSize & 255) == 0 || curSize <= 16)
            {
                HeapChecker::ValidateBinaryHeap(bh, curSize);
            }
        }
        HeapChecker::ValidateBinaryHeap(bh, 0);

        for (int i = 0; i < n; i += 17)
        {
            nodes[i]->value += (n * 2);
        }
    }
}

void TestHeaps(Data * nodes[], int n)
{
    printf("[Phase 1.2] BinaryHeap<2/4> & PairingHeap (2-Ptr & 3-Ptr decrease/erase) Verification...\n");

    VerifyBinaryHeapVariant<2>(nodes, n);
    VerifyBinaryHeapVariant<4>(nodes, n);

    // 2. PairingHeap (2-Pointer 默认模式: Parent == nullptr)
    {
        PairingHeap<Data, Data, nullptr> h1, h2;
        HeapChecker::ValidatePairingHeap(h1, 0);

        h1.merge(h1);
        h1.merge(h2);
        HeapChecker::ValidatePairingHeap(h1, 0);

        h1.push(nodes[0]);
        HeapChecker::ValidatePairingHeap(h1, 1);
        VERIFY(h1.top() == nodes[0]);
        VERIFY(h1.pop() == nodes[0]);
        HeapChecker::ValidatePairingHeap(h1, 0);

        for (int i = 0; i < n / 2; ++i) h1.push(nodes[i]);
        HeapChecker::ValidatePairingHeap(h1, static_cast<size_t>(n / 2));

        for (int i = n / 2; i < n; ++i) h2.push(nodes[i]);
        HeapChecker::ValidatePairingHeap(h2, static_cast<size_t>(n - n / 2));

        h1.merge(h2);
        HeapChecker::ValidatePairingHeap(h2, 0);
        HeapChecker::ValidatePairingHeap(h1, static_cast<size_t>(n));

        int lastVal = -1;
        for (int i = 0; i < n; ++i)
        {
            Data * pMin = h1.pop();
            VERIFY(pMin->value > lastVal);
            lastVal = pMin->value;
            if ((i & 255) == 0)
            {
                HeapChecker::ValidatePairingHeap(h1, static_cast<size_t>(n - 1 - i));
            }
        }
        HeapChecker::ValidatePairingHeap(h1, 0);
    }

    // 3. PairingHeap (3-Pointer 完整模式: Parent == &Data::m_pHeapParent, 含 decrease 与 erase 验证)
    {
        using PairingHeap3 = PairingHeap<Data, Data, &Data::m_pHeapParent>;
        PairingHeap3 h;
        HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, 0);

        for (int i = 0; i < n; ++i)
        {
            h.push(nodes[i]);
            if (i < 64 || (i & 255) == 0)
            {
                HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, static_cast<size_t>(i + 1));
            }
        }
        HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, static_cast<size_t>(n));

        for (int i = 0; i < n; i += 13)
        {
            nodes[i]->value -= (n * 2);
            h.decrease(nodes[i]);
            if ((i & 63) == 0)
            {
                HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, static_cast<size_t>(n));
            }
        }
        HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, static_cast<size_t>(n));

        size_t curSize = static_cast<size_t>(n);
        for (int i = 0; i < n; i += 3)
        {
            h.erase(nodes[i]);
            --curSize;
            if ((i & 63) == 0 || curSize <= 32)
            {
                HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, curSize);
            }
        }
        HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, curSize);

        int lastVal = INT_MIN;
        while (!h.empty())
        {
            Data * pMin = h.pop();
            VERIFY(pMin->value >= lastVal);
            lastVal = pMin->value;
            --curSize;
            if ((curSize & 255) == 0 || curSize <= 16)
            {
                HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, curSize);
            }
        }
        HeapChecker::ValidatePairingHeap<&Data::m_pHeapParent>(h, 0);

        for (int i = 0; i < n; i += 13)
        {
            nodes[i]->value += (n * 2);
        }
    }
}

void TestHashTables(Data * nodes[], int n)
{
    printf("[Phase 1.3] SwissTable, SimdFlatTable, RobinHoodTable, HlistTable, SlistTable & UlistTable (3 Tiers)...\n");

    HashCollisionTier tiers[3] = {
        HashCollisionTier::TIER1_LOW,
        HashCollisionTier::TIER2_NORMAL,
        HashCollisionTier::TIER3_SEVERE
    };

    for (int t = 0; t < 3; ++t)
    {
        SwitchHashCollisionTier(tiers[t], nodes, n);

        // 1. SwissTable
        {
            SwissTable<DataProxy> st(64);
            VERIFY(st.empty() && st.size() == 0 && st.head() == nullptr);
            VERIFY(st.search(999999) == nullptr && st.erase(999999) == false);

            AssignContext ctx{true, 0};
            for (int i = 0; i < n; ++i)
            {
                DataProxy * p = st.assign(&ctx, nodes[i]);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
            }
            HashTableChecker::ValidateSwissTable(st);

            for (int i = 0; i < 200; ++i)
            {
                DataProxy * p = st.assign(&ctx, nodes[i]);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
            }
            VERIFY(ctx.conflictCount == 200);

            SwissTable<DataProxy> stMoved(static_cast<SwissTable<DataProxy> &&>(st));
            VERIFY(st.empty() && stMoved.size() == static_cast<size_t>(n));
            HashTableChecker::ValidateSwissTable(stMoved);

            for (int round = 0; round < 3; ++round)
            {
                for (int i = 0; i < 300; ++i)
                {
                    VERIFY(stMoved.erase(nodes[i]->key) == true);
                }
                for (int i = 0; i < 300; ++i)
                {
                    VERIFY(stMoved.insert(nodes[i]) != nullptr);
                }
            }
            HashTableChecker::ValidateSwissTable(stMoved);

            for (int i = 0; i < n / 2; ++i)
            {
                VERIFY(stMoved.erase(nodes[i]->key) == true);
            }
            for (int i = n / 2; i < n; ++i)
            {
                DataProxy * p = stMoved.search(nodes[i]->key);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
                stMoved.remove(p);
            }
            VERIFY(stMoved.empty() && stMoved.head() == nullptr);
        }

        // 2. SimdFlatTable
        {
            SimdFlatTable<DataProxy> ft(64);
            VERIFY(ft.empty() && ft.size() == 0 && ft.head() == nullptr);
            VERIFY(ft.search(999999) == nullptr && ft.erase(999999) == false);

            AssignContext ctx{true, 0};
            for (int i = 0; i < n; ++i)
            {
                DataProxy * p = ft.assign(&ctx, nodes[i]);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
            }
            HashTableChecker::ValidateSimdFlatTable(ft);

            for (int i = 0; i < 200; ++i)
            {
                DataProxy * p = ft.assign(&ctx, nodes[i]);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
            }
            VERIFY(ctx.conflictCount == 200);

            SimdFlatTable<DataProxy> ftMoved(static_cast<SimdFlatTable<DataProxy> &&>(ft));
            VERIFY(ft.empty() && ftMoved.size() == static_cast<size_t>(n));
            HashTableChecker::ValidateSimdFlatTable(ftMoved);

            for (int round = 0; round < 3; ++round)
            {
                for (int i = 0; i < 300; ++i)
                {
                    VERIFY(ftMoved.erase(nodes[i]->key) == true);
                }
                for (int i = 0; i < 300; ++i)
                {
                    VERIFY(ftMoved.insert(nodes[i]) != nullptr);
                }
            }
            HashTableChecker::ValidateSimdFlatTable(ftMoved);

            for (int i = 0; i < n / 2; ++i)
            {
                VERIFY(ftMoved.erase(nodes[i]->key) == true);
            }
            for (int i = n / 2; i < n; ++i)
            {
                DataProxy * p = ftMoved.search(nodes[i]->key);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
                ftMoved.remove(p);
            }
            VERIFY(ftMoved.empty() && ftMoved.head() == nullptr);
        }

        // 3. RobinHoodTable
        {
            RobinHoodTable<DataProxy> dm(64);
            VERIFY(dm.empty() && dm.size() == 0 && dm.head() == nullptr && dm.tail() == nullptr);
            VERIFY(dm.search(999999) == nullptr && dm.erase(999999) == false);

            AssignContext ctx{true, 0};
            for (int i = 0; i < n; ++i)
            {
                DataProxy * p = dm.assign(&ctx, nodes[i]);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
            }
            HashTableChecker::ValidateRobinHoodTable(dm);

            for (int i = 0; i < 200; ++i)
            {
                DataProxy * p = dm.assign(&ctx, nodes[i]);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
            }
            VERIFY(ctx.conflictCount == 200);

            RobinHoodTable<DataProxy> dmMoved(static_cast<RobinHoodTable<DataProxy> &&>(dm));
            VERIFY(dm.empty() && dmMoved.size() == static_cast<size_t>(n));
            HashTableChecker::ValidateRobinHoodTable(dmMoved);

            for (int round = 0; round < 3; ++round)
            {
                for (int i = 0; i < 300; ++i)
                {
                    VERIFY(dmMoved.erase(nodes[i]->key) == true);
                }
                for (int i = 0; i < 300; ++i)
                {
                    VERIFY(dmMoved.insert(nodes[i]) != nullptr);
                }
            }
            HashTableChecker::ValidateRobinHoodTable(dmMoved);

            for (int i = 0; i < n / 2; ++i)
            {
                VERIFY(dmMoved.erase(nodes[i]->key) == true);
            }
            for (int i = n / 2; i < n; ++i)
            {
                DataProxy * p = dmMoved.search(nodes[i]->key);
                VERIFY(p != nullptr && p->m_pData == nodes[i]);
                dmMoved.remove(p);
            }
            VERIFY(dmMoved.empty() && dmMoved.head() == nullptr && dmMoved.tail() == nullptr);
        }

        // 4. UlistTable
        {
            UlistTable<Data> hm(64);
            VERIFY(hm.empty() && hm.size() == 0 && hm.head() == nullptr && hm.flush() == nullptr);
            VERIFY(hm.search(999999) == nullptr && hm.erase(999999) == nullptr);

            AssignContext ctx{true, 0};
            for (int i = 0; i < n; ++i)
            {
                VERIFY(hm.assign(&ctx, nodes[i]) == nodes[i]);
            }
            HashTableChecker::ValidateUlistTable(hm);

            for (int i = 0; i < 200; ++i)
            {
                VERIFY(hm.assign(&ctx, nodes[i]) == nodes[i]);
            }
            VERIFY(ctx.conflictCount == 200);

            ctx.allowCreate = false;
            StackDataNode dummy(-777777, -1);
            VERIFY(hm.assign(&ctx, dummy.ptr()) == nullptr);
            VERIFY(hm.size() == static_cast<size_t>(n));

            HashTableChecker::ValidateUlistTable(hm);

            hm.resize(16);
            hm.resize(static_cast<size_t>(n * 4));
            HashTableChecker::ValidateUlistTable(hm);

            for (int i = 0; i < n / 2; ++i)
            {
                VERIFY(hm.erase(nodes[i]->key) == nodes[i]);
            }
            HashTableChecker::ValidateUlistTable(hm);
            for (int i = n / 2; i < n; ++i)
            {
                hm.remove(nodes[i]);
            }
            VERIFY(hm.empty() && hm.head() == nullptr);

            for (int i = 0; i < 100; ++i) hm.insert(nodes[i]);
            VERIFY(hm.size() == 100);
            Data * pFlushed = hm.flush();
            VERIFY(pFlushed != nullptr && hm.empty() && hm.head() == nullptr);
        }

        // 5. HlistTable
        {
            HlistTable<Data> ht(64);
            VERIFY(ht.empty() && ht.size() == 0 && ht.capacity() == 64);
            VERIFY(ht.search(999999) == nullptr && ht.erase(999999) == nullptr);

            AssignContext ctx{true, 0};
            for (int i = 0; i < n; ++i)
            {
                VERIFY(ht.assign(&ctx, nodes[i]) == nodes[i]);
            }
            HashTableChecker::ValidateHlistTable(ht);

            for (int i = 0; i < 200; ++i)
            {
                VERIFY(ht.assign(&ctx, nodes[i]) == nodes[i]);
            }
            VERIFY(ctx.conflictCount == 200);

            ht.resize(static_cast<size_t>(n * 4));
            HashTableChecker::ValidateHlistTable(ht);

            VERIFY(ht.size() == static_cast<size_t>(n));
            HashTableChecker::ValidateHlistTable(ht);

            for (int i = 0; i < n / 2; ++i)
            {
                VERIFY(ht.erase(nodes[i]->key) == nodes[i]);
            }
            HashTableChecker::ValidateHlistTable(ht);
            for (int i = n / 2; i < n; ++i)
            {
                ht.remove(nodes[i]);
            }
            VERIFY(ht.empty() && ht.size() == 0);
        }

        // 6. SlistTable
        {
            SlistTable<Data> ht(64);
            VERIFY(ht.empty() && ht.size() == 0 && ht.capacity() == 64);
            VERIFY(ht.search(999999) == nullptr && ht.erase(999999) == nullptr);

            AssignContext ctx{true, 0};
            for (int i = 0; i < n; ++i)
            {
                VERIFY(ht.assign(&ctx, nodes[i]) == nodes[i]);
            }
            HashTableChecker::ValidateSlistTable(ht);

            for (int i = 0; i < 200; ++i)
            {
                VERIFY(ht.assign(&ctx, nodes[i]) == nodes[i]);
            }
            VERIFY(ctx.conflictCount == 200);

            ht.resize(static_cast<size_t>(n * 4));
            HashTableChecker::ValidateSlistTable(ht);

            VERIFY(ht.size() == static_cast<size_t>(n));
            HashTableChecker::ValidateSlistTable(ht);

            for (int i = 0; i < n / 2; ++i)
            {
                VERIFY(ht.erase(nodes[i]->key) == nodes[i]);
            }
            HashTableChecker::ValidateSlistTable(ht);
            for (int i = n / 2; i < n; ++i)
            {
                ht.remove(nodes[i]);
            }
            VERIFY(ht.empty() && ht.size() == 0);
        }
    }

    SwitchHashCollisionTier(HashCollisionTier::TIER1_LOW, nodes, n);
}

template <typename Tree, typename Checker, bool HasOrderStat, bool HasBackward = true>
void TestOrderedTreeOrSkipList(char const * name, BenchmarkDatasets const & ds)
{
    printf("[Phase 1.4] %-20s : All 5 Specialized Datasets & Structural Invariants...\n", name);
    int const n = ds.length;
    Data ** const randomArr = ds.randomOrder;
    Data ** const sortedArr = ds.sortedOrder;

    Tree map;
    Checker::Validate(map);

    // 1. 空容器边界检查
    VERIFY(map.empty() && map.size() == 0);
    VERIFY(map.head() == map.dirty());
    if constexpr (HasBackward)
    {
        VERIFY(map.tail() == map.dirty());
    }
    VERIFY(map.search(100) == map.dirty());
    VERIFY(map.erase(100) == map.dirty());
    VERIFY(map.greaterEqualBound(100) == map.dirty());
    VERIFY(map.greaterThanBound(100) == map.dirty());
    VERIFY(map.lessEqualBound(100) == map.dirty());
    VERIFY(map.lessThanBound(100) == map.dirty());
    if constexpr (HasOrderStat)
    {
        VERIFY(map.at(0) == map.dirty());
        VERIFY(map.rank(100) == static_cast<size_t>(-1));
    }

    // 2. 单节点 + INT_MIN / INT_MAX 极值插入、查找与删除性质检查
    StackDataNode extremeMin(INT_MIN, -100, 5);
    StackDataNode extremeMax(INT_MAX, -200, 5);
    Data * pMin = extremeMin.ptr();
    Data * pMax = extremeMax.ptr();

    map.insert(pMin);
    Checker::Validate(map);
    VERIFY(!map.empty() && map.size() == 1 && map.head() == pMin && map.min() == pMin);
    VERIFY(map.search(INT_MIN) == pMin);
    VERIFY(map.greaterEqualBound(INT_MIN) == pMin);
    VERIFY(map.greaterThanBound(INT_MIN) == map.dirty());
    VERIFY(map.lessEqualBound(INT_MIN) == pMin);
    VERIFY(map.lessThanBound(INT_MIN) == map.dirty());

    map.insert(pMax);
    Checker::Validate(map);
    VERIFY(map.size() == 2 && map.head() == pMin && map.min() == pMin);
    if constexpr (HasBackward)
    {
        VERIFY(map.tail() == pMax && map.max() == pMax);
    }
    VERIFY(map.greaterThanBound(INT_MIN) == pMax);
    VERIFY(map.lessThanBound(INT_MAX) == pMin);

    map.remove(pMin);
    Checker::Validate(map);
    map.remove(pMax);
    Checker::Validate(map);
    VERIFY(map.empty());

    // 3. 【场景 1: 随机序列 Rand】+ 高频树/跳表性质校验
    AssignContext ctx{true, 0};
    for (int i = 0; i < n; ++i)
    {
        VERIFY(map.assign(&ctx, randomArr[i]) == randomArr[i]);
        if (i < 128 || (i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }

    for (int i = 0; i < n; i += 10)
    {
        VERIFY(map.assign(&ctx, randomArr[i]) == randomArr[i]);
    }
    VERIFY(ctx.conflictCount == n / 10);
    Checker::Validate(map);

    ctx.allowCreate = false;
    StackDataNode failLow(sortedArr[0]->key - 99, -1, 3);
    StackDataNode failHigh(sortedArr[n - 1]->key + 99, -2, 3);
    StackDataNode failMid(100 + (n / 2) * 17 + 16, -3, 3);
    VERIFY(map.search(failLow.ptr()->key) == map.dirty());
    VERIFY(map.search(failHigh.ptr()->key) == map.dirty());
    VERIFY(map.search(failMid.ptr()->key) == map.dirty());

    VERIFY(map.assign(&ctx, failLow.ptr()) == nullptr);
    VERIFY(map.assign(&ctx, failHigh.ptr()) == nullptr);
    VERIFY(map.assign(&ctx, failMid.ptr()) == nullptr);
    VERIFY(map.erase(failLow.ptr()->key) == map.dirty());
    VERIFY(map.erase(failHigh.ptr()->key) == map.dirty());
    VERIFY(map.erase(failMid.ptr()->key) == map.dirty());
    VERIFY(map.size() == static_cast<size_t>(n));
    Checker::Validate(map);

    // 4. 正向/逆向遍历、四类 Bound 二分边界、at/rank 秩序统计校验
    int idx = 0;
    for (Data * p = map.head(); p != map.dirty(); p = map.forward(p))
    {
        VERIFY(p == sortedArr[idx++]);
    }
    VERIFY(idx == n);

    if constexpr (HasBackward)
    {
        idx = n - 1;
        for (Data * p = map.tail(); p != map.dirty(); p = map.backward(p))
        {
            VERIFY(p == sortedArr[idx--]);
        }
        VERIFY(idx == -1);
    }

    int const minKey = sortedArr[0]->key;
    int const maxKey = sortedArr[n - 1]->key;
    VERIFY(map.greaterEqualBound(minKey - 10) == sortedArr[0]);
    VERIFY(map.greaterThanBound(minKey - 10) == sortedArr[0]);
    VERIFY(map.lessEqualBound(minKey - 10) == map.dirty());
    VERIFY(map.lessThanBound(minKey - 10) == map.dirty());

    VERIFY(map.greaterEqualBound(maxKey + 10) == map.dirty());
    VERIFY(map.greaterThanBound(maxKey + 10) == map.dirty());
    VERIFY(map.lessEqualBound(maxKey + 10) == sortedArr[n - 1]);
    VERIFY(map.lessThanBound(maxKey + 10) == sortedArr[n - 1]);

    for (int i = 0; i < n; i += 11)
    {
        int const k = sortedArr[i]->key;
        VERIFY(map.greaterEqualBound(k) == sortedArr[i]);
        VERIFY(map.lessEqualBound(k) == sortedArr[i]);
        VERIFY(map.greaterThanBound(k) == (i + 1 < n ? sortedArr[i + 1] : map.dirty()));
        VERIFY(map.lessThanBound(k) == (i > 0     ? sortedArr[i - 1] : map.dirty()));

        if (i + 1 < n && k + 1 < sortedArr[i + 1]->key)
        {
            int const gapKey = k + 1;
            VERIFY(map.search(gapKey) == map.dirty());
            VERIFY(map.greaterEqualBound(gapKey) == sortedArr[i + 1]);
            VERIFY(map.greaterThanBound(gapKey) == sortedArr[i + 1]);
            VERIFY(map.lessEqualBound(gapKey) == sortedArr[i]);
            VERIFY(map.lessThanBound(gapKey) == sortedArr[i]);
        }
    }

    if constexpr (HasOrderStat)
    {
        for (int i = 0; i < n; i += 5)
        {
            VERIFY(map.at(static_cast<size_t>(i)) == sortedArr[i]);
            VERIFY(map.rank(sortedArr[i]->key) == static_cast<size_t>(i));
        }
        VERIFY(map.at(static_cast<size_t>(n)) == map.dirty());
        VERIFY(map.rank(minKey - 10) == static_cast<size_t>(-1));
        VERIFY(map.rank(maxKey + 10) == static_cast<size_t>(-1));
    }

    for (int i = 0; i < n / 2; ++i)
    {
        VERIFY(map.erase(randomArr[i]->key) == randomArr[i]);
        if ((i % 500) == 0) Checker::Validate(map);
    }
    for (int i = n / 2; i < n; ++i)
    {
        map.remove(randomArr[i]);
        if ((i % 500) == 0 || i == n - 1) Checker::Validate(map);
    }
    VERIFY(map.empty() && map.size() == 0);

    // 5. 【场景 2: 严格递增/递减顺序序列 Seq】+ 性质校验
    for (int i = 0; i < n; ++i)
    {
        map.insert(sortedArr[i]);
        if (i < 64 || (i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }
    for (int i = 0; i < n; ++i)
    {
        VERIFY(map.erase(sortedArr[i]->key) == sortedArr[i]);
        if ((i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }
    VERIFY(map.empty());

    // 6. 【场景 3: 首尾交替拉链序列 ZigZag (高频双旋对抗)】+ 性质校验
    RestoreSkipListLevels(randomArr, n);
    for (int i = 0; i < n; ++i)
    {
        map.insert(ds.zigzagOrder[i]);
        if (i < 64 || (i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }
    for (int i = 0; i < n; ++i)
    {
        map.remove(ds.zigzagOrder[i]);
        if ((i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }
    VERIFY(map.empty());

    // 7. 【场景 4: 位逆序范德科皮特序列 BitRev (跨层均匀比例打击)】+ 性质校验
    RestoreSkipListLevels(randomArr, n);
    for (int i = 0; i < n; ++i)
    {
        map.insert(ds.bitRevOrder[i]);
        if (i < 64 || (i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }
    for (int i = 0; i < n; ++i)
    {
        VERIFY(map.erase(ds.bitRevOrder[i]->key) == ds.bitRevOrder[i]);
        if ((i % 500) == 0 || i == n - 1)
        {
            Checker::Validate(map);
        }
    }
    VERIFY(map.empty());

    // 8. 【场景 5: 局部微乱序分块 + 90/10 热点访问 ZipfHot】+ 性质校验
    RestoreSkipListLevels(randomArr, n);
    for (int i = 0; i < n; ++i)
    {
        map.insert(ds.chunkedOrder[i]);
    }
    Checker::Validate(map);
    for (int i = 0; i < n; ++i)
    {
        VERIFY(map.search(ds.zipfQueryOrder[i]->key) == ds.zipfQueryOrder[i]);
    }
    for (int i = 0; i < n; ++i)
    {
        map.remove(ds.chunkedOrder[i]);
    }
    Checker::Validate(map);
    VERIFY(map.empty());
}

void TestBPlusTree(BenchmarkDatasets const & ds)
{
    printf("[Phase 1.4] %-20s : All 5 Specialized Datasets & Structural Invariants...\n", "BPlusTree");
    int const n = ds.length;
    Data ** const randomArr = ds.randomOrder;
    Data ** const sortedArr = ds.sortedOrder;

    BPlusTree<DataProxy> map;
    BPlusTreeChecker::Validate(map);

    // 1. 空容器边界检查
    VERIFY(map.empty() && map.size() == 0);
    VERIFY(map.head() == map.dirty() && map.tail() == map.dirty());
    VERIFY(map.search(100) == map.dirty());
    VERIFY(map.erase(100) == false);
    VERIFY(map.greaterEqualBound(100) == map.dirty());
    VERIFY(map.greaterThanBound(100) == map.dirty());
    VERIFY(map.lessEqualBound(100) == map.dirty());
    VERIFY(map.lessThanBound(100) == map.dirty());
    VERIFY(map.at(0) == map.dirty());
    VERIFY(map.rank(100) == static_cast<size_t>(-1));

    // 2. 单节点 + INT_MIN / INT_MAX 极值插入、查找与删除性质检查
    StackDataNode extremeMin(INT_MIN, -100, 5);
    StackDataNode extremeMax(INT_MAX, -200, 5);
    Data * pMin = extremeMin.ptr();
    Data * pMax = extremeMax.ptr();

    DataProxy * pMinSlot = map.insert(pMin);
    BPlusTreeChecker::Validate(map);
    VERIFY(pMinSlot != nullptr && pMinSlot->m_pData == pMin);
    VERIFY(!map.empty() && map.size() == 1 && map.head()->m_pData == pMin && map.min()->m_pData == pMin);
    VERIFY(map.search(INT_MIN)->m_pData == pMin);
    VERIFY(map.greaterEqualBound(INT_MIN)->m_pData == pMin);
    VERIFY(map.greaterThanBound(INT_MIN) == map.dirty());
    VERIFY(map.lessEqualBound(INT_MIN)->m_pData == pMin);
    VERIFY(map.lessThanBound(INT_MIN) == map.dirty());

    DataProxy * pMaxSlot = map.insert(pMax);
    BPlusTreeChecker::Validate(map);
    VERIFY(pMaxSlot != nullptr && pMaxSlot->m_pData == pMax);
    VERIFY(map.size() == 2 && map.head()->m_pData == pMin && map.tail()->m_pData == pMax);
    VERIFY(map.greaterThanBound(INT_MIN)->m_pData == pMax);
    VERIFY(map.lessThanBound(INT_MAX)->m_pData == pMin);

    map.remove(map.search(INT_MIN));
    BPlusTreeChecker::Validate(map);
    map.remove(map.search(INT_MAX));
    BPlusTreeChecker::Validate(map);
    VERIFY(map.empty());

    // 3. 【场景 1: 随机序列 Rand】+ 高频 B+ 树性质校验
    AssignContext ctx{true, 0};
    for (int i = 0; i < n; ++i)
    {
        DataProxy * p = map.assign(&ctx, randomArr[i]);
        VERIFY(p != nullptr && p->m_pData == randomArr[i]);
        if (i < 128 || (i % 500) == 0 || i == n - 1)
        {
            BPlusTreeChecker::Validate(map);
        }
    }

    for (int i = 0; i < n; i += 10)
    {
        DataProxy * p = map.assign(&ctx, randomArr[i]);
        VERIFY(p != nullptr && p->m_pData == randomArr[i]);
    }
    VERIFY(ctx.conflictCount == n / 10);
    BPlusTreeChecker::Validate(map);

    ctx.allowCreate = false;
    StackDataNode failLow(sortedArr[0]->key - 99, -1, 3);
    StackDataNode failHigh(sortedArr[n - 1]->key + 99, -2, 3);
    StackDataNode failMid(100 + (n / 2) * 17 + 16, -3, 3);
    VERIFY(map.search(failLow.ptr()->key) == map.dirty());
    VERIFY(map.search(failHigh.ptr()->key) == map.dirty());
    VERIFY(map.search(failMid.ptr()->key) == map.dirty());

    VERIFY(map.assign(&ctx, failLow.ptr()) == nullptr);
    VERIFY(map.assign(&ctx, failHigh.ptr()) == nullptr);
    VERIFY(map.assign(&ctx, failMid.ptr()) == nullptr);
    VERIFY(map.erase(failLow.ptr()->key) == false);
    VERIFY(map.erase(failHigh.ptr()->key) == false);
    VERIFY(map.erase(failMid.ptr()->key) == false);
    VERIFY(map.size() == static_cast<size_t>(n));
    BPlusTreeChecker::Validate(map);

    // 4. 正向/逆向遍历、四类 Bound 二分边界、at/rank 秩序统计校验
    int idx = 0;
    for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p))
    {
        VERIFY(p->m_pData == sortedArr[idx++]);
    }
    VERIFY(idx == n);

    idx = n - 1;
    for (DataProxy * p = map.tail(); p != map.dirty(); p = map.backward(p))
    {
        VERIFY(p->m_pData == sortedArr[idx--]);
    }
    VERIFY(idx == -1);

    int const minKey = sortedArr[0]->key;
    int const maxKey = sortedArr[n - 1]->key;
    VERIFY(map.greaterEqualBound(minKey - 10)->m_pData == sortedArr[0]);
    VERIFY(map.greaterThanBound(minKey - 10)->m_pData == sortedArr[0]);
    VERIFY(map.lessEqualBound(minKey - 10) == map.dirty());
    VERIFY(map.lessThanBound(minKey - 10) == map.dirty());

    VERIFY(map.greaterEqualBound(maxKey + 10) == map.dirty());
    VERIFY(map.greaterThanBound(maxKey + 10) == map.dirty());
    VERIFY(map.lessEqualBound(maxKey + 10)->m_pData == sortedArr[n - 1]);
    VERIFY(map.lessThanBound(maxKey + 10)->m_pData == sortedArr[n - 1]);

    for (int i = 0; i < n; i += 11)
    {
        int const k = sortedArr[i]->key;
        VERIFY(map.greaterEqualBound(k)->m_pData == sortedArr[i]);
        VERIFY(map.lessEqualBound(k)->m_pData == sortedArr[i]);
        if (i + 1 < n) VERIFY(map.greaterThanBound(k)->m_pData == sortedArr[i + 1]);
        else           VERIFY(map.greaterThanBound(k) == map.dirty());
        if (i > 0)     VERIFY(map.lessThanBound(k)->m_pData == sortedArr[i - 1]);
        else           VERIFY(map.lessThanBound(k) == map.dirty());

        if (i + 1 < n && k + 1 < sortedArr[i + 1]->key)
        {
            int const gapKey = k + 1;
            VERIFY(map.search(gapKey) == map.dirty());
            VERIFY(map.greaterEqualBound(gapKey)->m_pData == sortedArr[i + 1]);
            VERIFY(map.greaterThanBound(gapKey)->m_pData == sortedArr[i + 1]);
            VERIFY(map.lessEqualBound(gapKey)->m_pData == sortedArr[i]);
            VERIFY(map.lessThanBound(gapKey)->m_pData == sortedArr[i]);
        }
    }

    for (int i = 0; i < n; i += 5)
    {
        VERIFY(map.at(static_cast<size_t>(i))->m_pData == sortedArr[i]);
        VERIFY(map.rank(sortedArr[i]->key) == static_cast<size_t>(i));
    }
    VERIFY(map.at(static_cast<size_t>(n)) == map.dirty());
    VERIFY(map.rank(minKey - 10) == static_cast<size_t>(-1));
    VERIFY(map.rank(maxKey + 10) == static_cast<size_t>(-1));

    // 移动构造测试
    BPlusTree<DataProxy> movedMap(static_cast<BPlusTree<DataProxy> &&>(map));
    VERIFY(map.empty() && movedMap.size() == static_cast<size_t>(n));
    BPlusTreeChecker::Validate(movedMap);

    for (int i = 0; i < n / 2; ++i)
    {
        VERIFY(movedMap.erase(randomArr[i]->key) == true);
        if ((i % 500) == 0) BPlusTreeChecker::Validate(movedMap);
    }
    for (int i = n / 2; i < n; ++i)
    {
        DataProxy * p = movedMap.search(randomArr[i]->key);
        VERIFY(p != nullptr && p->m_pData == randomArr[i]);
        movedMap.remove(p);
        if ((i % 500) == 0 || i == n - 1) BPlusTreeChecker::Validate(movedMap);
    }
    VERIFY(movedMap.empty() && movedMap.size() == 0);

    // 5. 【场景 2 ~ 5: Seq / ZigZag / BitRev / ZipfHot】+ 性质校验
    Data ** specialArrs[3] = { ds.sortedOrder, ds.zigzagOrder, ds.bitRevOrder };
    for (int s = 0; s < 3; ++s)
    {
        Data ** arr = specialArrs[s];
        for (int i = 0; i < n; ++i)
        {
            movedMap.insert(arr[i]);
            if (i < 64 || (i % 500) == 0 || i == n - 1)
            {
                BPlusTreeChecker::Validate(movedMap);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            VERIFY(movedMap.erase(arr[i]->key) == true);
            if ((i % 500) == 0 || i == n - 1)
            {
                BPlusTreeChecker::Validate(movedMap);
            }
        }
        VERIFY(movedMap.empty());
    }

    for (int i = 0; i < n; ++i)
    {
        movedMap.insert(ds.chunkedOrder[i]);
    }
    BPlusTreeChecker::Validate(movedMap);
    for (int i = 0; i < n; ++i)
    {
        VERIFY(movedMap.search(ds.zipfQueryOrder[i]->key)->m_pData == ds.zipfQueryOrder[i]);
    }
    for (int i = 0; i < n; ++i)
    {
        movedMap.remove(movedMap.search(ds.chunkedOrder[i]->key));
    }
    BPlusTreeChecker::Validate(movedMap);
    VERIFY(movedMap.empty());
}

void TestRadixTree(BenchmarkDatasets const & ds)
{
    printf("[Phase 1.4] %-20s : All 5 Specialized Datasets & Structural Invariants...\n", "RadixTree");
    int const n = ds.length;
    Data ** const randomArr = ds.randomOrder;
    Data ** const sortedArr = ds.sortedOrder;

    RadixTree<DataProxy> map;
    RadixTreeChecker::Validate(map);

    // 1. 空容器边界检查
    VERIFY(map.empty() && map.size() == 0);
    VERIFY(map.head() == map.dirty() && map.tail() == map.dirty());
    VERIFY(map.search(100) == map.dirty());
    VERIFY(map.erase(100) == false);
    VERIFY(map.greaterEqualBound(100) == map.dirty());
    VERIFY(map.greaterThanBound(100) == map.dirty());
    VERIFY(map.lessEqualBound(100) == map.dirty());
    VERIFY(map.lessThanBound(100) == map.dirty());

    // 2. 单节点 + INT_MIN / INT_MAX 极值插入、查找与删除性质检查
    StackDataNode extremeMin(INT_MIN, -100, 5);
    StackDataNode extremeMax(INT_MAX, -200, 5);
    Data * pMin = extremeMin.ptr();
    Data * pMax = extremeMax.ptr();

    DataProxy * pMinSlot = map.insert(pMin);
    RadixTreeChecker::Validate(map);
    VERIFY(pMinSlot != nullptr && pMinSlot->m_pData == pMin);
    VERIFY(!map.empty() && map.size() == 1 && map.head()->m_pData == pMin && map.min()->m_pData == pMin);
    VERIFY(map.search(INT_MIN)->m_pData == pMin);
    VERIFY(map.greaterEqualBound(INT_MIN)->m_pData == pMin);
    VERIFY(map.greaterThanBound(INT_MIN) == map.dirty());
    VERIFY(map.lessEqualBound(INT_MIN)->m_pData == pMin);
    VERIFY(map.lessThanBound(INT_MIN) == map.dirty());

    DataProxy * pMaxSlot = map.insert(pMax);
    RadixTreeChecker::Validate(map);
    VERIFY(pMaxSlot != nullptr && pMaxSlot->m_pData == pMax);
    VERIFY(map.size() == 2 && map.head()->m_pData == pMin && map.tail()->m_pData == pMax);
    VERIFY(map.greaterThanBound(INT_MIN)->m_pData == pMax);
    VERIFY(map.lessThanBound(INT_MAX)->m_pData == pMin);

    map.remove(map.search(INT_MIN));
    RadixTreeChecker::Validate(map);
    map.remove(map.search(INT_MAX));
    RadixTreeChecker::Validate(map);
    VERIFY(map.empty());

    // 3. 【场景 1: 随机序列 Rand】+ 高频基数树性质校验
    AssignContext ctx{true, 0};
    for (int i = 0; i < n; ++i)
    {
        DataProxy * p = map.assign(&ctx, randomArr[i]);
        VERIFY(p != nullptr && p->m_pData == randomArr[i]);
        if (i < 128 || (i % 500) == 0 || i == n - 1)
        {
            RadixTreeChecker::Validate(map);
        }
    }

    for (int i = 0; i < n; i += 10)
    {
        DataProxy * p = map.assign(&ctx, randomArr[i]);
        VERIFY(p != nullptr && p->m_pData == randomArr[i]);
    }
    VERIFY(ctx.conflictCount == n / 10);
    RadixTreeChecker::Validate(map);

    ctx.allowCreate = false;
    StackDataNode failLow(sortedArr[0]->key - 99, -1, 3);
    StackDataNode failHigh(sortedArr[n - 1]->key + 99, -2, 3);
    StackDataNode failMid(100 + (n / 2) * 17 + 16, -3, 3);
    VERIFY(map.search(failLow.ptr()->key) == map.dirty());
    VERIFY(map.search(failHigh.ptr()->key) == map.dirty());
    VERIFY(map.search(failMid.ptr()->key) == map.dirty());

    VERIFY(map.assign(&ctx, failLow.ptr()) == nullptr);
    VERIFY(map.assign(&ctx, failHigh.ptr()) == nullptr);
    VERIFY(map.assign(&ctx, failMid.ptr()) == nullptr);
    VERIFY(map.erase(failLow.ptr()->key) == false);
    VERIFY(map.erase(failHigh.ptr()->key) == false);
    VERIFY(map.erase(failMid.ptr()->key) == false);
    VERIFY(map.size() == static_cast<size_t>(n));
    RadixTreeChecker::Validate(map);

    // 4. 正向/逆向遍历、四类 Bound 二分边界校验
    int idx = 0;
    for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p))
    {
        VERIFY(p->m_pData == sortedArr[idx++]);
    }
    VERIFY(idx == n);

    idx = n - 1;
    for (DataProxy * p = map.tail(); p != map.dirty(); p = map.backward(p))
    {
        VERIFY(p->m_pData == sortedArr[idx--]);
    }
    VERIFY(idx == -1);

    int const minKey = sortedArr[0]->key;
    int const maxKey = sortedArr[n - 1]->key;
    VERIFY(map.greaterEqualBound(minKey - 10)->m_pData == sortedArr[0]);
    VERIFY(map.greaterThanBound(minKey - 10)->m_pData == sortedArr[0]);
    VERIFY(map.lessEqualBound(minKey - 10) == map.dirty());
    VERIFY(map.lessThanBound(minKey - 10) == map.dirty());

    VERIFY(map.greaterEqualBound(maxKey + 10) == map.dirty());
    VERIFY(map.greaterThanBound(maxKey + 10) == map.dirty());
    VERIFY(map.lessEqualBound(maxKey + 10)->m_pData == sortedArr[n - 1]);
    VERIFY(map.lessThanBound(maxKey + 10)->m_pData == sortedArr[n - 1]);

    for (int i = 0; i < n; i += 11)
    {
        int const k = sortedArr[i]->key;
        VERIFY(map.greaterEqualBound(k)->m_pData == sortedArr[i]);
        VERIFY(map.lessEqualBound(k)->m_pData == sortedArr[i]);
        if (i + 1 < n) VERIFY(map.greaterThanBound(k)->m_pData == sortedArr[i + 1]);
        else           VERIFY(map.greaterThanBound(k) == map.dirty());
        if (i > 0)     VERIFY(map.lessThanBound(k)->m_pData == sortedArr[i - 1]);
        else           VERIFY(map.lessThanBound(k) == map.dirty());

        if (i + 1 < n && k + 1 < sortedArr[i + 1]->key)
        {
            int const gapKey = k + 1;
            VERIFY(map.search(gapKey) == map.dirty());
            VERIFY(map.greaterEqualBound(gapKey)->m_pData == sortedArr[i + 1]);
            VERIFY(map.greaterThanBound(gapKey)->m_pData == sortedArr[i + 1]);
            VERIFY(map.lessEqualBound(gapKey)->m_pData == sortedArr[i]);
            VERIFY(map.lessThanBound(gapKey)->m_pData == sortedArr[i]);
        }
    }

    // 移动构造测试
    RadixTree<DataProxy> movedMap(static_cast<RadixTree<DataProxy> &&>(map));
    VERIFY(map.empty() && movedMap.size() == static_cast<size_t>(n));
    RadixTreeChecker::Validate(movedMap);

    for (int i = 0; i < n / 2; ++i)
    {
        VERIFY(movedMap.erase(randomArr[i]->key) == true);
        if ((i % 500) == 0) RadixTreeChecker::Validate(movedMap);
    }
    for (int i = n / 2; i < n; ++i)
    {
        DataProxy * p = movedMap.search(randomArr[i]->key);
        VERIFY(p != nullptr && p->m_pData == randomArr[i]);
        movedMap.remove(p);
        if ((i % 500) == 0 || i == n - 1) RadixTreeChecker::Validate(movedMap);
    }
    VERIFY(movedMap.empty() && movedMap.size() == 0);

    // 5. 【场景 2 ~ 5: Seq / ZigZag / BitRev / ZipfHot】+ 性质校验
    Data ** specialArrs[3] = { ds.sortedOrder, ds.zigzagOrder, ds.bitRevOrder };
    for (int s = 0; s < 3; ++s)
    {
        Data ** arr = specialArrs[s];
        for (int i = 0; i < n; ++i)
        {
            movedMap.insert(arr[i]);
            if (i < 64 || (i % 500) == 0 || i == n - 1)
            {
                RadixTreeChecker::Validate(movedMap);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            VERIFY(movedMap.erase(arr[i]->key) == true);
            if ((i % 500) == 0 || i == n - 1)
            {
                RadixTreeChecker::Validate(movedMap);
            }
        }
        VERIFY(movedMap.empty());
    }

    for (int i = 0; i < n; ++i)
    {
        movedMap.insert(ds.chunkedOrder[i]);
    }
    RadixTreeChecker::Validate(movedMap);
    for (int i = 0; i < n; ++i)
    {
        VERIFY(movedMap.search(ds.zipfQueryOrder[i]->key)->m_pData == ds.zipfQueryOrder[i]);
    }
    for (int i = 0; i < n; ++i)
    {
        movedMap.remove(movedMap.search(ds.chunkedOrder[i]->key));
    }
    RadixTreeChecker::Validate(movedMap);
    VERIFY(movedMap.empty());
}

void TestSplayTree(BenchmarkDatasets const & ds)
{
    printf("[Phase 1.4] %-20s : All 5 Specialized Datasets & Splay-to-Root Invariants...\n", "SplayTree");
    int const n = ds.length;
    Data ** const randomArr = ds.randomOrder;
    Data ** const sortedArr = ds.sortedOrder;

    SplayTree<Data> st;
    SplayTreeChecker::Validate(st, 0);

    AssignContext ctx{true, 0};
    for (int i = 0; i < n; ++i)
    {
        VERIFY(st.assign(&ctx, randomArr[i]) == randomArr[i]);
        VERIFY(st.root() == randomArr[i]);
        if ((i & 255) == 0 || i == n - 1)
        {
            SplayTreeChecker::Validate(st, static_cast<size_t>(i + 1));
        }
    }
    for (int i = 0; i < n; ++i)
    {
        VERIFY(st.erase(randomArr[i]->key) == randomArr[i]);
    }
    SplayTreeChecker::Validate(st, 0);

    Data ** specialArrs[3] = { ds.sortedOrder, ds.zigzagOrder, ds.bitRevOrder };
    for (int s = 0; s < 3; ++s)
    {
        Data ** arr = specialArrs[s];
        for (int i = 0; i < n; ++i)
        {
            st.insert(arr[i]);
            VERIFY(st.root() == arr[i]);
        }
        SplayTreeChecker::Validate(st, static_cast<size_t>(n));
        VERIFY(st.min() == sortedArr[0] && st.max() == sortedArr[n - 1]);
        for (int i = 0; i < n; ++i)
        {
            st.remove(arr[i]);
        }
        SplayTreeChecker::Validate(st, 0);
    }
}

void TestCascadingAdversarialTopologies()
{
    printf("[Phase 1.5] AVL, SBT & WBT Adversarial Sawtooth & Sliding-Window Cascading Stress Test...\n");
    constexpr int ADV_COUNT = 512;
    StackDataNode * pool = static_cast<StackDataNode *>(g_oAllocator.allocate(sizeof(StackDataNode) * ADV_COUNT));
    for (int i = 0; i < ADV_COUNT; ++i)
    {
        construct<StackDataNode>(pool + i, i * 10, i, 4);
    }

    AVLTree<Data>             avl;
    AVLTree1<Data>            avl1;
    SizeBalancedTree<Data>    sbt;
    SizeBalancedTree1<Data>   sbt1;
    WeightBalancedTree<Data>  wbt;
    WeightBalancedTree1<Data> wbt1;

    auto runAdversarial = [&](auto & tree, auto checker) {
        for (int i = 0; i < ADV_COUNT; ++i)
        {
            int idx = (i * 317) & (ADV_COUNT - 1);
            tree.insert(pool[idx].ptr());
            checker.Validate(tree);
        }
        for (int round = 0; round < 4; ++round)
        {
            for (int i = round; i < ADV_COUNT; i += 3)
            {
                tree.remove(pool[i].ptr());
                checker.Validate(tree);
            }
            for (int i = round; i < ADV_COUNT; i += 3)
            {
                tree.insert(pool[i].ptr());
                checker.Validate(tree);
            }
        }
        for (int i = 0; i < ADV_COUNT; ++i)
        {
            VERIFY(tree.erase(pool[i].ptr()->key) == pool[i].ptr());
            if ((i & 31) == 0 || i == ADV_COUNT - 1)
            {
                checker.Validate(tree);
            }
        }
        VERIFY(tree.empty());
    };

    runAdversarial(avl,  AVLTreeChecker{});
    runAdversarial(avl1, AVLTree1Checker{});
    runAdversarial(sbt,  SBTChecker{});
    runAdversarial(sbt1, SBTChecker{});
    runAdversarial(wbt,  WBTChecker{});
    runAdversarial(wbt1, WBTChecker{});

    g_oAllocator.deallocate(pool);
}

// ============================================================================
// PHASE 3: 百万级 (N = 1,000,000) 全景大表 (采用 Best-of-N 多轮采样滤除系统中断抖动)
// ============================================================================

inline void KeepMinSample(double & bestVal, double sampleVal) noexcept
{
    if (sampleVal >= 0.0 && (bestVal <= 0.0 || sampleVal < bestVal))
    {
        bestVal = sampleVal;
    }
}

struct LinearOrHeapRow
{
    char const * label;
    double pushTailMs;
    double forwardMs;
    double backwardMs;
    double popHeadMs;
    double pushHeadMs;
    double popTailMs;

    void mergeMin(LinearOrHeapRow const & sample) noexcept
    {
        KeepMinSample(pushTailMs, sample.pushTailMs);
        KeepMinSample(forwardMs,  sample.forwardMs);
        KeepMinSample(backwardMs, sample.backwardMs);
        KeepMinSample(popHeadMs,  sample.popHeadMs);
        KeepMinSample(pushHeadMs, sample.pushHeadMs);
        KeepMinSample(popTailMs,  sample.popTailMs);
    }
};

void PrintLinearAndHeapHeader(int count)
{
    printf("\n===========================================================================================================\n");
    printf(" TABLE 1: Million-Scale Lists / Stacks / Queues vs. Heaps Comparison (N = %d, Best of %d Runs)\n",
           count, BENCH_REPEAT_ROUNDS);
    printf("===========================================================================================================\n");
    printf(" %-28s | %11s | %11s | %11s | %11s | %11s | %11s\n",
           "Container [Category]", "push/Tail", "forward", "backward", "pop/Head", "pushHead", "popTail");
    printf("------------------------------+-------------+-------------+-------------+-------------+-------------+-------------\n");
}

void PrintLinearOrHeapRow(LinearOrHeapRow const & r)
{
    auto fmt = [](char * buf, size_t sz, double val) {
        if (val < 0.0) snprintf(buf, sz, "%11s", "N/A");
        else           snprintf(buf, sz, "%8.2f ms", val);
    };
    char b1[24], b2[24], b3[24], b4[24], b5[24], b6[24];
    fmt(b1, sizeof(b1), r.pushTailMs);
    fmt(b2, sizeof(b2), r.forwardMs);
    fmt(b3, sizeof(b3), r.backwardMs);
    fmt(b4, sizeof(b4), r.popHeadMs);
    fmt(b5, sizeof(b5), r.pushHeadMs);
    fmt(b6, sizeof(b6), r.popTailMs);

    printf(" %-28s | %11s | %11s | %11s | %11s | %11s | %11s\n",
           r.label, b1, b2, b3, b4, b5, b6);
    fflush(stdout);
}

template <typename StackType, bool HasForward = true>
LinearOrHeapRow ProfileStack(char const * label, Data * nodes[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(nodes, length);
    LinearOrHeapRow best{label, 0, -1.0, -1.0, 0, -1.0, -1.0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        LinearOrHeapRow r{label, 0, -1.0, -1.0, 0, -1.0, -1.0};
        StackType stack;
        r.pushTailMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) stack.push(nodes[i]);
        });
        if constexpr (HasForward)
        {
            r.forwardMs = MeasureMs([&]() {
                int c = 0;
                for (Data * p = stack.head(); p != stack.dirty(); p = stack.forward(p)) ++c;
                VERIFY(c == length);
            });
        }
        r.popHeadMs = MeasureMs([&]() {
            for (int i = length - 1; i >= 0; --i)
            {
                Data * p = stack.pop();
                VERIFY(p == nodes[i]);
            }
        });
        best.mergeMin(r);
    }
    return best;
}

template <typename QueueType, bool HasBidirectional>
LinearOrHeapRow ProfileQueue(char const * label, Data * nodes[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(nodes, length);
    LinearOrHeapRow best{label, 0, 0, -1.0, 0, -1.0, -1.0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        LinearOrHeapRow r{label, 0, 0, -1.0, 0, -1.0, -1.0};
        QueueType queue;
        r.pushTailMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) queue.pushTail(nodes[i]);
        });
        r.forwardMs = MeasureMs([&]() {
            Data const * pDirty = queue.dirty();
            int i = 0;
            for (Data * p = queue.head(); p != pDirty; p = queue.forward(p))
            {
                VERIFY(p == nodes[i++]);
            }
            VERIFY(i == length);
        });
        if constexpr (HasBidirectional)
        {
            r.backwardMs = MeasureMs([&]() {
                Data const * pDirty = queue.dirty();
                int i = length - 1;
                for (Data * p = queue.tail(); p != pDirty; p = queue.backward(p))
                {
                    VERIFY(p == nodes[i--]);
                }
                VERIFY(i == -1);
            });
        }
        r.popHeadMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = queue.popHead();
                VERIFY(p == nodes[i]);
            }
        });
        if constexpr (HasBidirectional)
        {
            r.pushHeadMs = MeasureMs([&]() {
                for (int i = 0; i < length; ++i) queue.pushHead(nodes[i]);
            });
            r.popTailMs = MeasureMs([&]() {
                for (int i = 0; i < length; ++i)
                {
                    Data * p = queue.popTail();
                    VERIFY(p == nodes[i]);
                }
            });
        }
        best.mergeMin(r);
    }
    return best;
}

LinearOrHeapRow ProfileFlushQueue(char const * label, Data * nodes[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(nodes, length);
    LinearOrHeapRow best{label, 0, 0, -1.0, 0, -1.0, -1.0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        LinearOrHeapRow r{label, 0, 0, -1.0, 0, -1.0, -1.0};
        FlushQueue<Data> fq;
        SlistStack<Data> list;
        r.pushTailMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) fq.push(nodes[i]);
        });
        r.popHeadMs = MeasureMs([&]() {
            list = fq.flush();
        });
        r.forwardMs = MeasureMs([&]() {
            int i = 0;
            for (Data * p = list.head(); p != list.dirty(); p = list.forward(p))
            {
                VERIFY(p == nodes[i++]);
            }
            VERIFY(i == length);
        });
        best.mergeMin(r);
    }
    return best;
}

template <typename HeapType>
LinearOrHeapRow ProfileHeap(char const * label, Data * nodes[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(nodes, length);
    LinearOrHeapRow best{label, 0, -1.0, -1.0, 0, -1.0, -1.0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        LinearOrHeapRow r{label, 0, -1.0, -1.0, 0, -1.0, -1.0};
        HeapType heap;
        r.pushTailMs = MeasureMs([&]() {
            int topVal = length;
            for (int i = 0; i < length; ++i)
            {
                Data * p = nodes[i];
                if (p->value < topVal) topVal = p->value;
                heap.push(p);
                VERIFY(heap.top()->value == topVal);
            }
        });
        r.popHeadMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                VERIFY(heap.top()->value == i);
                heap.pop();
            }
            VERIFY(heap.empty());
        });
        best.mergeMin(r);
    }
    return best;
}

struct AssociativeRow
{
    char const * label;
    double assignMs;
    double searchMs;
    double geBoundMs;
    double forwardMs;
    double eraseKeyMs;
    double insertMs;
    double removePtrMs;

    void mergeMin(AssociativeRow const & sample) noexcept
    {
        KeepMinSample(assignMs,    sample.assignMs);
        KeepMinSample(searchMs,    sample.searchMs);
        KeepMinSample(geBoundMs,   sample.geBoundMs);
        KeepMinSample(forwardMs,   sample.forwardMs);
        KeepMinSample(eraseKeyMs,  sample.eraseKeyMs);
        KeepMinSample(insertMs,    sample.insertMs);
        KeepMinSample(removePtrMs, sample.removePtrMs);
    }
};

void PrintAssociativeHeader(char const * title, int count)
{
    printf("\n====================================================================================================================\n");
    printf(" %s (N = %d, Best of %d Runs)\n", title, count, BENCH_REPEAT_ROUNDS);
    printf("====================================================================================================================\n");
    printf(" %-32s | %10s | %10s | %10s | %10s | %10s | %10s | %10s\n",
           "Container [Scenario / Tier]", "assign(ms)", "search(ms)", "geBound(ms)", "forward(ms)", "erase(ms)", "insert(ms)", "remove(ms)");
    printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");
}

void PrintAssociativeRow(AssociativeRow const & r)
{
    char geBuf[16];
    char fwBuf[16];
    if (r.geBoundMs < 0.0) snprintf(geBuf, sizeof(geBuf), "%10s", "N/A");
    else                   snprintf(geBuf, sizeof(geBuf), "%10.2f", r.geBoundMs);

    if (r.forwardMs < 0.0) snprintf(fwBuf, sizeof(fwBuf), "%10s", "N/A");
    else                   snprintf(fwBuf, sizeof(fwBuf), "%10.2f", r.forwardMs);

    printf(" %-32s | %10.2f | %10.2f | %10s | %10s | %10.2f | %10.2f | %10.2f\n",
           r.label, r.assignMs, r.searchMs, geBuf, fwBuf, r.eraseKeyMs, r.insertMs, r.removePtrMs);
    fflush(stdout);
}

AssociativeRow ProfileSwissTable(char const * label, Data * arr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(arr, length);
    AssociativeRow best{label, 0, 0, -1.0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, -1.0, 0, 0, 0, 0};
        SwissTable<DataProxy> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.assign(nullptr, arr[i]);
                VERIFY(p->m_pData == arr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(arr[i]->key);
                VERIFY(p->m_pData == arr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                bool ok = map.erase(arr[i]->key);
                VERIFY(ok);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(arr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(arr[i]->key);
                map.remove(p);
            }
        });
        best.mergeMin(r);
    }
    return best;
}

AssociativeRow ProfileSimdFlatTable(char const * label, Data * arr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(arr, length);
    AssociativeRow best{label, 0, 0, -1.0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, -1.0, 0, 0, 0, 0};
        SimdFlatTable<DataProxy> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.assign(nullptr, arr[i]);
                VERIFY(p->m_pData == arr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(arr[i]->key);
                VERIFY(p->m_pData == arr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                bool ok = map.erase(arr[i]->key);
                VERIFY(ok);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(arr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(arr[i]->key);
                map.remove(p);
            }
        });
        best.mergeMin(r);
    }
    return best;
}

AssociativeRow ProfileRobinHoodTable(char const * label, Data * arr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(arr, length);
    AssociativeRow best{label, 0, 0, -1.0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, -1.0, 0, 0, 0, 0};
        RobinHoodTable<DataProxy> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.assign(nullptr, arr[i]);
                VERIFY(p->m_pData == arr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(arr[i]->key);
                VERIFY(p->m_pData == arr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                bool ok = map.erase(arr[i]->key);
                VERIFY(ok);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(arr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(arr[i]->key);
                map.remove(p);
            }
        });
        best.mergeMin(r);
    }
    return best;
}

AssociativeRow ProfileUlistTable(char const * label, Data * arr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(arr, length);
    AssociativeRow best{label, 0, 0, -1.0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, -1.0, 0, 0, 0, 0};
        UlistTable<Data> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.assign(nullptr, arr[i]);
                VERIFY(p == arr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.search(arr[i]->key);
                VERIFY(p == arr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (Data * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.erase(arr[i]->key);
                VERIFY(p == arr[i]);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(arr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.remove(arr[i]);
        });
        best.mergeMin(r);
    }
    return best;
}

AssociativeRow ProfileHlistTable(char const * label, Data * arr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(arr, length);
    AssociativeRow best{label, 0, 0, -1.0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, -1.0, 0, 0, 0, 0};
        HlistTable<Data> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.assign(nullptr, arr[i]);
                VERIFY(p == arr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.search(arr[i]->key);
                VERIFY(p == arr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (size_t j = 0; j < map.capacity(); ++j)
            {
                auto & b = map.bucket(j);
                for (Data * p = b.head(); p != b.dirty(); p = b.forward(p)) ++c;
            }
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.erase(arr[i]->key);
                VERIFY(p == arr[i]);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(arr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.remove(arr[i]);
        });
        best.mergeMin(r);
    }
    return best;
}

AssociativeRow ProfileSlistTable(char const * label, Data * arr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(arr, length);
    AssociativeRow best{label, 0, 0, -1.0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, -1.0, 0, 0, 0, 0};
        SlistTable<Data> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.assign(nullptr, arr[i]);
                VERIFY(p == arr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.search(arr[i]->key);
                VERIFY(p == arr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (size_t j = 0; j < map.capacity(); ++j)
            {
                auto & b = map.bucket(j);
                for (Data * p = b.head(); p != b.dirty(); p = b.forward(p)) ++c;
            }
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.erase(arr[i]->key);
                VERIFY(p == arr[i]);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(arr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.remove(arr[i]);
        });
        best.mergeMin(r);
    }
    return best;
}

__attribute__((noinline)) AssociativeRow ProfileBPlusTree(char const * label, Data * buildArr[], Data * queryArr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(buildArr, length);
    AssociativeRow best{label, 0, 0, 0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, 0, 0, 0, 0, 0};
        BPlusTree<DataProxy> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.assign(nullptr, buildArr[i]);
                VERIFY(p->m_pData == buildArr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(queryArr[i]->key);
                VERIFY(p->m_pData == queryArr[i]);
            }
        });
        r.geBoundMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.greaterEqualBound(queryArr[i]->key);
                VERIFY(p->m_pData == queryArr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                bool ok = map.erase(buildArr[i]->key);
                VERIFY(ok);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(buildArr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(buildArr[i]->key);
                map.remove(p);
            }
        });
        best.mergeMin(r);
    }
    return best;
}

__attribute__((noinline)) AssociativeRow ProfileRadixTree(char const * label, Data * buildArr[], Data * queryArr[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(buildArr, length);
    AssociativeRow best{label, 0, 0, 0, 0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        AssociativeRow r{label, 0, 0, 0, 0, 0, 0, 0};
        RadixTree<DataProxy> map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.assign(nullptr, buildArr[i]);
                VERIFY(p->m_pData == buildArr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(queryArr[i]->key);
                VERIFY(p->m_pData == queryArr[i]);
            }
        });
        r.geBoundMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.greaterEqualBound(queryArr[i]->key);
                VERIFY(p->m_pData == queryArr[i]);
            }
        });
        r.forwardMs = MeasureMs([&]() {
            int c = 0;
            for (DataProxy * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
            VERIFY(c == length);
        });
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                bool ok = map.erase(buildArr[i]->key);
                VERIFY(ok);
            }
        });
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(buildArr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                DataProxy * p = map.search(buildArr[i]->key);
                map.remove(p);
            }
        });
        best.mergeMin(r);
    }
    return best;
}

template <typename TreeType, bool HasForward = true, bool IsSkipList = false>
__attribute__((noinline)) AssociativeRow ProfileOrderedContainer(char const * label, Data * buildArr[], Data * queryArr[], Data * allNodes[], int length)
{
    AntiJitterEnvironment::WarmInputNodes(buildArr, length);
    AssociativeRow best{label, 0, 0, 0, -1.0, 0, 0, 0};
    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        if constexpr (IsSkipList)
        {
            RestoreSkipListLevels(allNodes, length);
        }
        AssociativeRow r{label, 0, 0, 0, -1.0, 0, 0, 0};
        TreeType map;
        r.assignMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.assign(nullptr, buildArr[i]);
                VERIFY(p == buildArr[i]);
            }
        });
        r.searchMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.search(queryArr[i]->key);
                VERIFY(p == queryArr[i]);
            }
        });
        r.geBoundMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.greaterEqualBound(queryArr[i]->key);
                VERIFY(p == queryArr[i]);
            }
        });
        if constexpr (HasForward)
        {
            r.forwardMs = MeasureMs([&]() {
                int c = 0;
                for (Data * p = map.head(); p != map.dirty(); p = map.forward(p)) ++c;
                VERIFY(c == length);
            });
        }
        r.eraseKeyMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i)
            {
                Data * p = map.erase(buildArr[i]->key);
                VERIFY(p == buildArr[i]);
            }
        });
        if constexpr (IsSkipList)
        {
            RestoreSkipListLevels(allNodes, length);
        }
        r.insertMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.insert(buildArr[i]);
        });
        r.removePtrMs = MeasureMs([&]() {
            for (int i = 0; i < length; ++i) map.remove(buildArr[i]);
        });
        best.mergeMin(r);
    }
    return best;
}

void RunOrderedScenarioSuite(char const * tag, Data * buildArr[], Data * queryArr[], Data * allNodes[], int length)
{
    char label[64];
    auto makeLabel = [&](char const * name) -> char const * {
        snprintf(label, sizeof(label), "%-19s [%s]", name, tag);
        return label;
    };

    PrintAssociativeRow(ProfileBPlusTree                                                 (makeLabel("BPlusTree"),           buildArr, queryArr, length));
    PrintAssociativeRow(ProfileRadixTree                                                 (makeLabel("RadixTree"),           buildArr, queryArr, length));
    PrintAssociativeRow(ProfileOrderedContainer<RedBlackTree<Data>>                      (makeLabel("RedBlackTree"),        buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<RedBlackTree1<Data>>                     (makeLabel("RedBlackTree1"),       buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<AVLTree<Data>>                           (makeLabel("AVLTree"),             buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<AVLTree1<Data>>                          (makeLabel("AVLTree1"),            buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<SizeBalancedTree<Data>>                  (makeLabel("SizeBalancedTree"),    buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<SizeBalancedTree1<Data>>                 (makeLabel("SizeBalancedTree1"),   buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<WeightBalancedTree<Data>>                (makeLabel("WeightBalancedTree"),  buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<WeightBalancedTree1<Data>>               (makeLabel("WeightBalancedTree1"), buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<ScapeGoatTree<Data>>                     (makeLabel("ScapeGoatTree"),       buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<SplayTree<Data>, false>                  (makeLabel("SplayTree"),           buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<SpanSkipList<Data>, true, true>          (makeLabel("SpanSkipList"),        buildArr, queryArr, allNodes, length));
    PrintAssociativeRow(ProfileOrderedContainer<SingleSkipList<Data>, true, true>        (makeLabel("SingleSkipList"),      buildArr, queryArr, allNodes, length));
}

// ============================================================================
// TABLE 2B: 真实生产级动态负载压测 (Steady-State Dynamic Churn & Mixed Hit/Miss Lookup)
// 1. 初始稳态工作集: 750,000 活跃元素 (哈希表处于 71.5% 高负载满组临界区)
// 2. hitSearch     : 500,000 次命中查询 (Positive Lookup)
// 3. missSearch    : 500,000 次未命中查询 (Negative Lookup: 250K 池外新 Key + 250K 邻近间隙 Key)
// 4. churnWindow   : 250,000 轮滑动窗口淘汰与新增 (250K erase 旧节点 + 250K assign 查重插入新节点)
// 5. postChurnMix  : 500,000 次抖动后混合查询 (250K 刚被淘汰的旧 Key 未命中查询 + 250K 刚插入的新 Key 命中查询)
// ============================================================================

struct DynamicChurnRow
{
    char const * label;
    double hitSearchMs;     // 500,000 次命中查询
    double missSearchMs;    // 500,000 次未命中查询 (抖动前)
    double churnWindowMs;   // 500,000 次高频交替 erase + assign (滑动窗口)
    double postChurnMixMs;  // 500,000 次抖动后交替查 (刚被删旧Key未命中 + 刚插入新Key命中)
    double totalDynamicMs;  // 4 项动态指标总耗时

    void mergeMin(DynamicChurnRow const & sample) noexcept
    {
        KeepMinSample(hitSearchMs,    sample.hitSearchMs);
        KeepMinSample(missSearchMs,   sample.missSearchMs);
        KeepMinSample(churnWindowMs,  sample.churnWindowMs);
        KeepMinSample(postChurnMixMs, sample.postChurnMixMs);
        KeepMinSample(totalDynamicMs, sample.totalDynamicMs);
    }
};

void PrintDynamicChurnHeader(int totalCount)
{
    int const steadyCount = (totalCount * 3) / 4;
    int const windowCount = totalCount - steadyCount;
    printf("\n====================================================================================================================\n");
    printf(" TABLE 2B: Steady-State Dynamic Churn & Mixed Hit/Miss Lookup (Steady = %d, Window = %d, Best of %d Runs)\n",
           steadyCount, windowCount, BENCH_REPEAT_ROUNDS);
    printf("====================================================================================================================\n");
    printf(" %-32s | %12s | %12s | %14s | %14s | %14s\n",
           "Container [Scenario / Tier]", "hit500K(ms)", "miss500K(ms)", "churn500K(ms)", "postMix500K(ms)", "totalDyn(ms)");
    printf("----------------------------------+--------------+--------------+----------------+----------------+----------------\n");
}

void PrintDynamicChurnRow(DynamicChurnRow const & r)
{
    printf(" %-32s | %12.2f | %12.2f | %14.2f | %14.2f | %14.2f\n",
           r.label, r.hitSearchMs, r.missSearchMs, r.churnWindowMs, r.postChurnMixMs, r.totalDynamicMs);
    fflush(stdout);
}

template <typename ProxyContainer, bool HasCapacityCtor = true>
__attribute__((noinline)) DynamicChurnRow ProfileProxyDynamicChurn(char const * label, Data * arr[], int totalLength)
{
    int const steadyCount = (totalLength * 3) / 4;      // 750,000 稳态活跃集
    int const windowCount = totalLength - steadyCount;  // 250,000 滑动窗口与未命中池

    AntiJitterEnvironment::WarmInputNodes(arr, totalLength);
    DynamicChurnRow best{label, 0, 0, 0, 0, 0};

    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        auto createMap = [&]() {
            if constexpr (HasCapacityCtor) return ProxyContainer(1048576);
            else                           return ProxyContainer();
        };
        ProxyContainer map = createMap();

        // 构建 750,000 稳态工作集
        for (int i = 0; i < steadyCount; ++i)
        {
            map.insert(arr[i]);
        }

        DynamicChurnRow r{label, 0, 0, 0, 0, 0};

        // 1. 500,000 次命中查询 (Positive Lookup)
        r.hitSearchMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                DataProxy * p1 = map.search(arr[i]->key);
                DataProxy * p2 = map.search(arr[windowCount + i]->key);
                VERIFY(p1 != nullptr && p1->m_pData == arr[i]);
                VERIFY(p2 != nullptr && p2->m_pData == arr[windowCount + i]);
            }
        });

        // 2. 500,000 次未命中查询 (Negative Lookup: 250K 池外 Key + 250K 负数偏移未命中 Key)
        r.missSearchMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                DataProxy * pMiss1 = map.search(arr[steadyCount + i]->key);
                DataProxy * pMiss2 = map.search(-arr[i]->key - 1);
                VERIFY(pMiss1 == map.dirty());
                VERIFY(pMiss2 == map.dirty());
            }
        });

        // 3. 500,000 次滑动窗口删旧插新 (250K erase 旧元素 + 250K assign 查重插入新元素)
        r.churnWindowMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                bool ok = map.erase(arr[i]->key);
                VERIFY(ok);
                DataProxy * pNew = map.assign(nullptr, arr[steadyCount + i]);
                VERIFY(pNew != nullptr && pNew->m_pData == arr[steadyCount + i]);
            }
        });

        // 4. 500,000 次抖动后混合查询 (250K 查刚刚被删掉的旧 Key 未命中 + 250K 查刚刚插入的新 Key 命中)
        r.postChurnMixMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                DataProxy * pEvictedMiss = map.search(arr[i]->key);
                DataProxy * pInsertedHit = map.search(arr[steadyCount + i]->key);
                VERIFY(pEvictedMiss == map.dirty());
                VERIFY(pInsertedHit != nullptr && pInsertedHit->m_pData == arr[steadyCount + i]);
            }
        });

        r.totalDynamicMs = r.hitSearchMs + r.missSearchMs + r.churnWindowMs + r.postChurnMixMs;
        best.mergeMin(r);
    }
    return best;
}

template <typename IntrusiveContainer, bool HasCapacityCtor = false, bool IsSkipList = false>
__attribute__((noinline)) DynamicChurnRow ProfileIntrusiveDynamicChurn(char const * label, Data * arr[], Data * allNodes[], int totalLength)
{
    int const steadyCount = (totalLength * 3) / 4;      // 750,000 稳态活跃集
    int const windowCount = totalLength - steadyCount;  // 250,000 滑动窗口与未命中池

    AntiJitterEnvironment::WarmInputNodes(arr, totalLength);
    DynamicChurnRow best{label, 0, 0, 0, 0, 0};

    for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
    {
        if constexpr (IsSkipList)
        {
            RestoreSkipListLevels(allNodes, totalLength);
        }

        auto createMap = [&]() {
            if constexpr (HasCapacityCtor) return IntrusiveContainer(1048576);
            else                           return IntrusiveContainer();
        };
        IntrusiveContainer map = createMap();

        // 构建 750,000 稳态工作集
        for (int i = 0; i < steadyCount; ++i)
        {
            map.insert(arr[i]);
        }

        DynamicChurnRow r{label, 0, 0, 0, 0, 0};

        // 1. 500,000 次命中查询
        r.hitSearchMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                Data * p1 = map.search(arr[i]->key);
                Data * p2 = map.search(arr[windowCount + i]->key);
                VERIFY(p1 == arr[i]);
                VERIFY(p2 == arr[windowCount + i]);
            }
        });

        // 2. 500,000 次未命中查询
        r.missSearchMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                Data * pMiss1 = map.search(arr[steadyCount + i]->key);
                Data * pMiss2 = map.search(-arr[i]->key - 1);
                VERIFY(pMiss1 == map.dirty());
                VERIFY(pMiss2 == map.dirty());
            }
        });

        // 3. 500,000 次滑动窗口删旧插新 (250K erase + 250K assign)
        r.churnWindowMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                Data * pErased = map.erase(arr[i]->key);
                VERIFY(pErased == arr[i]);
                Data * pNew = map.assign(nullptr, arr[steadyCount + i]);
                VERIFY(pNew == arr[steadyCount + i]);
            }
        });

        // 4. 500,000 次抖动后混合查询 (250K 查刚被删旧 Key 未命中 + 250K 查刚插入新 Key 命中)
        r.postChurnMixMs = MeasureMs([&]() {
            for (int i = 0; i < windowCount; ++i)
            {
                Data * pEvictedMiss = map.search(arr[i]->key);
                Data * pInsertedHit = map.search(arr[steadyCount + i]->key);
                VERIFY(pEvictedMiss == map.dirty());
                VERIFY(pInsertedHit == arr[steadyCount + i]);
            }
        });

        r.totalDynamicMs = r.hitSearchMs + r.missSearchMs + r.churnWindowMs + r.postChurnMixMs;
        best.mergeMin(r);
    }
    return best;
}

void RunDynamicChurnSuite(BenchmarkDatasets const & ds)
{
    int const n = ds.length;
    PrintDynamicChurnHeader(n);

    // 1. 哈希表三档冲突下的稳态高频删插交替 + 命中/未命中查询对比
    HashCollisionTier const tiers[3] = {
        HashCollisionTier::TIER1_LOW,
        HashCollisionTier::TIER2_NORMAL,
        HashCollisionTier::TIER3_SEVERE
    };
    char const * const tierTags[3] = { "Tier1:Low", "Tier2:Norm", "Tier3:High" };

    char label[64];
    auto makeLabel = [&](char const * name, char const * tag) -> char const * {
        snprintf(label, sizeof(label), "%-19s [%s]", name, tag);
        return label;
    };

    for (int t = 0; t < 3; ++t)
    {
        SwitchHashCollisionTier(tiers[t], ds.randomOrder, n);
        PrintDynamicChurnRow(ProfileProxyDynamicChurn<RobinHoodTable<DataProxy>, true>   (makeLabel("RobinHoodTable", tierTags[t]), ds.randomOrder, n));
        PrintDynamicChurnRow(ProfileProxyDynamicChurn<SwissTable<DataProxy>, true>       (makeLabel("SwissTable",     tierTags[t]), ds.randomOrder, n));
        PrintDynamicChurnRow(ProfileProxyDynamicChurn<SimdFlatTable<DataProxy>, true>    (makeLabel("SimdFlatTable",  tierTags[t]), ds.randomOrder, n));
        PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<HlistTable<Data>, true>        (makeLabel("HlistTable",     tierTags[t]), ds.randomOrder, ds.randomOrder, n));
        PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<SlistTable<Data>, true>        (makeLabel("SlistTable",     tierTags[t]), ds.randomOrder, ds.randomOrder, n));
        PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<UlistTable<Data>, true>        (makeLabel("UlistTable",     tierTags[t]), ds.randomOrder, ds.randomOrder, n));
        printf("----------------------------------+--------------+--------------+----------------+----------------+----------------\n");
    }

    SwitchHashCollisionTier(HashCollisionTier::TIER1_LOW, ds.randomOrder, n);

    // 2. 有序树与跳表在均匀随机动态流 [Rand] 下的稳态高频删插交替 + 命中/未命中查询对比
    PrintDynamicChurnRow(ProfileProxyDynamicChurn<BPlusTree<DataProxy>, false>                  (makeLabel("BPlusTree",           "Rand"), ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileProxyDynamicChurn<RadixTree<DataProxy>, false>                  (makeLabel("RadixTree",           "Rand"), ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<RedBlackTree<Data>>                       (makeLabel("RedBlackTree",        "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<RedBlackTree1<Data>>                      (makeLabel("RedBlackTree1",       "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<AVLTree<Data>>                            (makeLabel("AVLTree",             "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<AVLTree1<Data>>                           (makeLabel("AVLTree1",            "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<SizeBalancedTree<Data>>                   (makeLabel("SizeBalancedTree",    "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<SizeBalancedTree1<Data>>                  (makeLabel("SizeBalancedTree1",   "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<WeightBalancedTree<Data>>                 (makeLabel("WeightBalancedTree",  "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<WeightBalancedTree1<Data>>                (makeLabel("WeightBalancedTree1", "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<ScapeGoatTree<Data>>                      (makeLabel("ScapeGoatTree",       "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<SplayTree<Data>>                          (makeLabel("SplayTree",           "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<SpanSkipList<Data>, false, true>          (makeLabel("SpanSkipList",        "Rand"), ds.randomOrder, ds.randomOrder, n));
    PrintDynamicChurnRow(ProfileIntrusiveDynamicChurn<SingleSkipList<Data>, false, true>        (makeLabel("SingleSkipList",      "Rand"), ds.randomOrder, ds.randomOrder, n));
    printf("====================================================================================================================\n");
}

// ============================================================================
// TABLE 3: SizeBalancedTree (alpha = 2) vs. WeightBalancedTree (alpha = 3)
// 理论最坏复杂度构造器
// ============================================================================

struct TreeRotationStats
{
    size_t singleRotations; // 单旋算子触发次数
    size_t doubleRotations; // 双旋算子触发次数
    size_t maintainCalls;   // maintain 递归进入总次数 (仅 SBT 有子递归)

    void reset() noexcept
    {
        singleRotations = 0;
        doubleRotations = 0;
        maintainCalls = 0;
    }

    size_t totalOperatorRotations() const noexcept
    {
        return singleRotations + doubleRotations;
    }

    size_t totalPrimitiveRotations() const noexcept
    {
        return singleRotations + 2 * doubleRotations;
    }
};

template <bool IsWBT>
struct InstrumentedBalanceTree
{
    Data              m_oSentinel{};
    Data *            m_pRoot;
    TreeRotationStats stats{};

    InstrumentedBalanceTree() noexcept
    {
        ::memset(&m_oSentinel, 0, sizeof(m_oSentinel));
        m_oSentinel.m_stTreeSize = 0;
        m_oSentinel.m_pLeft = &m_oSentinel;
        m_oSentinel.m_pRight = &m_oSentinel;
        m_oSentinel.m_pPrev = &m_oSentinel;
        m_oSentinel.m_pNext = &m_oSentinel;
        m_pRoot = &m_oSentinel;
    }

    Data const * dirty() const noexcept { return &m_oSentinel; }
    Data *       dirty() noexcept       { return &m_oSentinel; }
    bool         empty() const noexcept { return m_pRoot == &m_oSentinel; }
    size_t       size()  const noexcept { return m_pRoot->m_stTreeSize; }
    Data *       head()  const noexcept { return m_oSentinel.m_pNext; }
    Data *       tail()  const noexcept { return m_oSentinel.m_pPrev; }
    Data *       forward(Data const * p) const noexcept { return p->m_pNext; }
    Data *&      rootRef() noexcept     { return m_pRoot; }

    void doRightRotate(Data *& pNode) noexcept
    {
        Data * pLeft = pNode->m_pLeft;
        pNode->m_pLeft = pLeft->m_pRight;
        pLeft->m_pRight = pNode;
        pLeft->m_stTreeSize = pNode->m_stTreeSize;
        pNode->m_stTreeSize = pNode->m_pLeft->m_stTreeSize + pNode->m_pRight->m_stTreeSize + 1;
        pNode = pLeft;
    }

    void doLeftRotate(Data *& pNode) noexcept
    {
        Data * pRight = pNode->m_pRight;
        pNode->m_pRight = pRight->m_pLeft;
        pRight->m_pLeft = pNode;
        pRight->m_stTreeSize = pNode->m_stTreeSize;
        pNode->m_stTreeSize = pNode->m_pLeft->m_stTreeSize + pNode->m_pRight->m_stTreeSize + 1;
        pNode = pRight;
    }

    void doLeftRightRotate(Data *& pNode) noexcept
    {
        Data * pLeft = pNode->m_pLeft;
        Data * pHeavy = pLeft->m_pRight;
        pNode->m_pLeft = pHeavy->m_pRight;
        pLeft->m_pRight = pHeavy->m_pLeft;
        pHeavy->m_pLeft = pLeft;
        pHeavy->m_pRight = pNode;
        pHeavy->m_stTreeSize = pNode->m_stTreeSize;
        pLeft->m_stTreeSize = pLeft->m_pLeft->m_stTreeSize + pLeft->m_pRight->m_stTreeSize + 1;
        pNode->m_stTreeSize = pNode->m_pLeft->m_stTreeSize + pNode->m_pRight->m_stTreeSize + 1;
        pNode = pHeavy;
    }

    void doRightLeftRotate(Data *& pNode) noexcept
    {
        Data * pRight = pNode->m_pRight;
        Data * pHeavy = pRight->m_pLeft;
        pNode->m_pRight = pHeavy->m_pLeft;
        pRight->m_pLeft = pHeavy->m_pRight;
        pHeavy->m_pRight = pRight;
        pHeavy->m_pLeft = pNode;
        pHeavy->m_stTreeSize = pNode->m_stTreeSize;
        pRight->m_stTreeSize = pRight->m_pLeft->m_stTreeSize + pRight->m_pRight->m_stTreeSize + 1;
        pNode->m_stTreeSize = pNode->m_pLeft->m_stTreeSize + pNode->m_pRight->m_stTreeSize + 1;
        pNode = pHeavy;
    }

    void trackedMaintain(Data *& pNode) noexcept
    {
        ++stats.maintainCalls;
        if constexpr (!IsWBT)
        {
            if (pNode->m_stTreeSize > 3 * pNode->m_pRight->m_stTreeSize + 2)
            {
                if (pNode->m_pLeft->m_pLeft->m_stTreeSize > pNode->m_pRight->m_stTreeSize + pNode->m_pLeft->m_pRight->m_pRight->m_stTreeSize)
                {
                    ++stats.singleRotations;
                    doRightRotate(pNode);
                    trackedMaintain(pNode->m_pRight);
                    trackedMaintain(pNode);
                }
                else
                {
                    ++stats.doubleRotations;
                    doLeftRightRotate(pNode);
                    trackedMaintain(pNode->m_pRight);
                    if (pNode->m_pLeft->m_stTreeSize > 3 * pNode->m_pLeft->m_pRight->m_stTreeSize + 2)
                    {
                        trackedMaintain(pNode->m_pLeft);
                    }
                    else if (pNode->m_stTreeSize > 3 * pNode->m_pRight->m_stTreeSize + 2)
                    {
                        trackedMaintain(pNode);
                    }
                }
            }
            else if (pNode->m_stTreeSize > 3 * pNode->m_pLeft->m_stTreeSize + 2)
            {
                if (pNode->m_pRight->m_pRight->m_stTreeSize > pNode->m_pLeft->m_stTreeSize + pNode->m_pRight->m_pLeft->m_pLeft->m_stTreeSize)
                {
                    ++stats.singleRotations;
                    doLeftRotate(pNode);
                    trackedMaintain(pNode->m_pLeft);
                    trackedMaintain(pNode);
                }
                else
                {
                    ++stats.doubleRotations;
                    doRightLeftRotate(pNode);
                    trackedMaintain(pNode->m_pLeft);
                    if (pNode->m_pRight->m_stTreeSize > 3 * pNode->m_pRight->m_pLeft->m_stTreeSize + 2)
                    {
                        trackedMaintain(pNode->m_pRight);
                    }
                    else if (pNode->m_stTreeSize > 3 * pNode->m_pLeft->m_stTreeSize + 2)
                    {
                        trackedMaintain(pNode);
                    }
                }
            }
        }
        else
        {
            if (pNode->m_stTreeSize > 4 * pNode->m_pRight->m_stTreeSize + 3)
            {
                Data * pLeft = pNode->m_pLeft;
                size_t s1 = pLeft->m_pLeft->m_stTreeSize;
                if (pLeft->m_stTreeSize <= 3 * s1 + 1)
                {
                    ++stats.singleRotations;
                    doRightRotate(pNode);
                }
                else
                {
                    ++stats.doubleRotations;
                    doLeftRightRotate(pNode);
                }
            }
            else if (pNode->m_stTreeSize > 4 * pNode->m_pLeft->m_stTreeSize + 3)
            {
                Data * pRight = pNode->m_pRight;
                size_t s1 = pRight->m_pRight->m_stTreeSize;
                if (pRight->m_stTreeSize <= 3 * s1 + 1)
                {
                    ++stats.singleRotations;
                    doLeftRotate(pNode);
                }
                else
                {
                    ++stats.doubleRotations;
                    doRightLeftRotate(pNode);
                }
            }
        }
    }

    void trackedInsertRec(Data *& pNode, Data * pTarget, bool isLeft, Data * pParent) noexcept
    {
        if (pNode == &m_oSentinel)
        {
            pNode = pTarget;
            pNode->m_stTreeSize = 1;
            pNode->m_pLeft = &m_oSentinel;
            pNode->m_pRight = &m_oSentinel;
            if (pParent == &m_oSentinel)
            {
                m_oSentinel.m_pNext = pNode;
                m_oSentinel.m_pPrev = pNode;
                pNode->m_pPrev = &m_oSentinel;
                pNode->m_pNext = &m_oSentinel;
            }
            else if (isLeft)
            {
                pNode->m_pPrev = pParent->m_pPrev;
                pNode->m_pNext = pParent;
                pParent->m_pPrev->m_pNext = pNode;
                pParent->m_pPrev = pNode;
            }
            else
            {
                pNode->m_pNext = pParent->m_pNext;
                pNode->m_pPrev = pParent;
                pParent->m_pNext->m_pPrev = pNode;
                pParent->m_pNext = pNode;
            }
            return;
        }
        ++pNode->m_stTreeSize;
        if (Data::Compare(pNode, pTarget) > 0)
        {
            trackedInsertRec(pNode->m_pLeft, pTarget, true, pNode);
        }
        else
        {
            trackedInsertRec(pNode->m_pRight, pTarget, false, pNode);
        }
        trackedMaintain(pNode);
    }

    Data * trackedEraseMax(Data *& pNode) noexcept
    {
        if (pNode->m_pRight == &m_oSentinel)
        {
            Data * pTarget = pNode;
            pNode = pNode->m_pLeft;
            return pTarget;
        }
        --pNode->m_stTreeSize;
        Data * pTarget = trackedEraseMax(pNode->m_pRight);
        trackedMaintain(pNode);
        return pTarget;
    }

    Data * trackedEraseMin(Data *& pNode) noexcept
    {
        if (pNode->m_pLeft == &m_oSentinel)
        {
            Data * pTarget = pNode;
            pNode = pNode->m_pRight;
            return pTarget;
        }
        --pNode->m_stTreeSize;
        Data * pTarget = trackedEraseMin(pNode->m_pLeft);
        trackedMaintain(pNode);
        return pTarget;
    }

    Data * trackedEraseRec(Data *& pNode, int key) noexcept
    {
        if (pNode == &m_oSentinel) return &m_oSentinel;
        --pNode->m_stTreeSize;
        int iCmp = Data::Compare(pNode, key);
        if (iCmp == 0)
        {
            Data * pTarget = pNode;
            if (pNode->m_pRight == &m_oSentinel)
            {
                pNode = pNode->m_pLeft;
            }
            else if (pNode->m_pLeft == &m_oSentinel)
            {
                pNode = pNode->m_pRight;
            }
            else if (pNode->m_pRight->m_stTreeSize >= pNode->m_pLeft->m_stTreeSize)
            {
                pNode = trackedEraseMin(pNode->m_pRight);
                pNode->m_pLeft = pTarget->m_pLeft;
                pNode->m_pRight = pTarget->m_pRight;
                pNode->m_stTreeSize = pTarget->m_stTreeSize;
            }
            else
            {
                pNode = trackedEraseMax(pNode->m_pLeft);
                pNode->m_pLeft = pTarget->m_pLeft;
                pNode->m_pRight = pTarget->m_pRight;
                pNode->m_stTreeSize = pTarget->m_stTreeSize;
            }
            pTarget->m_pPrev->m_pNext = pTarget->m_pNext;
            pTarget->m_pNext->m_pPrev = pTarget->m_pPrev;
            return pTarget;
        }
        Data * pRes = (iCmp > 0) ? trackedEraseRec(pNode->m_pLeft, key) : trackedEraseRec(pNode->m_pRight, key);
        trackedMaintain(pNode);
        return pRes;
    }
};

using InstrumentedSBT = InstrumentedBalanceTree<false>;
using InstrumentedWBT = InstrumentedBalanceTree<true>;

Data * BuildBalancedSubtree(Data * sortedNodes[], int lo, int hi, Data * pNull) noexcept
{
    if (lo > hi)
    {
        return pNull;
    }
    int mid = lo + (hi - lo) / 2;
    Data * pRoot = sortedNodes[mid];
    pRoot->m_pLeft = BuildBalancedSubtree(sortedNodes, lo, mid - 1, pNull);
    pRoot->m_pRight = BuildBalancedSubtree(sortedNodes, mid + 1, hi, pNull);
    pRoot->m_stTreeSize = static_cast<size_t>(hi - lo + 1);
    return pRoot;
}

Data * BuildCascadingLeftSubtree(
    int level,
    int const xArr[],
    int const yArr[],
    Data * sortedNodes[],
    int lo,
    int hi,
    Data * pNull) noexcept
{
    VERIFY(hi - lo + 1 == xArr[level]);
    if (level == 1)
    {
        int rootIdx = lo + 2;
        Data * pL = sortedNodes[rootIdx];
        pL->m_pLeft = BuildBalancedSubtree(sortedNodes, lo, rootIdx - 1, pNull);
        pL->m_pRight = BuildBalancedSubtree(sortedNodes, rootIdx + 1, hi, pNull);
        pL->m_stTreeSize = 4;
        return pL;
    }

    int szLL = xArr[level - 1];
    int szLRL = yArr[level - 1];
    int szLR = xArr[level] - 1 - szLL;

    int lIdx = lo + szLL;
    Data * pL = sortedNodes[lIdx];
    pL->m_pLeft = BuildCascadingLeftSubtree(level - 1, xArr, yArr, sortedNodes, lo, lIdx - 1, pNull);

    int lrLo = lIdx + 1;
    int lrIdx = lrLo + szLRL;
    Data * pLR = sortedNodes[lrIdx];
    pLR->m_pLeft = BuildBalancedSubtree(sortedNodes, lrLo, lrIdx - 1, pNull);
    pLR->m_pRight = BuildBalancedSubtree(sortedNodes, lrIdx + 1, hi, pNull);
    pLR->m_stTreeSize = static_cast<size_t>(szLR);

    pL->m_pRight = pLR;
    pL->m_stTreeSize = static_cast<size_t>(xArr[level]);
    return pL;
}

void RelinkInOrderListRecur(Data * pNode, Data * pNull, Data *& pPrev) noexcept
{
    if (pNode == pNull) return;
    RelinkInOrderListRecur(pNode->m_pLeft, pNull, pPrev);
    pPrev->m_pNext = pNode;
    pNode->m_pPrev = pPrev;
    pPrev = pNode;
    RelinkInOrderListRecur(pNode->m_pRight, pNull, pPrev);
}

template <typename TreeType>
void FinalizeCustomTreeList(TreeType & tree, Data * pRoot) noexcept
{
    Data * pNull = tree.dirty();
    pNull->m_stTreeSize = 0;
    pNull->m_pLeft = pNull;
    pNull->m_pRight = pNull;
    tree.rootRef() = pRoot;
    if (pRoot == pNull)
    {
        pNull->m_pNext = pNull;
        pNull->m_pPrev = pNull;
        return;
    }
    Data * pPrev = pNull;
    RelinkInOrderListRecur(pRoot, pNull, pPrev);
    pPrev->m_pNext = pNull;
    pNull->m_pPrev = pPrev;
}

struct NodeTopologySnapshot
{
    Data * pNode;
    Data * pLeft;
    Data * pRight;
    Data * pPrev;
    Data * pNext;
    size_t stSize;
};

void RunSBTvsWBTTheoreticalWorstCaseBenchmark(Data * sortedPool[], int poolSize)
{
    printf("\n====================================================================================================================\n");
    printf(" TABLE 3: SizeBalancedTree (alpha=2) vs. WeightBalancedTree (alpha=3) Theoretical Worst-Case & Hysteresis Proof\n");
    printf("====================================================================================================================\n");

    constexpr int MAX_CASCADE_DEPTH = 14;
    int xArr[MAX_CASCADE_DEPTH + 1]{};
    int yArr[MAX_CASCADE_DEPTH + 1]{};
    yArr[1] = 1;
    xArr[1] = 4;
    for (int k = 2; k <= MAX_CASCADE_DEPTH; ++k)
    {
        int szLRR = 2 * yArr[k - 1] + (yArr[k - 1] & 1);
        xArr[k] = xArr[k - 1] + yArr[k - 1] + szLRR + 2;
        yArr[k] = (xArr[k] - 2) / 2;
    }

    printf(" [A] Sec 4.4.3: Single-Node maintain(root) Self-Similar Cascading Double-Rotation Chain (D -> D -> ... -> S)\n");
    printf("--------------------------------------------------------------------------------------------------------------------\n");
    printf(" %-8s | %-12s | %-28s | %-28s | %-24s\n",
           "Depth k", "Tree Size N", "SBT (alpha=2) Rotations", "WBT (alpha=3) Rotations", "SBT Maintain Calls");
    printf("----------+--------------+------------------------------+------------------------------+----------------------------\n");

    for (int k = 2; k <= MAX_CASCADE_DEPTH; ++k)
    {
        int szL = xArr[k];
        int szR = yArr[k] + 1;
        int totalN = szL + szR + 1;
        VERIFY(totalN <= poolSize);

        auto runSingleRootCascade = [&](auto & tree, auto checker, bool isSBT) {
            Data * pNull = tree.dirty();
            int rootIdx = szL;
            Data * pRoot = sortedPool[rootIdx];
            pRoot->m_pLeft = BuildCascadingLeftSubtree(k, xArr, yArr, sortedPool, 0, szL - 1, pNull);
            pRoot->m_pRight = BuildBalancedSubtree(sortedPool, rootIdx + 1, totalN - 1, pNull);
            pRoot->m_stTreeSize = static_cast<size_t>(totalN);
            FinalizeCustomTreeList(tree, pRoot);

            checker.Validate(tree);

            tree.stats.reset();
            int targetKey = sortedPool[totalN - 1]->key;
            Data * pErased = tree.trackedEraseRec(tree.rootRef(), targetKey);
            VERIFY(pErased == sortedPool[totalN - 1]);

            checker.Validate(tree);
            if (isSBT)
            {
                VERIFY(tree.stats.doubleRotations == static_cast<size_t>(k - 1));
                VERIFY(tree.stats.singleRotations == 1);
            }
        };

        InstrumentedSBT sbt;
        InstrumentedWBT wbt;
        runSingleRootCascade(sbt, SBTChecker{}, true);
        runSingleRootCascade(wbt, WBTChecker{}, false);

        char sbtBuf[64], wbtBuf[64];
        snprintf(sbtBuf, sizeof(sbtBuf), "%2zu ops (%2zu Dbl + %2zu Sgl = %2zu)",
                 sbt.stats.totalOperatorRotations(), sbt.stats.doubleRotations,
                 sbt.stats.singleRotations, sbt.stats.totalPrimitiveRotations());
        snprintf(wbtBuf, sizeof(wbtBuf), "%2zu ops (%2zu Dbl + %2zu Sgl = %2zu)",
                 wbt.stats.totalOperatorRotations(), wbt.stats.doubleRotations,
                 wbt.stats.singleRotations, wbt.stats.totalPrimitiveRotations());

        printf(" k = %2d   | %12d | %-28s | %-28s | %8zu recursive calls\n",
               k, totalN, sbtBuf, wbtBuf, sbt.stats.maintainCalls);
    }

    printf("--------------------------------------------------------------------------------------------------------------------\n");
    printf(" [B] Sec 4.4.4: Single-Operation O(log^2 N) Global Rotation Storm (Multi-Ancestor Disjoint Cascade Along Path)\n");
    printf("--------------------------------------------------------------------------------------------------------------------\n");
    {
        int const spineDepths[] = { 1, 3, 5, 7, 9, 11, 13 };
        constexpr int NUM_SPINE = sizeof(spineDepths) / sizeof(spineDepths[0]);

        auto embedChildInBalancedRight = [&](Data * pChildRoot, int childSize, int rLo, int rHi, Data * pNull) -> Data * {
            int totalRSize = rHi - rLo + 1;
            int childLo = rHi - childSize + 1;
            int bridgePos = childLo - 1;
            Data * pBridge = sortedPool[bridgePos];
            pBridge->m_pLeft = BuildBalancedSubtree(sortedPool, rLo, bridgePos - 1, pNull);
            pBridge->m_pRight = pChildRoot;
            pBridge->m_stTreeSize = static_cast<size_t>(totalRSize);
            return pBridge;
        };

        auto buildSpineCascade = [&](auto & self, int idx, int lo, int hi, Data * pNull) -> Data * {
            int d = spineDepths[idx];
            int szL = xArr[d];
            int szR = yArr[d] + 1;
            VERIFY(hi - lo + 1 == szL + szR + 1);

            int rootPos = lo + szL;
            Data * pNode = sortedPool[rootPos];
            pNode->m_pLeft = BuildCascadingLeftSubtree(d, xArr, yArr, sortedPool, lo, rootPos - 1, pNull);

            int rLo = rootPos + 1;
            if (idx == 0)
            {
                pNode->m_pRight = BuildBalancedSubtree(sortedPool, rLo, hi, pNull);
            }
            else
            {
                int childD = spineDepths[idx - 1];
                int childSize = xArr[childD] + (yArr[childD] + 1) + 1;
                int childLo = hi - childSize + 1;
                Data * pChild = self(self, idx - 1, childLo, hi, pNull);
                pNode->m_pRight = embedChildInBalancedRight(pChild, childSize, rLo, hi, pNull);
            }
            pNode->m_stTreeSize = static_cast<size_t>(szL + szR + 1);
            return pNode;
        };

        int topD = spineDepths[NUM_SPINE - 1];
        int spineTotN = xArr[topD] + (yArr[topD] + 1) + 1;
        VERIFY(spineTotN <= poolSize);

        InstrumentedSBT sbt;
        Data * pRootSBT = buildSpineCascade(buildSpineCascade, NUM_SPINE - 1, 0, spineTotN - 1, sbt.dirty());
        FinalizeCustomTreeList(sbt, pRootSBT);
        SBTChecker::Validate(sbt);

        sbt.stats.reset();
        int triggerKey = sortedPool[spineTotN - 1]->key;
        VERIFY(sbt.trackedEraseRec(sbt.rootRef(), triggerKey) == sortedPool[spineTotN - 1]);
        SBTChecker::Validate(sbt);

        InstrumentedWBT wbt;
        Data * pRootWBT = buildSpineCascade(buildSpineCascade, NUM_SPINE - 1, 0, spineTotN - 1, wbt.dirty());
        FinalizeCustomTreeList(wbt, pRootWBT);
        WBTChecker::Validate(wbt);

        wbt.stats.reset();
        VERIFY(wbt.trackedEraseRec(wbt.rootRef(), triggerKey) == sortedPool[spineTotN - 1]);
        WBTChecker::Validate(wbt);

        printf("   Single Erase on N = %d (7 nested critical ancestors d = {1,3,5,7,9,11,13}):\n", spineTotN);
        printf("   -> SizeBalancedTree   (alpha=2) : %2zu rotation operators (%2zu Dbl + %2zu Sgl = %2zu primitive rots, %3zu maintain calls!)\n",
               sbt.stats.totalOperatorRotations(), sbt.stats.doubleRotations,
               sbt.stats.singleRotations, sbt.stats.totalPrimitiveRotations(), sbt.stats.maintainCalls);
        printf("   -> WeightBalancedTree (alpha=3) : %2zu rotation operators (%2zu Dbl + %2zu Sgl = %2zu primitive rots, %3zu maintain calls!)\n",
               wbt.stats.totalOperatorRotations(), wbt.stats.doubleRotations,
               wbt.stats.singleRotations, wbt.stats.totalPrimitiveRotations(), wbt.stats.maintainCalls);
        VERIFY(sbt.stats.totalOperatorRotations() == 49 && sbt.stats.totalPrimitiveRotations() == 91);
    }

    printf("--------------------------------------------------------------------------------------------------------------------\n");
    printf(" [C] Sec 4.5.2 (Theorem 4.3): Zero-Hysteresis Ping-Pong Oscillation Attack (100,000 Rounds, 200,000 Alternating Rots)\n");
    printf("--------------------------------------------------------------------------------------------------------------------\n");
    {
        constexpr int PINGPONG_ROUNDS = 100000;
        constexpr int CORE_N = 14;
        Data * coreNodes[CORE_N];
        Data * pCoreProbe = sortedPool[7];
        int cIdx = 0;
        for (int i = 0; i < CORE_N + 1; ++i)
        {
            if (i == 7) continue;
            coreNodes[cIdx++] = sortedPool[i];
        }
        VERIFY(cIdx == CORE_N);

        auto setupCorePingPong = [&](auto & tree, auto checker) {
            Data * pNull = tree.dirty();
            Data * pLL = BuildBalancedSubtree(coreNodes, 0, 4, pNull);
            Data * pLR = BuildBalancedSubtree(coreNodes, 6, 8, pNull);
            Data * pL = coreNodes[5];
            pL->m_pLeft = pLL; pL->m_pRight = pLR; pL->m_stTreeSize = 9;

            Data * pR = BuildBalancedSubtree(coreNodes, 10, 13, pNull);
            Data * pRoot = coreNodes[9];
            pRoot->m_pLeft = pL; pRoot->m_pRight = pR; pRoot->m_stTreeSize = 14;

            FinalizeCustomTreeList(tree, pRoot);
            checker.Validate(tree);
        };

        Data * pRVictim = coreNodes[13];
        Data * pLVictim1 = coreNodes[0];
        Data * pLVictim2 = coreNodes[4];

        InstrumentedSBT sbt;
        double sbtBestMs = 0.0;
        for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
        {
            setupCorePingPong(sbt, SBTChecker{});
            sbt.stats.reset();
            double sampleMs = MeasureMs([&]() {
                for (int r = 0; r < PINGPONG_ROUNDS; ++r)
                {
                    sbt.trackedInsertRec(sbt.rootRef(), pCoreProbe, false, sbt.dirty());
                    VERIFY(sbt.trackedEraseRec(sbt.rootRef(), pRVictim->key) == pRVictim);

                    VERIFY(sbt.trackedEraseRec(sbt.rootRef(), pLVictim1->key) == pLVictim1);
                    VERIFY(sbt.trackedEraseRec(sbt.rootRef(), pLVictim2->key) == pLVictim2);
                    sbt.trackedInsertRec(sbt.rootRef(), pLVictim2, false, sbt.dirty());
                    sbt.trackedInsertRec(sbt.rootRef(), pLVictim1, false, sbt.dirty());
                    sbt.trackedInsertRec(sbt.rootRef(), pRVictim, false, sbt.dirty());
                    VERIFY(sbt.trackedEraseRec(sbt.rootRef(), pCoreProbe->key) == pCoreProbe);
                }
            });
            KeepMinSample(sbtBestMs, sampleMs);
        }
        SBTChecker::Validate(sbt);

        InstrumentedWBT wbt;
        double wbtBestMs = 0.0;
        for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
        {
            setupCorePingPong(wbt, WBTChecker{});
            wbt.stats.reset();
            double sampleMs = MeasureMs([&]() {
                for (int r = 0; r < PINGPONG_ROUNDS; ++r)
                {
                    wbt.trackedInsertRec(wbt.rootRef(), pCoreProbe, false, wbt.dirty());
                    VERIFY(wbt.trackedEraseRec(wbt.rootRef(), pRVictim->key) == pRVictim);

                    VERIFY(wbt.trackedEraseRec(wbt.rootRef(), pLVictim1->key) == pLVictim1);
                    VERIFY(wbt.trackedEraseRec(wbt.rootRef(), pLVictim2->key) == pLVictim2);
                    wbt.trackedInsertRec(wbt.rootRef(), pLVictim2, false, wbt.dirty());
                    wbt.trackedInsertRec(wbt.rootRef(), pLVictim1, false, wbt.dirty());
                    wbt.trackedInsertRec(wbt.rootRef(), pRVictim, false, wbt.dirty());
                    VERIFY(wbt.trackedEraseRec(wbt.rootRef(), pCoreProbe->key) == pCoreProbe);
                }
            });
            KeepMinSample(wbtBestMs, sampleMs);
        }
        WBTChecker::Validate(wbt);

        printf("   Theorem 4.3 Zero-Hysteresis Core (N = %d), Ping-Pong Rounds = %d (800,000 operations):\n", CORE_N, PINGPONG_ROUNDS);
        printf("   -> SizeBalancedTree   (alpha=2) : %7zu alternating rotations! (%7zu maintain calls) | Time = %8.2f ms\n",
               sbt.stats.totalOperatorRotations(), sbt.stats.maintainCalls, sbtBestMs);
        printf("   -> WeightBalancedTree (alpha=3) : %7zu alternating rotations! (%7zu maintain calls) | Time = %8.2f ms (100%% Immune!)\n",
               wbt.stats.totalOperatorRotations(), wbt.stats.maintainCalls, wbtBestMs);
        VERIFY(sbt.stats.totalOperatorRotations() >= static_cast<size_t>(PINGPONG_ROUNDS * 2));
        VERIFY(wbt.stats.totalOperatorRotations() == 0);
    }

    printf("--------------------------------------------------------------------------------------------------------------------\n");
    printf(" [D] Sec 4.4.3 + 4.5.2 Combined: Deep-Cascade Critical Thrashing (N = 854,527, 100,000 Critical-Edge Erases)\n");
    printf("--------------------------------------------------------------------------------------------------------------------\n");
    {
        constexpr int THRASH_ROUNDS = 100000;
        int const k = MAX_CASCADE_DEPTH;
        int const szL = xArr[k];
        int const szR = yArr[k] + 1;
        int const totalN = szL + szR + 1;
        int const targetKey = sortedPool[totalN - 1]->key;

        NodeTopologySnapshot snaps[256];
        int snapCount = 0;

        auto captureCriticalPath = [&](Data * pRoot, Data * pNull) {
            snapCount = 0;
            snaps[snapCount++] = NodeTopologySnapshot{
                pRoot, pRoot->m_pLeft, pRoot->m_pRight, pRoot->m_pPrev, pRoot->m_pNext, pRoot->m_stTreeSize
            };
            Data * pCurL = pRoot->m_pLeft;
            for (int lvl = k; lvl >= 1 && pCurL != pNull; --lvl)
            {
                snaps[snapCount++] = NodeTopologySnapshot{
                    pCurL, pCurL->m_pLeft, pCurL->m_pRight, pCurL->m_pPrev, pCurL->m_pNext, pCurL->m_stTreeSize
                };
                Data * pCurLR = pCurL->m_pRight;
                if (pCurLR != pNull)
                {
                    snaps[snapCount++] = NodeTopologySnapshot{
                        pCurLR, pCurLR->m_pLeft, pCurLR->m_pRight, pCurLR->m_pPrev, pCurLR->m_pNext, pCurLR->m_stTreeSize
                    };
                }
                pCurL = pCurL->m_pLeft;
            }
            Data * pCurR = pRoot->m_pRight;
            while (pCurR != pNull)
            {
                snaps[snapCount++] = NodeTopologySnapshot{
                    pCurR, pCurR->m_pLeft, pCurR->m_pRight, pCurR->m_pPrev, pCurR->m_pNext, pCurR->m_stTreeSize
                };
                if (pCurR->m_pRight == pNull && pCurR->m_pPrev != pNull)
                {
                    Data * pPrev = pCurR->m_pPrev;
                    snaps[snapCount++] = NodeTopologySnapshot{
                        pPrev, pPrev->m_pLeft, pPrev->m_pRight, pPrev->m_pPrev, pPrev->m_pNext, pPrev->m_stTreeSize
                    };
                }
                pCurR = pCurR->m_pRight;
            }
            snaps[snapCount++] = NodeTopologySnapshot{
                pNull, pNull->m_pLeft, pNull->m_pRight, pNull->m_pPrev, pNull->m_pNext, pNull->m_stTreeSize
            };
            VERIFY(snapCount < 256);
        };

        auto restoreCriticalPath = [&](auto & tree, Data * pOriginalRoot) noexcept {
            tree.rootRef() = pOriginalRoot;
            for (int i = 0; i < snapCount; ++i)
            {
                Data * p = snaps[i].pNode;
                p->m_pLeft = snaps[i].pLeft;
                p->m_pRight = snaps[i].pRight;
                p->m_pPrev = snaps[i].pPrev;
                p->m_pNext = snaps[i].pNext;
                p->m_stTreeSize = snaps[i].stSize;
            }
        };

        auto runDeepCascadeThrashing = [&](auto & tree, auto checker, double & outMs) {
            Data * pNull = tree.dirty();
            int rootIdx = szL;
            Data * pRoot = sortedPool[rootIdx];
            pRoot->m_pLeft = BuildCascadingLeftSubtree(k, xArr, yArr, sortedPool, 0, szL - 1, pNull);
            pRoot->m_pRight = BuildBalancedSubtree(sortedPool, rootIdx + 1, totalN - 1, pNull);
            pRoot->m_stTreeSize = static_cast<size_t>(totalN);
            FinalizeCustomTreeList(tree, pRoot);
            checker.Validate(tree);

            captureCriticalPath(pRoot, pNull);
            outMs = 0.0;
            for (int round = 0; round < BENCH_REPEAT_ROUNDS; ++round)
            {
                tree.stats.reset();
                double sampleMs = MeasureMs([&]() {
                    for (int r = 0; r < THRASH_ROUNDS; ++r)
                    {
                        Data * pErased = tree.trackedEraseRec(tree.rootRef(), targetKey);
                        VERIFY(pErased == sortedPool[totalN - 1]);
                        restoreCriticalPath(tree, pRoot);
                    }
                });
                KeepMinSample(outMs, sampleMs);
            }
            checker.Validate(tree);
        };

        InstrumentedSBT sbt;
        InstrumentedWBT wbt;
        double sbtThrashMs = 0.0;
        double wbtThrashMs = 0.0;
        runDeepCascadeThrashing(sbt, SBTChecker{}, sbtThrashMs);
        runDeepCascadeThrashing(wbt, WBTChecker{}, wbtThrashMs);

        printf("   Tree Size N = %d (k = %d Cascade Depth), Critical-Edge Erases = %d:\n", totalN, k, THRASH_ROUNDS);
        printf("   -> SizeBalancedTree   (alpha=2) : %7zu rot ops (%7zu prim rots, %7zu maintain calls) | Time = %8.2f ms\n",
               sbt.stats.totalOperatorRotations(), sbt.stats.totalPrimitiveRotations(), sbt.stats.maintainCalls, sbtThrashMs);
        printf("   -> WeightBalancedTree (alpha=3) : %7zu rot ops (%7zu prim rots, %7zu maintain calls) | Time = %8.2f ms (%.2fx Faster!)\n",
               wbt.stats.totalOperatorRotations(), wbt.stats.totalPrimitiveRotations(), wbt.stats.maintainCalls,
               wbtThrashMs, (wbtThrashMs > 0.0 ? sbtThrashMs / wbtThrashMs : 1.0));
        VERIFY(sbt.stats.totalOperatorRotations() == static_cast<size_t>(THRASH_ROUNDS * k));
        VERIFY(wbt.stats.totalOperatorRotations() == 0);
    }
    printf("====================================================================================================================\n");
}

int main()
{
    // 0. 消除机器抖动初始化：绑核、锁页、睿频预热、分配器热身
    AntiJitterEnvironment::StabilizeSystem();

    MT19937_32 rng(20250302UL);

    printf("====================================================================================================================\n");
    printf(" PHASE 1: All Containers Functional Coverage, 5 Specialized Datasets & Structural Invariant Verification\n");
    printf("====================================================================================================================\n");
    {
        BenchmarkDatasets verifyDs{};
        AllocateDatasets(rng, VERIFY_DATA_SIZE, verifyDs);

        TestListsAndQueues(verifyDs.randomOrder, VERIFY_DATA_SIZE);
        TestHeaps(verifyDs.randomOrder, VERIFY_DATA_SIZE);
        TestHashTables(verifyDs.randomOrder, VERIFY_DATA_SIZE);

        TestBPlusTree(verifyDs);
        TestRadixTree(verifyDs);
        TestOrderedTreeOrSkipList<RedBlackTree<Data>,        RBTreeChecker,         false, true >("RedBlackTree",        verifyDs);
        TestOrderedTreeOrSkipList<RedBlackTree1<Data>,       RBTree1Checker,        false, true >("RedBlackTree1",       verifyDs);
        TestOrderedTreeOrSkipList<AVLTree<Data>,             AVLTreeChecker,        false, true >("AVLTree",             verifyDs);
        TestOrderedTreeOrSkipList<AVLTree1<Data>,            AVLTree1Checker,       false, true >("AVLTree1",            verifyDs);
        TestOrderedTreeOrSkipList<SizeBalancedTree<Data>,    SBTChecker,            true,  true >("SizeBalancedTree",    verifyDs);
        TestOrderedTreeOrSkipList<SizeBalancedTree1<Data>,   SBTChecker,            true,  true >("SizeBalancedTree1",   verifyDs);
        TestOrderedTreeOrSkipList<WeightBalancedTree<Data>,  WBTChecker,            true,  true >("WeightBalancedTree",  verifyDs);
        TestOrderedTreeOrSkipList<WeightBalancedTree1<Data>, WBTChecker,            true,  true >("WeightBalancedTree1", verifyDs);
        TestOrderedTreeOrSkipList<ScapeGoatTree<Data>,       ScapeGoatChecker,      true,  true >("ScapeGoatTree",       verifyDs);
        RestoreSkipListLevels(verifyDs.randomOrder, VERIFY_DATA_SIZE);
        TestOrderedTreeOrSkipList<SpanSkipList<Data>,        SpanSkipListChecker,   true,  true >("SpanSkipList",        verifyDs);
        RestoreSkipListLevels(verifyDs.randomOrder, VERIFY_DATA_SIZE);
        TestOrderedTreeOrSkipList<SingleSkipList<Data>,      SingleSkipListChecker, false, false>("SingleSkipList",      verifyDs);
        TestSplayTree(verifyDs);
        TestCascadingAdversarialTopologies();

        FreeDatasets(verifyDs);
    }
    printf("=> ALL PHASE 1 FUNCTIONAL, SPECIALIZED DATASETS & STRUCTURAL PROPERTY CHECKS PASSED!\n\n");

    printf("====================================================================================================================\n");
    printf(" PHASE 2 & 3: Million-Scale (N = %d) Full Interface Timings & Multi-Scenario Grand Comparison Tables\n", MILLION_DATA_SIZE);
    printf("====================================================================================================================\n");
    {
        BenchmarkDatasets millionDs{};
        AllocateDatasets(rng, MILLION_DATA_SIZE, millionDs);

        // 1. TABLE 1: 百万级 链表 / 栈 / 队列 / 无锁结构 vs 堆 横向对比表
        using BinaryHeap2NoIdx = BinaryHeap<Data *, Data, 2, nullptr>;
        using BinaryHeap4NoIdx = BinaryHeap<Data *, Data, 4, nullptr>;
        using BinaryHeap2WithIdx = BinaryHeap<Data *, Data, 2, &Data::m_stHeapIndex>;
        using BinaryHeap4WithIdx = BinaryHeap<Data *, Data, 4, &Data::m_stHeapIndex>;
        using PairingHeap2Ptr = PairingHeap<Data, Data, nullptr>;
        using PairingHeap3Ptr = PairingHeap<Data, Data, &Data::m_pHeapParent>;

        PrintLinearAndHeapHeader(MILLION_DATA_SIZE);
        PrintLinearOrHeapRow(ProfileStack<SlistStack<Data>, true> ("SlistStack     [ListStack]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileStack<HlistStack<Data>, true> ("HlistStack     [ListStack]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileStack<LF48Stack<Data>,  false>("LF48Stack      [LockFree]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileFlushQueue                    ("FlushQueue     [LockFree]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileQueue<SlistQueue<Data>, false>("SlistQueue     [ListQueue]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileQueue<DlistQueue<Data>, true> ("DlistQueue     [ListQueue]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileQueue<DlistCircle<Data>,true> ("DlistCircle    [ListQueue]", millionDs.randomOrder, MILLION_DATA_SIZE));
        printf("------------------------------+-------------+-------------+-------------+-------------+-------------+-------------\n");
        PrintLinearOrHeapRow(ProfileHeap<BinaryHeap2NoIdx>        ("BinaryHeap<2>  [NoIndex]",   millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileHeap<BinaryHeap4NoIdx>        ("BinaryHeap<4>  [NoIndex]",   millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileHeap<BinaryHeap2WithIdx>      ("BinaryHeap<2>  [WithIndex]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileHeap<BinaryHeap4WithIdx>      ("BinaryHeap<4>  [WithIndex]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileHeap<PairingHeap2Ptr>         ("PairingHeap    [2-Pointer]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintLinearOrHeapRow(ProfileHeap<PairingHeap3Ptr>         ("PairingHeap    [3-Pointer]", millionDs.randomOrder, MILLION_DATA_SIZE));
        printf("===========================================================================================================\n");

        // 2. TABLE 2: 百万级 哈希表 (三档冲突) vs 平衡树与跳表 (5大特化数据集) 横向对比大表
        PrintAssociativeHeader("TABLE 2: Million-Scale Hash Tables (3 Tiers) vs. Trees & SkipLists (5 Specialized Datasets)", MILLION_DATA_SIZE);

        // [A] 哈希表 —— 档位 1：基本不冲突 (1 Key / Hash)
        SwitchHashCollisionTier(HashCollisionTier::TIER1_LOW, millionDs.randomOrder, MILLION_DATA_SIZE);
        PrintAssociativeRow(ProfileRobinHoodTable ("RobinHoodTable      [Tier1:Low]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSwissTable     ("SwissTable          [Tier1:Low]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSimdFlatTable  ("SimdFlatTable       [Tier1:Low]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileHlistTable     ("HlistTable          [Tier1:Low]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSlistTable     ("SlistTable          [Tier1:Low]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileUlistTable     ("UlistTable          [Tier1:Low]",  millionDs.randomOrder, MILLION_DATA_SIZE));
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [B] 哈希表 —— 档位 2：中等冲突 (~7.5 Keys / Hash)
        SwitchHashCollisionTier(HashCollisionTier::TIER2_NORMAL, millionDs.randomOrder, MILLION_DATA_SIZE);
        PrintAssociativeRow(ProfileRobinHoodTable ("RobinHoodTable      [Tier2:Norm]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSwissTable     ("SwissTable          [Tier2:Norm]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSimdFlatTable  ("SimdFlatTable       [Tier2:Norm]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileHlistTable     ("HlistTable          [Tier2:Norm]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSlistTable     ("SlistTable          [Tier2:Norm]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileUlistTable     ("UlistTable          [Tier2:Norm]", millionDs.randomOrder, MILLION_DATA_SIZE));
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [C] 哈希表 —— 档位 3：严重冲突 (~30.1 Keys / Hash)
        SwitchHashCollisionTier(HashCollisionTier::TIER3_SEVERE, millionDs.randomOrder, MILLION_DATA_SIZE);
        PrintAssociativeRow(ProfileRobinHoodTable ("RobinHoodTable      [Tier3:High]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSwissTable     ("SwissTable          [Tier3:High]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSimdFlatTable  ("SimdFlatTable       [Tier3:High]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileHlistTable     ("HlistTable          [Tier3:High]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileSlistTable     ("SlistTable          [Tier3:High]", millionDs.randomOrder, MILLION_DATA_SIZE));
        PrintAssociativeRow(ProfileUlistTable     ("UlistTable          [Tier3:High]", millionDs.randomOrder, MILLION_DATA_SIZE));
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [D] 树与跳表场景 1：均匀随机序列 [Rand]
        RunOrderedScenarioSuite("Rand",    millionDs.randomOrder,  millionDs.randomOrder,    millionDs.randomOrder, MILLION_DATA_SIZE);
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [E] 树与跳表场景 2：严格单调递增序列 [Seq]
        RunOrderedScenarioSuite("Seq",     millionDs.sortedOrder,  millionDs.sortedOrder,    millionDs.randomOrder, MILLION_DATA_SIZE);
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [F] 树与跳表场景 3：首尾交替拉链序列 [ZigZag] (高频内侧双旋对抗)
        RunOrderedScenarioSuite("ZigZag",  millionDs.zigzagOrder,  millionDs.zigzagOrder,    millionDs.randomOrder, MILLION_DATA_SIZE);
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [G] 树与跳表场景 4：位逆序范德科皮特序列 [BitRev] (跨层最大距离均匀比例打击)
        RunOrderedScenarioSuite("BitRev",  millionDs.bitRevOrder,  millionDs.bitRevOrder,    millionDs.randomOrder, MILLION_DATA_SIZE);
        printf("----------------------------------+------------+------------+------------+------------+------------+------------+------------\n");

        // [H] 树与跳表场景 5：局部微乱序分块 + 90/10 帕累托热区工作集查询 [ZipfHot]
        RunOrderedScenarioSuite("ZipfHot", millionDs.chunkedOrder, millionDs.zipfQueryOrder, millionDs.randomOrder, MILLION_DATA_SIZE);
        printf("===========================================================================================================================\n");

        // 3. TABLE 2B: 真实生产级稳态高频删插滑动窗口 + 命中/未命中混合查询压测大表
        RunDynamicChurnSuite(millionDs);

        // 4. TABLE 3: 严格构造 SizeBalancedTree 的最坏 O(log N) 级联链、O(log^2 N) 多祖先旋转风暴与零滞回乒乓振荡对比 WeightBalancedTree
        RunSBTvsWBTTheoreticalWorstCaseBenchmark(millionDs.sortedOrder, MILLION_DATA_SIZE);

        FreeDatasets(millionDs);
    }

    return 0;
}