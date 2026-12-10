#include <gtest/gtest.h>

#include "emotibit_packet.h"

TEST (EmotibitPacket, AcceptsZeroAndFullCapacity)
{
    int number = -1;
    int length = -1;
    auto fields = emotibit::split_string ("0,42,0,EA,1,100", PAYLOAD_DELIMITER);
    ASSERT_TRUE (emotibit::parse_data_header (fields, number, length));
    EXPECT_EQ (number, 42);
    EXPECT_EQ (length, 0);

    fields[2] = std::to_string (emotibit::max_datapoints_in_package);
    fields.resize (HEADER_LENGTH + emotibit::max_datapoints_in_package, "1");
    ASSERT_TRUE (emotibit::parse_data_header (fields, number, length));
    EXPECT_EQ (length, emotibit::max_datapoints_in_package);

    fields.emplace_back ("1");
    fields[2] = std::to_string (emotibit::max_datapoints_in_package + 1);
    EXPECT_FALSE (emotibit::parse_data_header (fields, number, length));
}

TEST (EmotibitPacket, RequiresAnExactCountOfNonemptySamples)
{
    int number = 0;
    int length = 0;
    for (const char *packet : {"0,42,1,EA,1,100,3,4", "0,42,2,EA,1,100,3", "0,42,-1,EA,1,100",
             "0,42,1x,EA,1,100,3", "0,42,2,EA,1,100,3,", "0,42,3,EA,1,100,3,,4", "0,42"})
    {
        auto fields = emotibit::split_string (packet, PAYLOAD_DELIMITER);
        EXPECT_FALSE (emotibit::parse_data_header (fields, number, length)) << packet;
    }
}

TEST (EmotibitPacket, PreservesFirmwareDiscoveryMetadataAndPacketBoundaries)
{
    auto packets = emotibit::split_string (
        "0,7,0,HH,1,100,DP,1234,DI,board\n\n0,8,1,EA,1,100,2\n", PACKET_DELIMITER_CSV);
    ASSERT_EQ (packets.size (), 2u);
    int number = 0;
    int length = 0;
    auto hello = emotibit::split_string (packets[0], PAYLOAD_DELIMITER);
    ASSERT_TRUE (emotibit::parse_header (hello, number, length));
    EXPECT_EQ (length, 0);
    EXPECT_EQ (hello.at (9), "board");

    auto data = emotibit::split_string (packets[1], PAYLOAD_DELIMITER);
    EXPECT_TRUE (emotibit::parse_data_header (data, number, length));
    EXPECT_EQ (length, 1);
}

TEST (EmotibitPacket, DiscoveryRequiresANonnegativeCountBeforeReadingMetadata)
{
    int number = 0;
    int length = 0;
    auto fields = emotibit::split_string ("0,7,0,HH,1,100,DP,1234", PAYLOAD_DELIMITER);
    ASSERT_TRUE (emotibit::parse_header (fields, number, length));
    EXPECT_EQ (number, 7);
    EXPECT_EQ (length, 0);
    fields[2] = "-1";
    EXPECT_FALSE (emotibit::parse_header (fields, number, length));
}
