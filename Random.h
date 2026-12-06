#pragma once

#include <stdint.h>
#include <math.h>
#include <type_traits>
#include <utility>

#if defined(__GNUC__) || defined(__clang__)
#define RAND_ALWAYS_INLINE inline __attribute__((always_inline))
#define RAND_NOINLINE      __attribute__((noinline))
#elif defined(_MSC_VER)
#define RAND_ALWAYS_INLINE __forceinline
#define RAND_NOINLINE      __declspec(noinline)
#else
#define RAND_ALWAYS_INLINE inline
#define RAND_NOINLINE
#endif

class MT19937_32
{
    static constexpr uint32_t n = 624;
    static constexpr uint32_t m = 397;
    static constexpr uint32_t matrix_a = 0x9908b0dfUL;
    static constexpr uint32_t upper_mask = 0x80000000UL;
    static constexpr uint32_t lower_mask = 0x7fffffffUL;

public:
    explicit MT19937_32(uint32_t seed = 5489UL) noexcept
    {
        index = n;
        mt[0] = seed;
        uint32_t prev = seed;
        for (uint32_t i = 1; i < n; ++i)
        {
            prev = 1812433253UL * (prev ^ (prev >> 30)) + i;
            mt[i] = prev;
        }
    }

    RAND_ALWAYS_INLINE uint32_t generate() noexcept
    {
        uint32_t idx = index;
        if (idx >= n)
        {
            twist();
            idx = 0;
        }

        uint32_t y = mt[idx];
        index = idx + 1;

        y ^= (y >> 11);
        y ^= (y << 7) & 0x9d2c5680UL;
        y ^= (y << 15) & 0xefc60000UL;
        y ^= (y >> 18);
        return y;
    }

private:
    RAND_NOINLINE void twist() noexcept
    {
        uint32_t * __restrict p = mt;

        for (uint32_t i = 0; i < n - m; ++i)
        {
            uint32_t y = (p[i] & upper_mask) | (p[i + 1] & lower_mask);
            p[i] = p[i + m] ^ (y >> 1) ^ ((0U - (y & 1U)) & matrix_a);
        }

        for (uint32_t i = n - m; i < n - 1; ++i)
        {
            uint32_t y = (p[i] & upper_mask) | (p[i + 1] & lower_mask);
            p[i] = p[i - (n - m)] ^ (y >> 1) ^ ((0U - (y & 1U)) & matrix_a);
        }

        uint32_t y = (p[n - 1] & upper_mask) | (p[0] & lower_mask);
        p[n - 1] = p[m - 1] ^ (y >> 1) ^ ((0U - (y & 1U)) & matrix_a);

        index = 0;
    }

private:
    uint32_t mt[n];
    uint32_t index;
};

class MT19937_64
{
    static constexpr uint32_t n = 312;
    static constexpr uint32_t m = 156;
    static constexpr uint64_t matrix_a = 0xb5026f5aa96619e9ULL;
    static constexpr uint64_t upper_mask = 0xffffffff80000000ULL;
    static constexpr uint64_t lower_mask = 0x000000007fffffffULL;

public:
    explicit MT19937_64(uint64_t seed = 5489ULL) noexcept
    {
        index = n;
        mt[0] = seed;
        uint64_t prev = seed;
        for (uint32_t i = 1; i < n; ++i)
        {
            prev = 6364136223846793005ULL * (prev ^ (prev >> 62)) + static_cast<uint64_t>(i);
            mt[i] = prev;
        }
    }

    RAND_ALWAYS_INLINE uint64_t generate() noexcept
    {
        uint32_t idx = index;
        if (idx >= n)
        {
            twist();
            idx = 0;
        }

        uint64_t y = mt[idx];
        index = idx + 1;

        y ^= (y >> 29) & 0x5555555555555555ULL;
        y ^= (y << 17) & 0x71d67fffeda60000ULL;
        y ^= (y << 37) & 0xfff7eee000000000ULL;
        y ^= (y >> 43);
        return y;
    }

private:
    RAND_NOINLINE void twist() noexcept
    {
        uint64_t * __restrict p = mt;

        for (uint32_t i = 0; i < n - m; ++i)
        {
            uint64_t y = (p[i] & upper_mask) | (p[i + 1] & lower_mask);
            p[i] = p[i + m] ^ (y >> 1) ^ ((0ULL - (y & 1ULL)) & matrix_a);
        }

        for (uint32_t i = n - m; i < n - 1; ++i)
        {
            uint64_t y = (p[i] & upper_mask) | (p[i + 1] & lower_mask);
            p[i] = p[i - (n - m)] ^ (y >> 1) ^ ((0ULL - (y & 1ULL)) & matrix_a);
        }

        uint64_t y = (p[n - 1] & upper_mask) | (p[0] & lower_mask);
        p[n - 1] = p[m - 1] ^ (y >> 1) ^ ((0ULL - (y & 1ULL)) & matrix_a);

        index = 0;
    }

private:
    uint64_t mt[n];
    uint32_t index;
};

