#pragma once

#include <concepts>

template <std::integral T> requires (sizeof(T) >= 2)
class Atomic
{
public:
    Atomic(Atomic const & other) noexcept : m_value(other.get())
    {

    }

    Atomic & operator=(Atomic const & other) noexcept
    {
        set(other.get());
        return *this;
    }

    Atomic(Atomic && other) noexcept : m_value(other.get())
    {

    }

    Atomic & operator=(Atomic && other) noexcept
    {
        set(other.get());
        return *this;
    }

    explicit Atomic(T value = 0) noexcept : m_value(value)
    {

    }

    Atomic & operator=(T value) noexcept
    {
        set(value);
        return *this;
    }

    T get() const noexcept
    {
        return load(__ATOMIC_RELAXED);
    }

    void set(T value) noexcept
    {
        store(value, __ATOMIC_RELAXED);
    }

    T load(int mem_order = __ATOMIC_ACQUIRE) const noexcept
    {
        return __atomic_load_n(&m_value, mem_order);
    }

    void store(T value, int mem_order = __ATOMIC_RELEASE) noexcept
    {
        __atomic_store_n(&m_value, value, mem_order);
    }

    T swap(T value = 0, int mem_order = __ATOMIC_ACQ_REL) noexcept
    {
        return __atomic_exchange_n(&m_value, value, mem_order);
    }

    bool cas(T & old, T value, bool weak = true, int succ_mem_order = __ATOMIC_ACQ_REL, int fail_mem_order = __ATOMIC_ACQUIRE) noexcept
    {
        return __atomic_compare_exchange_n(&m_value, &old, value, weak, succ_mem_order, fail_mem_order);
    }

    T fetch_add(T value, int mem_order = __ATOMIC_RELAXED) noexcept
    {
        return __atomic_fetch_add(&m_value, value, mem_order);
    }

    T fetch_sub(T value, int mem_order = __ATOMIC_RELAXED) noexcept
    {
        return __atomic_fetch_sub(&m_value, value, mem_order);
    }

    T fetch_and(T value, int mem_order = __ATOMIC_RELAXED) noexcept
    {
        return __atomic_fetch_and(&m_value, value, mem_order);
    }

    T fetch_or(T value, int mem_order = __ATOMIC_RELAXED) noexcept
    {
        return __atomic_fetch_or(&m_value, value, mem_order);
    }

    T fetch_xor(T value, int mem_order = __ATOMIC_RELAXED) noexcept
    {
        return __atomic_fetch_xor(&m_value, value, mem_order);
    }

    T operator++() noexcept
    {
        return __atomic_add_fetch(&m_value, 1, __ATOMIC_RELAXED);
    }

    T operator++(int) noexcept
    {
        return __atomic_fetch_add(&m_value, 1, __ATOMIC_RELAXED);
    }

    T operator--() noexcept
    {
        return __atomic_sub_fetch(&m_value, 1, __ATOMIC_RELAXED);
    }

    T operator--(int) noexcept
    {
        return __atomic_fetch_sub(&m_value, 1, __ATOMIC_RELAXED);
    }

    T operator+=(T value) noexcept
    {
        return __atomic_add_fetch(&m_value, value, __ATOMIC_RELAXED);
    }

    T operator-=(T value) noexcept
    {
        return __atomic_sub_fetch(&m_value, value, __ATOMIC_RELAXED);
    }

    T operator&=(T value) noexcept
    {
        return __atomic_and_fetch(&m_value, value, __ATOMIC_RELAXED);
    }

    T operator|=(T value) noexcept
    {
        return __atomic_or_fetch(&m_value, value, __ATOMIC_RELAXED);
    }

    T operator^=(T value) noexcept
    {
        return __atomic_xor_fetch(&m_value, value, __ATOMIC_RELAXED);
    }

private:
    alignas(sizeof(T)) T m_value;
};