#pragma once
/**
 * @file Text.h
 * @brief Small text-parsing helpers used by the instance readers and the command line.
 *
 * The original readers used fixed-size `char` buffers with fscanf/strcat/sprintf (overflow-prone)
 * and ignored most read errors. These helpers work on std::string and report every problem
 * with the file name and line number.
 */

#include <istream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace util {

/// Error raised for malformed input files or arguments; what() describes where and why.
class ParseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// @return @p text without leading and trailing white space.
std::string_view trim(std::string_view text);

/**
 * @brief Splits a string at every occurrence of a separator.
 * @param text      Text to split.
 * @param separator Separator character.
 * @param skipEmpty When true, empty fields (e.g. after a trailing comma) are dropped.
 * @return The fields, trimmed of surrounding white space.
 */
std::vector<std::string> split(std::string_view text, char separator, bool skipEmpty = true);

/**
 * @brief Parses a whole string as a base-10 integer.
 * @param text    Text to parse (surrounding spaces allowed).
 * @param context Description used in the error message (e.g. "file.dat:12").
 * @throws ParseError if @p text is not exactly one integer.
 */
int parseInt(std::string_view text, std::string_view context);

/**
 * @brief Parses a whole string as a floating-point number.
 * @throws ParseError if @p text is not exactly one number.
 */
double parseDouble(std::string_view text, std::string_view context);

/// @return @p text converted to lower case (ASCII only).
std::string toLower(std::string_view text);

/**
 * @brief Reads white-space separated tokens from a stream and remembers line numbers.
 *
 * Used for the case-study format, where values may be split over lines arbitrarily.
 */
class TokenReader {
public:
    /**
     * @param input  Stream to read from (must outlive the reader).
     * @param source Name used in error messages, usually the file path.
     */
    TokenReader(std::istream& input, std::string source);

    /// @return The next token. @throws ParseError at end of input; @p what names the expected value.
    std::string next(std::string_view what);

    /// @return The next token parsed as an integer. @throws ParseError if missing or not an integer.
    int nextInt(std::string_view what);

    /// @return true if only white space remains.
    bool atEnd();

    /// @return "source:line" of the last token read, for error messages.
    [[nodiscard]] std::string where() const;

private:
    /// Skips white space, reading further lines when needed, up to the next token.
    /// @return false at the end of the input.
    bool fillLine();

    std::istream& input_;
    std::string source_;
    std::string line_;
    std::size_t position_ = 0;
    int lineNumber_ = 0;
};

}  // namespace util