class PCG_32
{
    static constexpr uint64_t MULTIPLIER_64 = 6364136223846793005ULL;

public:
    explicit PCG_32(uint64_t seed = 0x853c49e6748fea9bULL, uint64_t stream = 0xda3e39cb94b95bdbULL) noexcept
    {
        increment = (stream << 1) | 1ULL;
        state = (seed + increment) * MULTIPLIER_64 + increment;
    }

    RAND_ALWAYS_INLINE uint32_t generate() noexcept
    {
        uint64_t oldstate = state;
        state = oldstate * MULTIPLIER_64 + increment;
        uint32_t xorshifted = static_cast<uint32_t>(((oldstate >> 18u) ^ oldstate) >> 27u);
        uint32_t rot = static_cast<uint32_t>(oldstate >> 59u);
        // return std::rotr(xorshifted, rot);
        return (xorshifted >> rot) | (xorshifted << ((0u - rot) & 31u));
    }

private:
    uint64_t state;
    uint64_t increment;
};

#if defined(__SIZEOF_INT128__)
class PCG_64
{
    static constexpr unsigned __int128 MULTIPLIER_128 =
        (static_cast<unsigned __int128>(0x2360ED051FC65DA4ULL) << 64) | 0x4385DF649FCCF645ULL;
    static constexpr uint64_t MULTIPLIER_64 = 0xDA942042E4DD58B5ULL;

public:
    explicit PCG_64(unsigned __int128 seed = 0x853c49e6748fea9bULL, unsigned __int128 stream = 0xda3e39cb94b95bdbULL) noexcept
    {
        increment = (stream << 1) | 1U;
        state = (seed + increment) * MULTIPLIER_128 + increment;
    }

    RAND_ALWAYS_INLINE uint64_t generate() noexcept
    {
        unsigned __int128 oldstate = state;
        state = oldstate * MULTIPLIER_128 + increment;
        uint64_t hi = static_cast<uint64_t>(oldstate >> 64);
        uint64_t lo = static_cast<uint64_t>(oldstate) | 1ULL;
        hi ^= hi >> 32;
        hi *= MULTIPLIER_64;
        hi ^= hi >> 48;
        return hi * lo;
    }

private:
    unsigned __int128 state;
    unsigned __int128 increment;
};
#endif

template <typename Engine>
class UniformDistribution
{
    using int_t = std::decay_t<decltype(std::declval<Engine>().generate())>;

public:
    UniformDistribution() noexcept = default;

    // return [0, max) using Lemire's nearly divisionless algorithm (fast-path inlined, slow-path outlined)
    RAND_ALWAYS_INLINE int_t randomInteger(Engine & engine, int_t max) const noexcept requires (std::is_same_v<int_t, uint32_t>)
    {
        uint64_t m = static_cast<uint64_t>(engine.generate()) * static_cast<uint64_t>(max);
        if (static_cast<uint32_t>(m) < max)
        {
            return rejectInteger32(engine, max, m);
        }
        return static_cast<uint32_t>(m >> 32);
    }

    // return [0, max)
    RAND_ALWAYS_INLINE int_t randomInteger(Engine & engine, int_t max) const noexcept requires (std::is_same_v<int_t, uint64_t>)
    {
#if defined(__SIZEOF_INT128__)
        unsigned __int128 m = static_cast<unsigned __int128>(engine.generate()) * static_cast<unsigned __int128>(max);
        if (static_cast<uint64_t>(m) < max)
        {
            return rejectInteger64(engine, max, m);
        }
        return static_cast<uint64_t>(m >> 64);
#else
        uint64_t threshold = (0ULL - max) % max;
        uint64_t value;
        do
        {
            value = engine.generate();
        }
        while (value < threshold);

        return value % max;
#endif
    }

    // return [min, max)
    RAND_ALWAYS_INLINE int_t randomInteger(Engine & engine, int_t min, int_t max) const noexcept
    {
        return randomInteger(engine, max - min) + min;
    }

    // return [0, 1) via IEEE-754 bit-manipulation (avoids integer-to-float conversion instruction)
    RAND_ALWAYS_INLINE float randomFloat(Engine & engine) const noexcept requires (std::is_same_v<int_t, uint32_t>)
    {
        union { uint32_t u; float f; } conv;
        conv.u = (engine.generate() >> 9) | 0x3F800000U;
        // return std::bit_cast<float>(conv.u) - 1.0;
        return conv.f - 1.0f;
    }

    // return [0, 1)
    RAND_ALWAYS_INLINE float randomFloat(Engine & engine) const noexcept requires (std::is_same_v<int_t, uint64_t>)
    {
        union { uint32_t u; float f; } conv;
        conv.u = static_cast<uint32_t>(engine.generate() >> 41) | 0x3F800000U;
        // return std::bit_cast<float>(conv.u) - 1.0f;
        return conv.f - 1.0f;
    }

