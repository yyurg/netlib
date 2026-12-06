#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "Log.h"
#include "Memory.h"

// ============================================================================
// 高精度计时与快速随机数生成器 (XorShift64*)
// ============================================================================
static uint64_t GetTimeNS() noexcept
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ULL + static_cast<uint64_t>(ts.tv_nsec);
}

static uint64_t g_ui64RngState = 0x853c49e6748fea9bULL;

static inline uint32_t FastRand() noexcept
{
    uint64_t x = g_ui64RngState;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_ui64RngState = x;
    return static_cast<uint32_t>((x * 0x2545F4914F6CDD1DULL) >> 32);
}

// 按指定 Wheel 百分比生成超时 tick 数
// ui32WheelPct: 0 ~ 100，代表落入 [1, 65536] (Wheel) 的概率百分比
static inline size_t GenTickByRatio(uint32_t ui32WheelPct, size_t stHeapMaxTick = 262144) noexcept
{
    uint32_t const ui32Roll = FastRand() % 100;
    if (ui32Roll < ui32WheelPct)
    {
        // 落入单层时间轮: [1, 65536]
        return 1 + (FastRand() % 65536);
    }
    else
    {
        // 落入配对堆: [65537, stHeapMaxTick]
        size_t const stHeapSpan = stHeapMaxTick - 65536;
        return 65537 + (FastRand() % stHeapSpan);
    }
}

// ============================================================================
// 第一部分：全方位功能正确性与边界排雷测试套件
// ============================================================================
struct VerifyTaskCtx
{
    size_t m_stExpectedTick;
    size_t m_stRepeatLeft;
    size_t m_stRepeatInterval;
    int    m_i32LastResult;
    bool   m_bActive;
};

static size_t g_stSuccessCount = 0;
static size_t g_stCancelCount = 0;
static size_t g_stExceptCount = 0;
static size_t g_stLastTriggeredTick = 0;

static void OnVerifyCallback(Timer * pTimer, Scheduler * pScheduler, int i32ResultCode)
{
    VerifyTaskCtx * pCtx = static_cast<VerifyTaskCtx *>(pScheduler->m_pvCtx);

    // 校验不能重复触发同一个未激活定时器
    if (!pCtx->m_bActive)
    {
        printf("[FATAL] Double callback or callback on inactive timer! ResultCode: %d\n", i32ResultCode);
        abort();
    }

    pCtx->m_bActive = false;
    pCtx->m_i32LastResult = i32ResultCode;

    if (i32ResultCode == NETLIB_RESULT_SUCCESS)
    {
        ++g_stSuccessCount;
        size_t const stNow = netlib_timer_get_tick_count(pTimer);

        // 1. 校验触发刻度必须 100% 精确等于预期刻度
        if (stNow != pCtx->m_stExpectedTick)
        {
            printf("[FATAL] Tick mismatch! Expected: %zu, Actual: %zu\n", pCtx->m_stExpectedTick, stNow);
            abort();
        }

        // 2. 校验全局触发时间单调不减（绝不允许时间倒流或漏触发后补触发）
        if (stNow < g_stLastTriggeredTick)
        {
            printf("[FATAL] Time went backwards or missed expiration! LastTick: %zu, CurrTick: %zu\n",
                   g_stLastTriggeredTick, stNow);
            abort();
        }
        g_stLastTriggeredTick = stNow;

        // 3. 测试回调内立即重新 dispatch（含同桶 65536 边界防死循环）
        if (pCtx->m_stRepeatLeft > 0)
        {
            --pCtx->m_stRepeatLeft;
            size_t const stInterval = pCtx->m_stRepeatInterval;
            size_t const stRealStep = (stInterval == 0) ? 1 : stInterval;
            pCtx->m_stExpectedTick = stNow + stRealStep;
            pCtx->m_bActive = true;
            netlib_timer_dispatch_scheduler(pTimer, pScheduler, stInterval);
        }
    }
    else if (i32ResultCode == NETLIB_RESULT_CANCEL)
    {
        ++g_stCancelCount;
    }
    else if (i32ResultCode == NETLIB_RESULT_EXCEPT)
    {
        ++g_stExceptCount;
    }
}

