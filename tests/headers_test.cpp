#include <gtest/gtest.h>

#include "headers.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using Header = std::pair<std::string, std::string>;

std::vector<Header> collectHeaders(std::string_view text) {
    std::vector<Header> headers;

    iterHeaders(text, [&headers](std::string_view name, std::string_view value) { headers.emplace_back(name, value); });

    return headers;
}

} // namespace

TEST(iterHeaders, Empty) {
    EXPECT_TRUE(collectHeaders("").empty());
}

TEST(iterHeaders, SkipRequestLine) {
    const auto headers = collectHeaders("GET http://example.com/index.html HTTP/1.1\r\n"
                                        "Host: example.com\r\n"
                                        "\r\n");

    ASSERT_EQ(headers.size(), 1u);
    EXPECT_EQ(headers[0], Header("Host", "example.com"));
}

TEST(iterHeaders, SingleHeader) {
    const auto headers = collectHeaders("HTTP/1.1 200 OK\r\n"
                                        "Content-Length: 4096\r\n"
                                        "\r\n");

    ASSERT_EQ(headers.size(), 1u);
    EXPECT_EQ(headers[0], Header("Content-Length", "4096"));
}

TEST(iterHeaders, MultipleHeaders) {
    const auto headers = collectHeaders("HTTP/1.1 200 OK\r\n"
                                        "Content-Type: text/html\r\n"
                                        "Content-Length: 4096\r\n"
                                        "Connection: close\r\n"
                                        "\r\n");

    ASSERT_EQ(headers.size(), 3u);
    EXPECT_EQ(headers[0], Header("Content-Type", "text/html"));
    EXPECT_EQ(headers[1], Header("Content-Length", "4096"));
    EXPECT_EQ(headers[2], Header("Connection", "close"));
}

TEST(iterHeaders, MultipleSameHeaders) {
    const auto headers = collectHeaders("HTTP/1.1 200 OK\r\n"
                                        "Set-Cookie: a=1\r\n"
                                        "Set-Cookie: b=2\r\n"
                                        "\r\n");

    ASSERT_EQ(headers.size(), 2u);
    EXPECT_EQ(headers[0], Header("Set-Cookie", "a=1"));
    EXPECT_EQ(headers[1], Header("Set-Cookie", "b=2"));
}

TEST(iterHeaders, TrimSpacesAroundNameAndValue) {
    const auto headers = collectHeaders("HTTP/1.1 200 OK\r\n"
                                        "Content-Length :   42  \r\n"
                                        "\r\n");

    ASSERT_EQ(headers.size(), 1u);
    EXPECT_EQ(headers[0], Header("Content-Length", "42"));
}

TEST(iterHeaders, StopOnEmptyLineBeforeBody) {
    const auto headers = collectHeaders("HTTP/1.1 200 OK\r\n"
                                        "Content-Length: 5\r\n"
                                        "\r\n"
                                        "Body-Text: must not be parsed\r\n");

    ASSERT_EQ(headers.size(), 1u);
    EXPECT_EQ(headers[0], Header("Content-Length", "5"));
}

TEST(findHostPort, Simple) {
    EXPECT_EQ(findHostPort("GET http://example.com/ HTTP/1.1\r\n"
                           "Host: example.com\r\n"
                           "\r\n"),
              Header("example.com", "80"));
}

TEST(findHostPort, WithPort) {
    EXPECT_EQ(findHostPort("GET http://127.0.0.1:8000/ HTTP/1.1\r\n"
                           "Host: 127.0.0.1:8000\r\n"
                           "\r\n"),
              Header("127.0.0.1", "8000"));
}

TEST(findHostPort, HeaderNameIsCaseInsensitive) {
    EXPECT_EQ(findHostPort("GET http://example.com/ HTTP/1.1\r\n"
                           "host: example.com\r\n"
                           "\r\n"),
              Header("example.com", "80"));
}

TEST(findHostPort, NoHost) {
    EXPECT_EQ(findHostPort("GET http://example.com/ HTTP/1.1\r\n"
                           "User-Agent: wget\r\n"
                           "\r\n"),
              Header("", ""));
}

TEST(findContentLength, Simple) {
    EXPECT_EQ(findContentLength("HTTP/1.1 200 OK\r\n"
                                "Content-Length: 4096\r\n"
                                "\r\n"),
              std::optional<size_t>(4096));
}

TEST(findContentLength, ZeroLengthBody) {
    EXPECT_EQ(findContentLength("HTTP/1.1 204 No Content\r\n"
                                "Content-Length: 0\r\n"
                                "\r\n"),
              std::optional<size_t>(0));
}

TEST(findContentLength, HeaderNameIsCaseInsensitive) {
    EXPECT_EQ(findContentLength("HTTP/1.1 200 OK\r\n"
                                "content-length: 12\r\n"
                                "\r\n"),
              std::optional<size_t>(12));
}

TEST(findContentLength, NoContentLength) {
    EXPECT_EQ(findContentLength("HTTP/1.1 200 OK\r\n"
                                "Content-Type: text/html\r\n"
                                "\r\n"),
              std::nullopt);
}

TEST(findContentLength, InvalidContentLength) {
    EXPECT_EQ(findContentLength("HTTP/1.1 200 OK\r\n"
                                "Content-Length: abc\r\n"
                                "\r\n"),
              std::nullopt);
}