    // return [0, max)
    RAND_ALWAYS_INLINE float randomFloat(Engine & engine, float max) const noexcept
    {
        return randomFloat(engine) * max;
    }

    // return [min, max)
    RAND_ALWAYS_INLINE float randomFloat(Engine & engine, float min, float max) const noexcept
    {
        return ::fmaf(randomFloat(engine), max - min, min);
    }

    // return [0, 1) via IEEE-754 bit-manipulation
    RAND_ALWAYS_INLINE double randomDouble(Engine & engine) const noexcept requires (std::is_same_v<int_t, uint32_t>)
    {
        uint64_t hi = static_cast<uint64_t>(engine.generate() >> 5) << 25;
        uint64_t lo = static_cast<uint64_t>(engine.generate() >> 7);
        union { uint64_t u; double d; } conv;
        conv.u = (hi | lo) | 0x3FF0000000000000ULL;
        // return std::bit_cast<double>(conv.u) - 1.0;
        return conv.d - 1.0;
    }

    // return [0, 1)
    RAND_ALWAYS_INLINE double randomDouble(Engine & engine) const noexcept requires (std::is_same_v<int_t, uint64_t>)
    {
        union { uint64_t u; double d; } conv;
        conv.u = (engine.generate() >> 12) | 0x3FF0000000000000ULL;
        // return std::bit_cast<double>(conv.u) - 1.0;
        return conv.d - 1.0;
    }

    // return [0, max)
    RAND_ALWAYS_INLINE double randomDouble(Engine & engine, double max) const noexcept
    {
        return randomDouble(engine) * max;
    }

    // return [min, max)
    RAND_ALWAYS_INLINE double randomDouble(Engine & engine, double min, double max) const noexcept
    {
        return ::fma(randomDouble(engine), max - min, min);
    }

private:
    static RAND_NOINLINE uint32_t rejectInteger32(Engine & engine, uint32_t max, uint64_t m) noexcept
    {
        uint32_t t = 0U - max;
        if (t >= max)
        {
            t -= max;
            if (t >= max)
            {
                t %= max;
            }
        }

        while (static_cast<uint32_t>(m) < t)
        {
            m = static_cast<uint64_t>(engine.generate()) * static_cast<uint64_t>(max);
        }

        return static_cast<uint32_t>(m >> 32);
    }

#if defined(__SIZEOF_INT128__)
    static RAND_NOINLINE uint64_t rejectInteger64(Engine & engine, uint64_t max, unsigned __int128 m) noexcept
    {
        uint64_t t = 0ULL - max;
        if (t >= max)
        {
            t -= max;
            if (t >= max)
            {
                t %= max;
            }
        }

        while (static_cast<uint64_t>(m) < t)
        {
            m = static_cast<unsigned __int128>(engine.generate()) * static_cast<unsigned __int128>(max);
        }

        return static_cast<uint64_t>(m >> 64);
    }
#endif
};

template <typename Engine>
class NormalDistribution
{
    using int_t = std::decay_t<decltype(std::declval<Engine>().generate())>;

public:
    NormalDistribution() noexcept : spare(0.0), has_spare(false)
    {

    }

    RAND_ALWAYS_INLINE double random(Engine & engine) noexcept
    {
        if (has_spare)
        {
            has_spare = false;
            return spare;
        }

        return generatePair(engine);
    }

    RAND_ALWAYS_INLINE double random(Engine & engine, double mean, double stddev) noexcept
    {
        double standard = random(engine);
        return ::fma(stddev, standard, mean);
    }

private:
    static RAND_ALWAYS_INLINE double uniformSignedUnit(Engine & engine) noexcept requires (std::is_same_v<int_t, uint64_t>)
    {
        union { uint64_t u; double d; } conv;
        conv.u = (engine.generate() >> 12) | 0x4000000000000000ULL;
        // return std::bit_cast<double>(conv.u) - 3.0;
        return conv.d - 3.0;
    }

    static RAND_ALWAYS_INLINE double uniformSignedUnit(Engine & engine) noexcept requires (std::is_same_v<int_t, uint32_t>)
    {
        union { uint64_t u; double d; } conv;
        uint64_t hi = static_cast<uint64_t>(engine.generate() >> 5) << 25;
        uint64_t lo = static_cast<uint64_t>(engine.generate() >> 7);
        conv.u = (hi | lo) | 0x4000000000000000ULL;
        // return std::bit_cast<double>(conv.u) - 3.0;
        return conv.d - 3.0;
    }

    RAND_NOINLINE double generatePair(Engine & engine) noexcept
    {
        double u, v, s;
        do
        {
            u = uniformSignedUnit(engine);
            v = uniformSignedUnit(engine);
            s = ::fma(u, u, v * v);
        }
        while (s >= 1.0 || s == 0.0);

        double multiplier = ::sqrt(-2.0 * ::log(s) / s);
        spare = v * multiplier;
        has_spare = true;
        return u * multiplier;
    }

private:
    double spare;
    bool has_spare;
};