#pragma once
#include <cstdlib>
#include <string>

inline std::string env(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}
