#pragma once

#include <algorithm>
#include <cstddef>
#include <string>

inline std::string ssdp_response_text (const char *data, std::size_t size)
{
    // Ignore any NUL padding within the received bytes.
    return std::string (data, std::find (data, data + size, '\0'));
}
