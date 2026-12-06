#pragma once 

#include <stddef.h> // size_t
#include <concepts>
#include <type_traits>

template <typename T>
concept HashCode = std::unsigned_integral<T> && !std::same_as<T, bool>;

template <HashCode hash_code_t> requires (sizeof(hash_code_t) >= 8)
constexpr hash_code_t HashMix(hash_code_t h) noexcept
{
    h ^= h >> 30;
    h *= 0xbf58476d1ce4e5b9ULL;
    h ^= h >> 27;
    h *= 0x94d049bb133111ebULL;
    h ^= h >> 31;
    return h;
}

template <HashCode hash_code_t> requires (sizeof(hash_code_t) == 4)
constexpr hash_code_t HashMix(hash_code_t h) noexcept
{
    h ^= h >> 16;
    h *= static_cast<hash_code_t>(0x85ebca6bU);
    h ^= h >> 13;
    return h;
}

template <HashCode hash_code_t> requires (sizeof(hash_code_t) < 4)
constexpr hash_code_t HashMix(hash_code_t h) noexcept
{
    return h ^ (h >> (sizeof(hash_code_t) * 4));
}

template <HashCode hash_code_t, std::integral T>
constexpr hash_code_t Hash(T t) noexcept
{
    using U = typename std::make_unsigned<T>::type;
    U u = static_cast<U>(t);
    return static_cast<hash_code_t>(HashMix(u));
}

template <HashCode hash_code_t>
constexpr hash_code_t Hash(char const * pcszKey) noexcept
{
    hash_code_t result = 0;
    unsigned char c;
    while ((c = static_cast<unsigned char>(*pcszKey++)) != '\0')
    {
        result = result * 131 + static_cast<hash_code_t>(c);
    }

    return HashMix(result);
}

template <HashCode hash_code_t>
constexpr hash_code_t Hash(char const * pcszKey, size_t stChars) noexcept
{
    hash_code_t result = 0;
    for (; stChars > 0; --stChars)
    {
        result = result * 131 + static_cast<hash_code_t>(static_cast<unsigned char>(*pcszKey++));
    }

    return HashMix(result);
}