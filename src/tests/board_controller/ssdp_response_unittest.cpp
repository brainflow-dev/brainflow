#include <gtest/gtest.h>

#include "ssdp_response.h"

TEST (SsdpResponseTest, ReadsOnlyReceivedBytes)
{
    const std::string expected = "HTTP/1.1 200 OK\r\n";
    const std::string buffer = expected + "unused";
    EXPECT_EQ (ssdp_response_text (buffer.data (), expected.size ()), expected);
}

TEST (SsdpResponseTest, ReadsFullBufferWithoutTerminator)
{
    const char buffer[] = {'E', 'X', 'T', ':', '\r', '\n'};
    EXPECT_EQ (ssdp_response_text (buffer, sizeof (buffer)), "EXT:\r\n");
}

TEST (SsdpResponseTest, StopsAtFirstNulInPaddedReply)
{
    const char buffer[] = "HTTP/1.1 200 OK\r\n\0padding";
    EXPECT_EQ (ssdp_response_text (buffer, sizeof (buffer)), "HTTP/1.1 200 OK\r\n");
}
