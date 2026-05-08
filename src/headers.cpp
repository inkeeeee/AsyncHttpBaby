#include "headers.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <ranges>
#include <string_view>

using namespace std::string_view_literals;

namespace {

std::string_view trim(std::string_view value) {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
        value.remove_prefix(1);
    }

    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r')) {
        value.remove_suffix(1);
    }

    return value;
}

template <typename Range> std::string_view toStringView(Range &&range) {
    auto first = std::ranges::begin(range);
    auto last = std::ranges::end(range);

    if (first == last) {
        return {};
    }

    return {std::to_address(first), static_cast<size_t>(std::ranges::distance(first, last))};
}

bool equalsIgnoreCase(std::string_view lhs, std::string_view rhs) {
    return lhs.size() == rhs.size() && std::ranges::equal(lhs, rhs, [](char left, char right) {
               return std::tolower(static_cast<unsigned char>(left)) == std::tolower(static_cast<unsigned char>(right));
           });
}

} // namespace

void iterHeaders(std::string_view req, Callback &&callback) {
    bool is_first_line = true;

    for (auto line_range : req | std::views::split("\r\n"sv)) {
        const std::string_view line = toStringView(line_range);

        if (is_first_line) {
            is_first_line = false;
            continue;
        }

        if (line.empty()) {
            break;
        }

        const size_t colon_pos = line.find(':');
        if (colon_pos == std::string_view::npos) {
            continue;
        }

        const std::string_view name = trim(line.substr(0, colon_pos));
        const std::string_view value = trim(line.substr(colon_pos + 1));

        if (!name.empty()) {
            callback(name, value);
        }
    }
}

std::pair<std::string, std::string> findHostPort(std::string_view req) {
    std::pair<std::string, std::string> result;

    iterHeaders(req, [&result](std::string_view name, std::string_view value) {
        if (!equalsIgnoreCase(name, "Host"sv)) {
            return;
        }

        const size_t colon_pos = value.rfind(':');
        if (colon_pos == std::string_view::npos) {
            result = {std::string(value), "80"};
            return;
        }

        result = {
            std::string(trim(value.substr(0, colon_pos))),
            std::string(trim(value.substr(colon_pos + 1))),
        };
    });

    return result;
}

std::optional<size_t> findContentLength(std::string_view rsp) {
    std::optional<size_t> result;

    iterHeaders(rsp, [&result](std::string_view name, std::string_view value) {
        if (!equalsIgnoreCase(name, "Content-Length"sv)) {
            return;
        }

        size_t length = 0;
        const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), length);

        if (ec == std::errc{} && ptr == value.data() + value.size()) {
            result = length;
        }
    });

    return result;
}
