#include "resp.h"

#include <sstream>

namespace resp {

std::string simple_string(const std::string& s) {
    return "+" + s + "\r\n";
}

std::string error(const std::string& msg) {
    return "-" + msg + "\r\n";
}

std::string integer(long long n) {
    return ":" + std::to_string(n) + "\r\n";
}

std::string bulk_string(const std::string& s) {
    return "$" + std::to_string(s.size()) + "\r\n" + s + "\r\n";
}

std::string null_bulk() {
    return "$-1\r\n";
}

bool parse_number(const std::string& text, long long& out) {
    if (text.empty() || text.size() > 18) {
        return false;
    }
    out = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        out *= 10;
        out += (c - '0');
    }
    return true;
}

namespace {

const long long kMaxArgs = 1024 * 1024;
const long long kMaxBulkLength = 512LL * 1024 * 1024;

ParseResult parse_error(const std::string& msg) {
    ParseResult result;
    result.status = ParseStatus::Error;
    result.error = msg;
    return result;
}

ParseResult parse_inline(const std::string& buf) {
    ParseResult result;
    size_t end = buf.find("\r\n");
    if (end == std::string::npos) {
        return result;
    }

    std::istringstream words(buf.substr(0, end));
    for (std::string w; words >> w;) {
        result.args.push_back(w);
    }
    result.status = ParseStatus::Ok;
    result.consumed = end + 2;
    return result;
}

}  // namespace

ParseResult parse_command(const std::string& buf) {
    if (buf.empty()) {
        return ParseResult{};
    }
    if (buf[0] != '*') {
        return parse_inline(buf);
    }

    size_t end = buf.find("\r\n", 1);
    if (end == std::string::npos) {
        return ParseResult{};
    }
    long long count = 0;
    if (!parse_number(buf.substr(1, end - 1), count) || count > kMaxArgs) {
        return parse_error("Protocol error: invalid multibulk length");
    }

    ParseResult result;
    size_t pos = end + 2;

    for (long long i = 0; i < count; i++) {
        if (pos >= buf.size()) {
            return ParseResult{};
        }
        if (buf[pos] != '$') {
            return parse_error("Protocol error: expected '$'");
        }

        end = buf.find("\r\n", pos + 1);
        if (end == std::string::npos) {
            return ParseResult{};
        }
        long long length = 0;
        if (!parse_number(buf.substr(pos + 1, end - pos - 1), length) || length > kMaxBulkLength) {
            return parse_error("Protocol error: invalid bulk length");
        }
        pos = end + 2;

        size_t len = static_cast<size_t>(length);
        if (pos + len + 2 > buf.size()) {
            return ParseResult{};
        }
        if (buf[pos + len] != '\r' || buf[pos + len + 1] != '\n') {
            return parse_error("Protocol error: expected CRLF after bulk string");
        }
        result.args.push_back(buf.substr(pos, len));
        pos += len + 2;
    }

    result.status = ParseStatus::Ok;
    result.consumed = pos;
    return result;
}

}  // namespace resp
