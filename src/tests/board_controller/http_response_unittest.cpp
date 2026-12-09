#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#define HTTP_IMPLEMENTATION
#include "http.h"


class HttpResponseTest : public testing::Test
{
protected:
    http_internal_t request {};
    std::vector<char> buffer;

    http_status_t parse (const std::string &response)
    {
        buffer.assign (response.begin (), response.end ());
        buffer.push_back ('x'); // recv reserves a byte but does not supply a terminator.
        request.data = buffer.data ();
        request.data_size = response.size ();
        return http_internal_parse_response (&request);
    }
};

TEST_F (HttpResponseTest, PreservesReasonHeadersAndBinaryBody)
{
    const std::string body ("a\0b", 3);
    ASSERT_EQ (parse ("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n\r\n" + body),
        HTTP_STATUS_COMPLETED);
    EXPECT_EQ (request.http.status_code, 200);
    EXPECT_STREQ (request.reason_phrase, "OK");
    EXPECT_STREQ (request.content_type, "application/octet-stream");
    ASSERT_EQ (request.http.response_size, body.size ());
    const char *data = (const char *)request.http.response_data;
    EXPECT_EQ (std::string (data, request.http.response_size), body);
    EXPECT_EQ (data[body.size ()], '\0');
}

TEST_F (HttpResponseTest, AcceptsEmptyReasonAndBody)
{
    ASSERT_EQ (parse ("HTTP/1.0 204 \r\n\r\n"), HTTP_STATUS_COMPLETED);
    EXPECT_EQ (request.http.status_code, 204);
    EXPECT_STREQ (request.reason_phrase, "");
    EXPECT_EQ (request.http.response_size, 0u);
}

TEST_F (HttpResponseTest, PreservesErrorResponseDetails)
{
    ASSERT_EQ (parse ("HTTP/1.1 404 Not Found\r\n\r\n"), HTTP_STATUS_FAILED);
    EXPECT_EQ (request.http.status_code, 404);
    EXPECT_STREQ (request.reason_phrase, "Not Found");
}

TEST_F (HttpResponseTest, RequiresThreeDigitsInTheStatusLine)
{
    for (const char *code : {"", "20", "2000", "2a0", "20a", "+20", "000", "600"})
    {
        SCOPED_TRACE (code);
        EXPECT_EQ (parse (std::string ("HTTP/1.1 ") + code + " OK\r\n\r\n"), HTTP_STATUS_FAILED);
        EXPECT_EQ (request.http.status_code, 0);
    }
}

TEST_F (HttpResponseTest, RejectsTruncatedOrMissingStatusLine)
{
    for (const char *response : {"", "HTTP/1.1 200 OK\r\n", "HTTP/1.1 200\r\nA: B\r\n\r\n",
             "HTTP/1.1\r\nX: 200 OK\r\n\r\n", "HTTP/1.1\nX: 200 OK\r\n\r\n"})
    {
        SCOPED_TRACE (response);
        EXPECT_EQ (parse (response), HTTP_STATUS_FAILED);
        EXPECT_EQ (request.http.status_code, 0);
    }
}
