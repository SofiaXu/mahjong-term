#pragma once
#include <string>
#include <vector>
#include <random>
#include <chrono>
#include <algorithm>
#include <iostream>

inline std::mt19937_64 &rng()
{
    static std::mt19937_64 g{static_cast<uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count())};
    return g;
}

template <class T>
inline void shuffle_vec(std::vector<T> &v)
{
    std::shuffle(v.begin(), v.end(), rng());
}

// ANSI helpers
namespace ansi
{
    inline std::string hide_cursor() { return "\x1b[?25l"; }
    inline std::string show_cursor() { return "\x1b[?25h"; }
    inline std::string alt_screen_on() { return "\x1b[?1049h"; }
    inline std::string alt_screen_off() { return "\x1b[?1049l"; }
    inline std::string clear() { return "\x1b[2J"; }
    inline std::string home() { return "\x1b[H"; }
    inline std::string move(int r, int c) { return "\x1b[" + std::to_string(r) + ";" + std::to_string(c) + "H"; }
    inline std::string dim() { return "\x1b[2m"; }
    inline std::string bold() { return "\x1b[1m"; }
    inline std::string reset() { return "\x1b[0m"; }
    inline std::string invert() { return "\x1b[7m"; }
    inline std::string gray() { return "\x1b[90m"; }
    inline std::string bg_green() { return "\x1b[42m"; }
}

inline void wait_key()
{
    std::cout << ansi::bold() << "按回车继续..." << ansi::reset() << std::flush;
    std::string dummy;
    std::getline(std::cin, dummy);
}
