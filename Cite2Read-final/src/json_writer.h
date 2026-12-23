// json_writer.h
// A tiny helper that writes JSON text, the format our web page reads.
//
// Example:
//   JsonWriter json;
//   json.beginObject();
//   json.key("title").value("Deep \"learning\"");
//   json.key("years").beginArray().value(2019).value(2020).endArray();
//   json.endObject();
//   json.str()   ->   {"title":"Deep \"learning\"","years":[2019,2020]}
//
// It handles the commas for you and escapes special characters in text (quotes, backslashes,
// line breaks). Without escaping, one paper title with a quote in it would break the whole answer.
// Non-English letters are written as they are: the server sends UTF-8.

#pragma once

#include <cstddef>
#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

class JsonWriter {
public:
    JsonWriter& beginObject() { return open('{'); }
    JsonWriter& endObject() { return close('}'); }
    JsonWriter& beginArray() { return open('['); }
    JsonWriter& endArray() { return close(']'); }

    // Inside an object: writes the name. The next call must write its value.
    JsonWriter& key(const std::string& name) {
        if (!hasItems_.empty()) {
            if (hasItems_.back()) {
                out_ += ',';
            }
            hasItems_.back() = true;
        }
        writeString(name);
        out_ += ':';
        afterKey_ = true;
        return *this;
    }

    JsonWriter& value(const std::string& text) {
        beforeValue();
        writeString(text);
        return *this;
    }

    JsonWriter& value(const char* text) { return value(std::string(text)); }

    JsonWriter& value(bool flag) {
        beforeValue();
        out_ += flag ? "true" : "false";
        return *this;
    }

    // Whole numbers of any size: int, size_t, long long, ...
    template <typename Integer,
              typename std::enable_if<std::is_integral<Integer>::value && !std::is_same<Integer, bool>::value,
                                      int>::type = 0>
    JsonWriter& value(Integer number) {
        beforeValue();
        out_ += std::to_string(number);
        return *this;
    }

    JsonWriter& value(double number) {
        beforeValue();
        char buffer[48];
        std::snprintf(buffer, sizeof buffer, "%.4f", number);
        out_ += buffer;
        return *this;
    }

    const std::string& str() const { return out_; }

private:
    JsonWriter& open(char bracket) {
        beforeValue();
        out_ += bracket;
        hasItems_.push_back(false);
        return *this;
    }

    JsonWriter& close(char bracket) {
        hasItems_.pop_back();
        out_ += bracket;
        return *this;
    }

    // Puts a comma before a value if it is not the first one in its array.
    // (After key() the comma was already written, so nothing to do.)
    void beforeValue() {
        if (afterKey_) {
            afterKey_ = false;
            return;
        }
        if (!hasItems_.empty()) {
            if (hasItems_.back()) {
                out_ += ',';
            }
            hasItems_.back() = true;
        }
    }

    void writeString(const std::string& text) {
        out_ += '"';
        for (const unsigned char c : text) {
            switch (c) {
                case '"': out_ += "\\\""; break;
                case '\\': out_ += "\\\\"; break;
                case '\n': out_ += "\\n"; break;
                case '\r': out_ += "\\r"; break;
                case '\t': out_ += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buffer[8];
                        std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(c));
                        out_ += buffer;
                    } else {
                        out_ += static_cast<char>(c);   // includes UTF-8 bytes >= 0x80, kept as they are
                    }
            }
        }
        out_ += '"';
    }

    std::string out_;
    std::vector<bool> hasItems_;   // one entry per open { or [ : has it got an item yet?
    bool afterKey_ = false;
};
