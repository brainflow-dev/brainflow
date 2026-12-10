#pragma once

#include <algorithm>
#include <cstddef>
#include <exception>
#include <string>
#include <vector>

#include "emotibit_defines.h"

namespace emotibit
{
    constexpr int max_datapoints_in_package = 1024;

    inline std::vector<std::string> split_string (const std::string &input, char delimiter)
    {
        std::vector<std::string> result;
        std::size_t start = 0;
        while (true)
        {
            auto end = input.find (delimiter, start);
            // Ignore empty lines between packets, but keep empty CSV fields in their positions.
            if (delimiter == PAYLOAD_DELIMITER || (start < input.size () && end != start))
            {
                result.emplace_back (input, start, end - start);
            }
            if (end == std::string::npos)
            {
                return result;
            }
            start = end + 1;
        }
    }

    inline bool parse_header (
        const std::vector<std::string> &fields, int &package_num, int &data_len)
    {
        if (fields.size () < HEADER_LENGTH || fields[3].empty ())
        {
            return false;
        }
        try
        {
            package_num = std::stoi (fields[1]);
            std::size_t consumed = 0;
            data_len = std::stoi (fields[2], &consumed);
            return consumed == fields[2].size () && data_len >= 0 &&
                static_cast<std::size_t> (data_len) <= fields.size () - HEADER_LENGTH;
        }
        catch (const std::exception &)
        {
            return false;
        }
    }

    inline bool parse_data_header (
        const std::vector<std::string> &fields, int &package_num, int &data_len)
    {
        // Firmware discovery replies append metadata beyond the declared length. Only sensor
        // packets must exactly match the number of samples that will be written.
        return parse_header (fields, package_num, data_len) &&
            data_len <= max_datapoints_in_package &&
            static_cast<std::size_t> (data_len) == fields.size () - HEADER_LENGTH &&
            std::find (fields.begin (), fields.end (), "") == fields.end ();
    }
}
