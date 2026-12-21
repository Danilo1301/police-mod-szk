#pragma once
// Cache de std::filesystem::exists para caminhos consultados por frame.
// No Android (/storage/emulated, FUSE) cada stat() custa caro; checar arquivos
// ausentes todo frame derrubava o FPS. Positivos: 60s. Negativos: 5s.
#include <string>
#include <filesystem>
#include <unordered_map>
#include <chrono>

inline bool SZKFileExists(const std::string& p)
{
    using clock = std::chrono::steady_clock;
    static std::unordered_map<std::string, std::pair<bool, clock::time_point>> cache;
    const auto now = clock::now();
    auto it = cache.find(p);
    if (it != cache.end())
    {
        const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second.second).count();
        if (age < (it->second.first ? 60000 : 5000)) return it->second.first;
    }
    std::error_code ec;
    const bool ex = std::filesystem::exists(p, ec) && !ec;
    cache[p] = { ex, now };
    return ex;
}

inline bool SZKFileExists(const std::filesystem::path& p) { return SZKFileExists(p.string()); }
inline bool SZKFileExists(const char* p) { return SZKFileExists(std::string(p)); }

// Limita tentativas repetidas (ex.: recriar widget quando falta PNG). true = pode tentar agora.
inline bool SZKThrottle(unsigned long long& lastMs, unsigned long long intervalMs)
{
    using clock = std::chrono::steady_clock;
    const auto now = (unsigned long long)std::chrono::duration_cast<std::chrono::milliseconds>(clock::now().time_since_epoch()).count();
    if (lastMs != 0 && now - lastMs < intervalMs) return false;
    lastMs = now;
    return true;
}
