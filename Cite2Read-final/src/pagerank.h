// pagerank.h
// PageRank: a fair "how important is this paper" score, using the citation graph.
//
// THE IDEA
//   A paper is important if IMPORTANT papers cite it. (Not just if many papers cite it.)
//   Picture a reader who starts on a random paper and keeps doing one of two things:
//     - with probability 0.85 (the "damping factor"), follows one of the paper's references
//       at random, so they move to an older paper it cites;
//     - with probability 0.15, gets bored and jumps to any paper in the collection at random.
//   After a long walk, the papers where the reader spends the most time are the important ones.
//   The score of a paper is the share of time the reader spends on it. All scores add up to 1.
//
//   So a paper passes on its importance to the papers it cites, split equally between them:
//   a paper with 4 references gives each of them a quarter of its score.
//
// WHY WE ITERATE
//   Each paper's score depends on the scores of the papers that cite it, which depend on
//   others, and so on, so there is no direct formula. Instead we start with equal scores
//   for everybody and repeat one round: "recompute every score from the old scores".
//   Each round the scores move less. We stop when the total change is tiny (converged).
//
// WHY THE DAMPING FACTOR
//   Without the jump, a paper that cites nothing (a "dead end") would trap the reader, and
//   papers inside a loop would keep all the importance for themselves. The 0.15 jump
//   (and sending dead-end papers' score to everybody) keeps scores fair and makes the rounds
//   always settle down.
//
// WHY IT BEATS THE cited_by NUMBER
//   One wrong record has 169,635 citations in the data, and a number from outside the
//   collection can be anything. PageRank only uses the arrows we really have, so a paper
//   cannot become important by having a big made-up number.
//
// SPEED (n = papers, m = arrows, k = rounds)
//   O(k * (n + m)). On our data k is about 110 rounds with the tolerance we use (about 10 ms in total).

#pragma once

#include <vector>

#include "citation_graph.h"

struct PageRankResult {
    std::vector<double> score;   // score[p] for the paper at position p; all scores add up to 1
    int rounds = 0;              // how many rounds were needed
    double lastChange = 0.0;     // total change in the last round
    bool converged = false;      // false only if maxRounds ran out first
};

PageRankResult computePageRank(const CitationGraph& graph, double damping = 0.85, double tolerance = 1e-10,
                               int maxRounds = 200);