static void RunAllCorrectnessTests()
{
    printf("================================================================================\n");
    printf("[Part 1] Running Comprehensive Functional & Boundary Correctness Suite...\n");
    printf("================================================================================\n");

    void *  pvMem = g_oAllocator.allocate(netlib_timer_get_size());
    Timer * pTimer = netlib_timer_construct(pvMem);

    static constexpr size_t TASK_COUNT = 30000;
    Scheduler *     aSchedulers = static_cast<Scheduler *>(g_oAllocator.allocate(sizeof(Scheduler) * TASK_COUNT));
    VerifyTaskCtx * aCtxs = static_cast<VerifyTaskCtx *>(g_oAllocator.allocate(sizeof(VerifyTaskCtx) * TASK_COUNT));
    memset(aSchedulers, 0, sizeof(Scheduler) * TASK_COUNT);
    memset(aCtxs, 0, sizeof(VerifyTaskCtx) * TASK_COUNT);

    g_stSuccessCount = 0;
    g_stCancelCount = 0;
    g_stExceptCount = 0;
    g_stLastTriggeredTick = 0;

    size_t stExpectedSuccess = 0;
    size_t stExpectedCancel = 0;

    // ------------------------------------------------------------------------
    // [Test 1-A] 边界值测试 (0, 1, 63, 64, 65, 4095, 4096, 65535, 65536, 65537)
    //            以及回调内重入 dispatch(65536) 与 dispatch(1)
    // ------------------------------------------------------------------------
    size_t const aBoundaryDeltas[] = {0, 1, 63, 64, 65, 127, 128, 4095, 4096, 4097, 65535, 65536, 65537, 65538, 131072};
    size_t const stBoundaryKinds = sizeof(aBoundaryDeltas) / sizeof(aBoundaryDeltas[0]);

    for (size_t i = 0; i < 5000; ++i)
    {
        size_t const stNow = netlib_timer_get_tick_count(pTimer);
        size_t const stDelta = aBoundaryDeltas[i % stBoundaryKinds];
        size_t const stActualDelta = (stDelta == 0) ? 1 : stDelta;

        aCtxs[i].m_stExpectedTick = stNow + stActualDelta;
        aCtxs[i].m_stRepeatLeft = (i % 50 == 0) ? 2 : 0;
        aCtxs[i].m_stRepeatInterval = (i % 100 == 0) ? 65536 : 1; // 测试同桶重入与单步重入
        aCtxs[i].m_bActive = true;

        aSchedulers[i].m_pvCtx = &aCtxs[i];
        aSchedulers[i].m_pfnOnSchedulerCallback = &OnVerifyCallback;

        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], stDelta);
        stExpectedSuccess += (1 + aCtxs[i].m_stRepeatLeft);
    }

    // ------------------------------------------------------------------------
    // [Test 1-B] 跨结构双向横跳测试 (Wheel -> Heap, Heap -> Wheel, Heap -> Heap, Wheel -> Wheel)
    // ------------------------------------------------------------------------
    for (size_t i = 5000; i < 15000; ++i)
    {
        size_t const stNow = netlib_timer_get_tick_count(pTimer);
        // 先交替插入 Wheel 或 Heap
        size_t const stInitDelta = (i & 1) ? (1 + (FastRand() % 65536)) : (65537 + (FastRand() % 100000));

        aCtxs[i].m_stExpectedTick = stNow + stInitDelta;
        aCtxs[i].m_stRepeatLeft = 0;
        aCtxs[i].m_stRepeatInterval = 0;
        aCtxs[i].m_bActive = true;

        aSchedulers[i].m_pvCtx = &aCtxs[i];
        aSchedulers[i].m_pfnOnSchedulerCallback = &OnVerifyCallback;

        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], stInitDelta);

        // 立即对任务做跨区 refresh 或 delay
        switch (i % 5)
        {
        case 0: // 强制 refresh 到 Wheel
        {
            size_t const stNewDelta = 1 + (FastRand() % 65536);
            aCtxs[i].m_stExpectedTick = stNow + stNewDelta;
            netlib_timer_refresh_scheduler(pTimer, &aSchedulers[i], stNewDelta);
            ++stExpectedSuccess;
            break;
        }
        case 1: // 强制 refresh 到 Heap
        {
            size_t const stNewDelta = 65537 + (FastRand() % 100000);
            aCtxs[i].m_stExpectedTick = stNow + stNewDelta;
            netlib_timer_refresh_scheduler(pTimer, &aSchedulers[i], stNewDelta);
            ++stExpectedSuccess;
            break;
        }
        case 2: // 测试 delay 顺延（可能从 Wheel 跨入 Heap）
        {
            size_t const stExtra = 1 + (FastRand() % 70000);
            aCtxs[i].m_stExpectedTick += stExtra;
            netlib_timer_delay_scheduler(pTimer, &aSchedulers[i], stExtra);
            ++stExpectedSuccess;
            break;
        }
        case 3: // 测试两次连续 refresh (Heap -> Wheel -> Heap)
        {
            size_t const stMidDelta = 1 + (FastRand() % 1000);
            netlib_timer_refresh_scheduler(pTimer, &aSchedulers[i], stMidDelta);
            size_t const stFinalDelta = 65537 + (FastRand() % 50000);
            aCtxs[i].m_stExpectedTick = stNow + stFinalDelta;
            netlib_timer_refresh_scheduler(pTimer, &aSchedulers[i], stFinalDelta);
            ++stExpectedSuccess;
            break;
        }
        default: // 取消任务
        {
            netlib_timer_cancel_scheduler(pTimer, &aSchedulers[i]);
            ++stExpectedCancel;
            break;
        }
        }
    }

    // ------------------------------------------------------------------------
    // [Test 1-C] Lazy Bitmap 脏位图折磨测试 (Dirty-Bit Torture & Jump-Tick Test)
    //            制造海量被掏空的脏位图桶，随后以随机步长 (1 ~ 500) 跳跃推进 tick
    // ------------------------------------------------------------------------
    for (size_t i = 15000; i < TASK_COUNT; ++i)
    {
        size_t const stNow = netlib_timer_get_tick_count(pTimer);
        size_t const stDelta = 1 + (FastRand() % 65536);

        aCtxs[i].m_stExpectedTick = stNow + stDelta;
        aCtxs[i].m_stRepeatLeft = 0;
        aCtxs[i].m_stRepeatInterval = 0;
        aCtxs[i].m_bActive = true;

        aSchedulers[i].m_pvCtx = &aCtxs[i];
        aSchedulers[i].m_pfnOnSchedulerCallback = &OnVerifyCallback;

        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], stDelta);

        // 80% 的任务立即 cancel，在 L2/L1/L0 位图中留下大量空桶脏 bit！
        if ((i % 5) != 0)
        {
            netlib_timer_cancel_scheduler(pTimer, &aSchedulers[i]);
            ++stExpectedCancel;
        }
        else
        {
            ++stExpectedSuccess;
        }
    }

    // 以随机跨步 (1 ~ 250 ticks) 推进时间，彻底检验位图跳帧与跨步 tick(N) 的准确性
    size_t stTotalAdvanced = 0;
    while (stTotalAdvanced < 350000)
    {
        size_t const stStep = 1 + (FastRand() % 250);
        netlib_timer_tick(pTimer, stStep);
        stTotalAdvanced += stStep;
    }

    assert(g_stSuccessCount == stExpectedSuccess);
    assert(g_stCancelCount == stExpectedCancel);
    assert(g_stExceptCount == 0);
    printf("  -> [PASS] Test 1-A/B/C: %zu expirations & %zu cancellations (100%% tick accuracy)!\n",
           g_stSuccessCount, g_stCancelCount);

    // ------------------------------------------------------------------------
    // [Test 1-D] flush() 完整性与复用恢复测试
    // ------------------------------------------------------------------------
    size_t const stFlushTestCount = 10000;
    size_t       stActiveForFlush = 0;
    for (size_t i = 0; i < stFlushTestCount; ++i)
    {
        size_t const stNow = netlib_timer_get_tick_count(pTimer);
        size_t const stDelta = (i & 1) ? (1 + (FastRand() % 65536)) : (65537 + (FastRand() % 100000));
        aCtxs[i].m_stExpectedTick = stNow + stDelta;
        aCtxs[i].m_stRepeatLeft = 0;
        aCtxs[i].m_stRepeatInterval = 0;
        aCtxs[i].m_bActive = true;

        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], stDelta);
        if (i % 3 == 0)
        {
            // 故意 cancel 1/3 制造脏位图后再调 flush()
            netlib_timer_cancel_scheduler(pTimer, &aSchedulers[i]);
        }
        else
        {
            ++stActiveForFlush;
        }
    }

    netlib_timer_flush(pTimer);
    assert(g_stExceptCount == stActiveForFlush);

    // 验证 flush 之后定时器状态干净，可继续正常 dispatch 和 tick
    size_t const stBeforeReuseSuccess = g_stSuccessCount;
    size_t const stNowAfterFlush = netlib_timer_get_tick_count(pTimer);
    aCtxs[0].m_stExpectedTick = stNowAfterFlush + 100;
    aCtxs[0].m_stRepeatLeft = 0;
    aCtxs[0].m_bActive = true;
    netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[0], 100);
    netlib_timer_tick(pTimer, 100);
    assert(g_stSuccessCount == stBeforeReuseSuccess + 1);

    printf("  -> [PASS] Test 1-D    : flush() aborted %zu timers & post-flush reuse verified!\n\n",
           g_stExceptCount);

    (void)stExpectedSuccess;
    (void)stExpectedCancel;
    (void)stActiveForFlush;
    (void)stBeforeReuseSuccess;

    g_oAllocator.deallocate(aCtxs);
    g_oAllocator.deallocate(aSchedulers);
    netlib_timer_destroy(pTimer);
    g_oAllocator.deallocate(pvMem);
}

