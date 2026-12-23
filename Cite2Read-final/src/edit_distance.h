// edit_distance.h
// Edit distance: how many small changes turn one word into another?
//
// Allowed changes, each costing 1:
//   - insert a letter       (satelite  -> satellite : one letter added)
//   - delete a letter       (tummor    -> tumor)
//   - replace a letter      (tumar     -> tumor)
//   - swap two neighbours   (teh       -> the)   (people often swap neighbouring keys)
//
// DYNAMIC PROGRAMMING: HOW THE TABLE WORKS
//   Draw a table. Rows are the letters of word A (plus a start row), columns are the letters of word B
//   (plus a start column). The cell (i, j) answers one small question:
//        "how many changes turn the FIRST i letters of A into the FIRST j letters of B?"
//   The first row and column are easy: turning i letters into nothing costs i deletes.
//   Every other cell is built from three neighbours that are already filled in:
//        from the cell above     + 1   (delete a letter of A)
//        from the cell on the left + 1 (insert a letter of B)
//        from the cell diagonal  + 0 if the two letters are equal, else + 1 (keep or replace)
//   (and + 1 from two cells back diagonally, if the last two letters are swapped).
//   Take the smallest of these. The bottom-right cell is the answer.
//   We never need more than 3 rows at once, so we keep only those (this is "rolling rows").
//
// We compare LETTERS, not bytes, so one Turkish letter (2 bytes in UTF-8) counts as one change.
//
// SPEED: O(length of A * length of B). Words are short, so this is tiny.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

// Turns UTF-8 text into its letters (code points), so that "ş" is one letter, not two bytes.
inline std::vector<std::uint32_t> toLetters(const std::string& text) {
    std::vector<std::uint32_t> letters;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char first = static_cast<unsigned char>(text[i]);
        std::size_t length = 1;
        std::uint32_t code = first;
        if (first >= 0xF0) { length = 4; code = first & 0x07U; }
        else if (first >= 0xE0) { length = 3; code = first & 0x0FU; }
        else if (first >= 0xC0) { length = 2; code = first & 0x1FU; }
        if (i + length > text.size()) {   // broken text: treat the rest as single bytes
            length = 1;
            code = first;
        }
        for (std::size_t k = 1; k < length; ++k) {
            code = (code << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3FU);
        }
        letters.push_back(code);
        i += length;
    }
    return letters;
}

// The distance between a and b, but only if it is at most `maxDistance`.
// If it is bigger, returns maxDistance + 1 (we do not care HOW far, and we stop early).
inline int editDistance(const std::string& textA, const std::string& textB, int maxDistance) {
    const std::vector<std::uint32_t> a = toLetters(textA);
    const std::vector<std::uint32_t> b = toLetters(textB);
    const int lengthA = static_cast<int>(a.size());
    const int lengthB = static_cast<int>(b.size());
    if (std::abs(lengthA - lengthB) > maxDistance) {
        return maxDistance + 1;           // too different in length: cannot be close
    }

    // Three rows: two rows back, the previous row, and the row we are filling in.
    std::vector<int> twoBack(static_cast<std::size_t>(lengthB) + 1, 0);
    std::vector<int> previous(static_cast<std::size_t>(lengthB) + 1, 0);
    std::vector<int> current(static_cast<std::size_t>(lengthB) + 1, 0);
    for (int j = 0; j <= lengthB; ++j) {
        previous[static_cast<std::size_t>(j)] = j;           // turning "" into j letters: j inserts
    }

    for (int i = 1; i <= lengthA; ++i) {
        current[0] = i;                                      // turning i letters into "": i deletes
        int rowBest = current[0];
        for (int j = 1; j <= lengthB; ++j) {
            const std::size_t jj = static_cast<std::size_t>(j);
            const int same = (a[static_cast<std::size_t>(i) - 1] == b[jj - 1]) ? 0 : 1;
            int best = std::min({previous[jj] + 1,            // delete
                                 current[jj - 1] + 1,         // insert
                                 previous[jj - 1] + same});   // keep or replace
            if (i > 1 && j > 1 && a[static_cast<std::size_t>(i) - 1] == b[jj - 2] &&
                a[static_cast<std::size_t>(i) - 2] == b[jj - 1]) {
                best = std::min(best, twoBack[jj - 2] + 1);   // swap two neighbours
            }
            current[jj] = best;
            rowBest = std::min(rowBest, best);
        }
        if (rowBest > maxDistance) {
            return maxDistance + 1;       // every cell in this row is already too far: stop early
        }
        twoBack.swap(previous);
        previous.swap(current);
    }
    return std::min(previous[static_cast<std::size_t>(lengthB)], maxDistance + 1);
}
