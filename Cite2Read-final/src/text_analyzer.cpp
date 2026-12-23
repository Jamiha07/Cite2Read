// text_analyzer.cpp

#include "text_analyzer.h"

#include <cstddef>
#include <utility>

#include "hash_table.h"

namespace {

HashTable<char> makeStopWords() {
    static const char* const words[] = {
        "a", "about", "above", "after", "again", "against", "all", "also", "am", "an", "and",
        "any", "are", "as", "at", "be", "because", "been", "before", "being", "below",
        "between", "both", "but", "by", "can", "could", "did", "do", "does", "doing", "down",
        "during", "each", "few", "for", "from", "further", "had", "has", "have", "having",
        "he", "her", "here", "hers", "him", "his", "how", "i", "if", "in", "into", "is", "it",
        "its", "itself", "just", "may", "me", "more", "most", "my", "no", "nor", "not", "of",
        "off", "on", "once", "only", "or", "other", "our", "out", "over", "own", "same", "she",
        "should", "so", "some", "such", "than", "that", "the", "their", "them", "then", "there",
        "these", "they", "this", "those", "through", "to", "too", "under", "until", "up", "us",
        "very", "was", "we", "were", "what", "when", "where", "which", "while", "who", "whom",
        "why", "will", "with", "would", "you", "your"};
    HashTable<char> table;
    for (const char* word : words) {
        table.insert(word, 1);
    }
    return table;
}

bool isStopWord(const std::string& word) {
    static const HashTable<char> stopWords = makeStopWords();  // built once, on first use
    return stopWords.contains(word);
}

// Letters and digits, plus any byte >= 128 so that UTF-8 words (Turkish, Chinese, ...)
// stay in one piece instead of being cut into garbage.
bool isWordByte(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c >= 128;
}

char lowerAscii(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c);
}

bool endsWith(const std::string& word, const char* suffix) {
    std::size_t length = 0;
    while (suffix[length] != '\0') {
        ++length;
    }
    return word.size() >= length && word.compare(word.size() - length, length, suffix) == 0;
}

// Light plural folding. It is not perfect ("classes" and "class" stay different),
// and that is accepted: a simple rule we can explain beats a long rule list.
std::string foldPlural(std::string word) {
    if (word.size() > 4 && endsWith(word, "ies")) {
        word.erase(word.size() - 3);
        word += 'y';                                    // studies -> study
    } else if (word.size() > 3 && endsWith(word, "s") && !endsWith(word, "ss") &&
               !endsWith(word, "us") && !endsWith(word, "is")) {
        word.pop_back();                                // tumors -> tumor
    }
    return word;                                        // analysis, virus, class: unchanged
}

}  // namespace

std::vector<std::string> analyze(const std::string& text) {
    std::vector<std::string> terms;
    std::string word;

    // Called whenever a word ends (and once more at the end of the text).
    const auto finishWord = [&]() {
        if (word.size() >= 2 && !isStopWord(word)) {
            terms.push_back(foldPlural(std::move(word)));
        }
        word.clear();
    };

    for (const unsigned char c : text) {
        if (isWordByte(c)) {
            word.push_back(lowerAscii(c));
        } else {
            finishWord();
        }
    }
    finishWord();
    return terms;
}