// ============================================================================
// 第二部分：5 种分布场景 (100% Wheel ~ 100% Heap) 全接口耗时与吞吐量压测
// ============================================================================
static void OnBenchNoopCallback(Timer * pTimer, Scheduler * pScheduler, int i32ResultCode)
{
    (void)pTimer;
    (void)pScheduler;
    if (i32ResultCode == NETLIB_RESULT_SUCCESS)
    {
        ++g_stSuccessCount;
    }
    else if (i32ResultCode == NETLIB_RESULT_CANCEL)
    {
        ++g_stCancelCount;
    }
    else if (i32ResultCode == NETLIB_RESULT_EXCEPT)
    {
        ++g_stExceptCount;
    }
}

static void PrintMetricRow(char const * pcszApiName, size_t stOpCount, uint64_t ui64ElapsedNS, char const * pcszExtra = "")
{
    double const dTotalMS = static_cast<double>(ui64ElapsedNS) / 1e6;
    double const dNsPerOp = static_cast<double>(ui64ElapsedNS) / static_cast<double>(stOpCount);
    double const dMops = (static_cast<double>(stOpCount) * 1000.0) / static_cast<double>(ui64ElapsedNS);

    printf("  | %-18s | %10zu | %9.2f ms | %8.2f ns/op | %9.2f M/s | %s\n",
           pcszApiName, stOpCount, dTotalMS, dNsPerOp, dMops, pcszExtra);
}

