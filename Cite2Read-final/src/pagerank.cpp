// pagerank.cpp

#include "pagerank.h"

#include <cmath>
#include <cstddef>

PageRankResult computePageRank(const CitationGraph& graph, double damping, double tolerance, int maxRounds) {
    PageRankResult result;
    const std::size_t n = graph.paperCount();
    if (n == 0) {
        result.converged = true;
        return result;
    }
    const double count = static_cast<double>(n);
    std::vector<double> current(n, 1.0 / count);   // everybody starts equal
    std::vector<double> next(n, 0.0);

    for (int round = 1; round <= maxRounds; ++round) {
        // Papers that cite nothing have nowhere to pass their score to. We share it equally
        // among all papers, as if the reader jumped away from them.
        double deadEndScore = 0.0;
        for (std::size_t p = 0; p < n; ++p) {
            if (graph.cites(p).empty()) {
                deadEndScore += current[p];
            }
        }
        const double base = (1.0 - damping) / count + damping * deadEndScore / count;

        // "Pull" style: a paper's new score is the base plus a share from each paper that cites it.
        for (std::size_t v = 0; v < n; ++v) {
            double fromCiters = 0.0;
            for (const std::uint32_t citer : graph.citedBy(v)) {
                fromCiters += current[citer] / static_cast<double>(graph.cites(citer).size());
            }
            next[v] = base + damping * fromCiters;
        }

        double change = 0.0;
        for (std::size_t p = 0; p < n; ++p) {
            change += std::fabs(next[p] - current[p]);
        }
        current.swap(next);
        result.rounds = round;
        result.lastChange = change;
        if (change < tolerance) {
            result.converged = true;
            break;
        }
    }
    result.score = std::move(current);
    return result;
}
