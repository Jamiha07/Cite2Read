// text_analyzer.h
// Turns a piece of text into a list of search terms.
//
// IMPORTANT RULE: the SAME function is used for paper text (when building the index)
// and for what the user types (when searching). If the two sides cleaned words in
// different ways, "Tumors" in a query would never find "tumors" in a paper.

#pragma once

#include <string>
#include <vector>

// Steps:
//   1. Split into words. Letters, digits and non-English (UTF-8) characters make a word;
//      everything else (space, comma, hyphen, ...) ends it.
//   2. Lowercase English letters.
//   3. Drop words shorter than 2 characters, and "stop words" like "the", "of", "and"
//      (they appear in almost every paper, so they help nothing and make the index bigger).
//   4. Fold simple plurals: "tumors" -> "tumor", "studies" -> "study".
//      The result does not have to be a real word, it only has to be the SAME every time.
//
// Example: "Deep Learning for Tumor Detection" -> deep, learning, tumor, detection
std::vector<std::string> analyze(const std::string& text);