static void RunDistributionScenarioBench(
    char const * pcszScenarioName,
    uint32_t     ui32WheelPct,
    size_t       stTaskCount,
    size_t       stHeapMaxTick)
{
    printf("--------------------------------------------------------------------------------\n");
    printf("[Scenario] %-38s (Wheel: %3u%%, Heap: %3u%%, Tasks: %zu)\n",
           pcszScenarioName, ui32WheelPct, 100U - ui32WheelPct, stTaskCount);
    printf("--------------------------------------------------------------------------------\n");
    printf("  | %-18s | %10s | %12s | %14s | %13s | %s\n",
           "Interface / Phase", "Operations", "Total Time", "Avg Latency", "Throughput", "Notes");
    printf("  |--------------------|------------|--------------|----------------|---------------|------\n");

    void *      pvMem = g_oAllocator.allocate(netlib_timer_get_size());
    Timer *     pTimer = netlib_timer_construct(pvMem);
    Scheduler * aSchedulers = static_cast<Scheduler *>(g_oAllocator.allocate(sizeof(Scheduler) * stTaskCount));
    size_t *    aRandTicks1 = static_cast<size_t *>(g_oAllocator.allocate(sizeof(size_t) * stTaskCount));
    size_t *    aRandTicks2 = static_cast<size_t *>(g_oAllocator.allocate(sizeof(size_t) * stTaskCount));
    size_t *    aDelayTicks = static_cast<size_t *>(g_oAllocator.allocate(sizeof(size_t) * stTaskCount));

    // 预先生成测试随机数，排除随机数生成本身的时间干扰，确保测出的是纯定时器接口开销
    size_t stMaxPossibleExpire = 0;
    for (size_t i = 0; i < stTaskCount; ++i)
    {
        aSchedulers[i].m_pvCtx = nullptr;
        aSchedulers[i].m_pfnOnSchedulerCallback = &OnBenchNoopCallback;

        aRandTicks1[i] = GenTickByRatio(ui32WheelPct, stHeapMaxTick);
        aRandTicks2[i] = GenTickByRatio(ui32WheelPct, stHeapMaxTick);
        aDelayTicks[i] = 1 + (FastRand() % 2048);

        if (aRandTicks2[i] + aDelayTicks[i] > stMaxPossibleExpire)
        {
            stMaxPossibleExpire = aRandTicks2[i] + aDelayTicks[i];
        }
    }

    g_stSuccessCount = 0;
    g_stCancelCount = 0;
    g_stExceptCount = 0;

    // 1. 压测 dispatch()：挂载全部 stTaskCount 个定时器
    uint64_t ui64Start = GetTimeNS();
    for (size_t i = 0; i < stTaskCount; ++i)
    {
        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], aRandTicks1[i]);
    }
    uint64_t const ui64DispatchNS = GetTimeNS() - ui64Start;
    PrintMetricRow("dispatch()", stTaskCount, ui64DispatchNS, "Insert all timers");

    // 2. 压测 refresh()：按同分布比例刷新全部 stTaskCount 个定时器
    ui64Start = GetTimeNS();
    for (size_t i = 0; i < stTaskCount; ++i)
    {
        netlib_timer_refresh_scheduler(pTimer, &aSchedulers[i], aRandTicks2[i]);
    }
    uint64_t const ui64RefreshNS = GetTimeNS() - ui64Start;
    PrintMetricRow("refresh()", stTaskCount, ui64RefreshNS, "Update all timers");

    // 3. 压测 delay()：对全部 stTaskCount 个定时器顺延超时时间
    ui64Start = GetTimeNS();
    for (size_t i = 0; i < stTaskCount; ++i)
    {
        netlib_timer_delay_scheduler(pTimer, &aSchedulers[i], aDelayTicks[i]);
    }
    uint64_t const ui64DelayNS = GetTimeNS() - ui64Start;
    PrintMetricRow("delay()", stTaskCount, ui64DelayNS, "Extend all timers");

    // 4. 压测 cancel()：取消前 20% 的定时器
    size_t const stCancelCount = stTaskCount / 5;
    ui64Start = GetTimeNS();
    for (size_t i = 0; i < stCancelCount; ++i)
    {
        netlib_timer_cancel_scheduler(pTimer, &aSchedulers[i]);
    }
    uint64_t const ui64CancelNS = GetTimeNS() - ui64Start;
    PrintMetricRow("cancel()", stCancelCount, ui64CancelNS, "Cancel 20% timers");

    // 5. 压测 tick(1) 触发：推进时间直至剩余 80% 定时器全部到期触发
    size_t const stExpireCount = stTaskCount - stCancelCount;
    ui64Start = GetTimeNS();
    for (size_t t = 0; t <= stMaxPossibleExpire; ++t)
    {
        netlib_timer_tick(pTimer, 1);
    }
    uint64_t const ui64TickNS = GetTimeNS() - ui64Start;

    char szTickNote[64];
    snprintf(szTickNote, sizeof(szTickNote), "Fire 80%% (%zu ticks)", stMaxPossibleExpire + 1);
    PrintMetricRow("tick() [expire]", stExpireCount, ui64TickNS, szTickNote);

    assert(g_stCancelCount == stCancelCount);
    assert(g_stSuccessCount == stExpireCount);

    // 6. 压测 flush()：重新插入 stTaskCount 个任务，然后测试一次性 flush 清空耗时
    for (size_t i = 0; i < stTaskCount; ++i)
    {
        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], aRandTicks1[i]);
    }
    ui64Start = GetTimeNS();
    netlib_timer_flush(pTimer);
    uint64_t const ui64FlushNS = GetTimeNS() - ui64Start;
    PrintMetricRow("flush()", stTaskCount, ui64FlushNS, "Abort 100% timers");

    assert(g_stExceptCount == stTaskCount);
    printf("\n");

    g_oAllocator.deallocate(aDelayTicks);
    g_oAllocator.deallocate(aRandTicks2);
    g_oAllocator.deallocate(aRandTicks1);
    g_oAllocator.deallocate(aSchedulers);
    netlib_timer_destroy(pTimer);
    g_oAllocator.deallocate(pvMem);
}

