// json_check.h
// A small strict JSON checker, used only by the tests: "is this text valid JSON?"
// Our server writes JSON by hand, so we check its output with a second, independent piece of code.

#pragma once

#include <cctype>
#include <cstddef>
#include <string>

class JsonChecker {
public:
    explicit JsonChecker(const std::string& text) : text_(text) {}

    bool valid() {
        position_ = 0;
        skipSpace();
        if (!value()) {
            return false;
        }
        skipSpace();
        return position_ == text_.size();   // nothing left over after the value
    }

private:
    bool value() {
        if (position_ >= text_.size()) return false;
        const char c = text_[position_];
        if (c == '{') return object();
        if (c == '[') return array();
        if (c == '"') return string();
        if (c == 't') return word("true");
        if (c == 'f') return word("false");
        if (c == 'n') return word("null");
        return number();
    }

    bool object() {
        ++position_;
        skipSpace();
        if (peek() == '}') { ++position_; return true; }
        while (true) {
            skipSpace();
            if (!string()) return false;
            skipSpace();
            if (peek() != ':') return false;
            ++position_;
            skipSpace();
            if (!value()) return false;
            skipSpace();
            if (peek() == ',') { ++position_; continue; }
            if (peek() == '}') { ++position_; return true; }
            return false;
        }
    }

    bool array() {
        ++position_;
        skipSpace();
        if (peek() == ']') { ++position_; return true; }
        while (true) {
            skipSpace();
            if (!value()) return false;
            skipSpace();
            if (peek() == ',') { ++position_; continue; }
            if (peek() == ']') { ++position_; return true; }
            return false;
        }
    }

    bool string() {
        if (peek() != '"') return false;
        ++position_;
        while (position_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[position_]);
            if (c == '"') { ++position_; return true; }
            if (c < 0x20) return false;                       // raw line breaks etc. are not allowed
            if (c == '\\') {
                ++position_;
                const char escape = peek();
                if (escape == 'u') {
                    for (int i = 0; i < 4; ++i) {
                        ++position_;
                        if (!std::isxdigit(static_cast<unsigned char>(peek()))) return false;
                    }
                } else if (std::string("\"\\/bfnrt").find(escape) == std::string::npos || escape == '\0') {
                    return false;
                }
            }
            ++position_;
        }
        return false;                                          // the string never ended
    }

    bool number() {
        const std::size_t start = position_;
        if (peek() == '-') ++position_;
        if (!digits()) return false;
        if (peek() == '.') { ++position_; if (!digits()) return false; }
        if (peek() == 'e' || peek() == 'E') {
            ++position_;
            if (peek() == '+' || peek() == '-') ++position_;
            if (!digits()) return false;
        }
        return position_ > start;
    }

    bool digits() {
        const std::size_t start = position_;
        while (std::isdigit(static_cast<unsigned char>(peek()))) ++position_;
        return position_ > start;
    }

    bool word(const char* expected) {
        const std::string wanted(expected);
        if (text_.compare(position_, wanted.size(), wanted) != 0) return false;
        position_ += wanted.size();
        return true;
    }

    char peek() const { return position_ < text_.size() ? text_[position_] : '\0'; }
    void skipSpace() {
        while (position_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[position_]))) ++position_;
    }

    const std::string& text_;
    std::size_t position_ = 0;
};

inline bool isValidJson(const std::string& text) { return JsonChecker(text).valid(); }
