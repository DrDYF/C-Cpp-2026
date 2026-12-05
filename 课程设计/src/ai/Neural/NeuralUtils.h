#pragma once

#include <cstdint>

template <typename ElemType, int Size>
constexpr int arraySize(ElemType (&arr)[Size])
{
    return Size;
}

template <class T>
constexpr T power(T base, unsigned exponent)
{
    return (exponent == 0) ? 1
           : (exponent % 2 == 0)
               ? power(base, exponent / 2) * power(base, exponent / 2)
               : base * power(base, (exponent - 1) / 2) * power(base, (exponent - 1) / 2);
}

constexpr bool isPowerOfTwo(uint64_t x)
{
    return (x & (x - 1)) == 0;
}

constexpr uint64_t floorLog2(uint64_t x)
{
    return x == 1 ? 0 : 1 + floorLog2(x >> 1);
}

constexpr uint32_t combineNumber(uint32_t n, uint32_t m)
{
    uint64_t r = 1;
    for (unsigned int i = n; i < m + n; i++)
        r *= i;
    for (unsigned int i = 2; i <= m; i++)
        r /= i;
    return (uint32_t)r;
}

template <typename Container, typename ElemType>
bool contains(const Container &c, ElemType elem)
{
    for (auto it = c.cbegin(); it != c.end(); it++) {
        if (*it == elem)
            return true;
    }
    return false;
}