// ============================================================================
// 第三部分：稀疏空转跳帧压测 (Sparse Tickless Jump Benchmark)
// 专门体现 ENABLE_TIMER_BITMAP 三级位图在大跨度 tick(step) 下的 O(1) 跳帧威力
// ============================================================================
static void RunSparseIdleJumpBench()
{
    static constexpr size_t SPARSE_TIMERS = 10000;
    static constexpr size_t TOTAL_TICKS = 10000000; // 推进 1000 万个 tick
    static constexpr size_t TICK_STEP = 100;      // 每次跨步推进 100 ticks

    printf("--------------------------------------------------------------------------------\n");
    printf("[Scenario] Sparse Load Jump-Tick Benchmark (10K timers across 10M ticks, step=%zu)\n", TICK_STEP);
    printf("--------------------------------------------------------------------------------\n");

    void *      pvMem = g_oAllocator.allocate(netlib_timer_get_size());
    Timer *     pTimer = netlib_timer_construct(pvMem);
    Scheduler * aSchedulers = static_cast<Scheduler *>(g_oAllocator.allocate(sizeof(Scheduler) * SPARSE_TIMERS));

    g_stSuccessCount = 0;
    for (size_t i = 0; i < SPARSE_TIMERS; ++i)
    {
        aSchedulers[i].m_pvCtx = nullptr;
        aSchedulers[i].m_pfnOnSchedulerCallback = &OnBenchNoopCallback;
        netlib_timer_dispatch_scheduler(pTimer, &aSchedulers[i], 1 + (FastRand() % 65536));
    }

    uint64_t const ui64Start = GetTimeNS();
    for (size_t t = 0; t < TOTAL_TICKS; t += TICK_STEP)
    {
        netlib_timer_tick(pTimer, TICK_STEP);
    }
    uint64_t const ui64ElapsedNS = GetTimeNS() - ui64Start;

    assert(g_stSuccessCount == SPARSE_TIMERS);
    printf("  -> Elapsed Time : %8.2f ms for %zu ticks (%zu calls to tick(%zu))\n",
           ui64ElapsedNS / 1e6, TOTAL_TICKS, TOTAL_TICKS / TICK_STEP, TICK_STEP);
    printf("  -> Advance Speed: %8.2f M ticks/sec (%.2f ns per tick(100) call)\n",
           (TOTAL_TICKS * 1000.0) / ui64ElapsedNS,
           static_cast<double>(ui64ElapsedNS) / (TOTAL_TICKS / TICK_STEP));
    printf("================================================================================\n");

    g_oAllocator.deallocate(aSchedulers);
    netlib_timer_destroy(pTimer);
    g_oAllocator.deallocate(pvMem);
}

