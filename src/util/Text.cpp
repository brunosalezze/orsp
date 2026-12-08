#include "util/Text.h"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <format>

namespace util {

namespace {
bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
}  // namespace

std::string_view trim(std::string_view text) {
    while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
    return text;
}

std::vector<std::string> split(std::string_view text, char separator, bool skipEmpty) {
    std::vector<std::string> fields;
    std::size_t begin = 0;
    while (begin <= text.size()) {
        std::size_t end = text.find(separator, begin);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view field = trim(text.substr(begin, end - begin));
        if (!field.empty() || !skipEmpty) fields.emplace_back(field);
        begin = end + 1;
    }
    return fields;
}

int parseInt(std::string_view text, std::string_view context) {
    const std::string_view value = trim(text);
    int result = 0;
    const char* last = value.data() + value.size();
    const auto [ptr, ec] = std::from_chars(value.data(), last, result);
    if (value.empty() || ec != std::errc{} || ptr != last) {
        throw ParseError(std::format("{}: expected an integer but found '{}'", context, value));
    }
    return result;
}

double parseDouble(std::string_view text, std::string_view context) {
    // std::strtod instead of std::from_chars<double>: the latter is missing in older libc++.
    const std::string value(trim(text));
    char* end = nullptr;
    const double result = std::strtod(value.c_str(), &end);
    if (value.empty() || end != value.c_str() + value.size()) {
        throw ParseError(std::format("{}: expected a number but found '{}'", context, value));
    }
    return result;
}

std::string toLower(std::string_view text) {
    std::string result(text);
    for (char& c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

TokenReader::TokenReader(std::istream& input, std::string source)
    : input_(input), source_(std::move(source)) {}

bool TokenReader::fillLine() {
    while (true) {
        while (position_ < line_.size() && isSpace(line_[position_])) ++position_;
        if (position_ < line_.size()) return true;
        if (!std::getline(input_, line_)) return false;
        position_ = 0;
        ++lineNumber_;
    }
}

std::string TokenReader::next(std::string_view what) {
    if (!fillLine()) {
        throw ParseError(std::format("{}: unexpected end of file while reading {}", source_, what));
    }
    const std::size_t begin = position_;
    while (position_ < line_.size() && !isSpace(line_[position_])) ++position_;
    return line_.substr(begin, position_ - begin);
}

int TokenReader::nextInt(std::string_view what) {
    const std::string token = next(what);
    return parseInt(token, std::format("{} ({})", where(), what));
}

bool TokenReader::atEnd() { return !fillLine(); }

std::string TokenReader::where() const { return std::format("{}:{}", source_, lineNumber_); }

}  // namespace util