int main()
{
    // 关闭高频日志，避免 I/O 影响压测准确性
    netlib_disable_log("TIMER", nullptr);

    // 第一阶段：严格验证定时器所有功能、边界条件、Lazy Bitmap 脏位图与跨结构迁移无 Bug
    RunAllCorrectnessTests();

    // 第二阶段：5 种典型分布场景下的全接口平均耗时与吞吐量压测 (默认 100 万级任务)
    static constexpr size_t BENCH_TASKS = 1000000;
    static constexpr size_t HEAP_MAX_TICKS = 262144;

    printf("================================================================================\n");
    printf("[Part 2] Running 5-Scenario Multi-Distribution Throughput Benchmarks...\n");
    printf("================================================================================\n\n");

    // 场景 1: 100% Wheel (全部落在 <= 65536 的 O(1) 单层时间轮中)
    RunDistributionScenarioBench("1. 100% Wheel (Pure O(1) Fast-Path)", 100, BENCH_TASKS, HEAP_MAX_TICKS);

    // 场景 2: 大部分 Wheel (90% Wheel + 10% PairingHeap，最贴近真实网关/游戏服业务)
    RunDistributionScenarioBench("2. Mostly Wheel (90% Wheel / 10% Heap)", 90, BENCH_TASKS, HEAP_MAX_TICKS);

    // 场景 3: 一半 Wheel 一半 Heap (50% Wheel + 50% PairingHeap，高频跨区迁移压力最大)
    RunDistributionScenarioBench("3. Half & Half (50% Wheel / 50% Heap)", 50, BENCH_TASKS, HEAP_MAX_TICKS);

    // 场景 4: 少量 Wheel 大部分 Heap (10% Wheel + 90% PairingHeap，长周期任务主导)
    RunDistributionScenarioBench("4. Few Wheel (10% Wheel / 90% Heap)", 10, BENCH_TASKS, HEAP_MAX_TICKS);

    // 场景 5: 100% Heap (全部落在 > 65536 的侵入式配对堆中)
    RunDistributionScenarioBench("5. 100% PairingHeap (Pure Overflow)", 0, BENCH_TASKS, HEAP_MAX_TICKS);

    // 第三阶段：稀疏负载下的大步长空转跳帧压测
    RunSparseIdleJumpBench();

    return 0;
}