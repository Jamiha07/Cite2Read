// web_api.cpp

#include "web_api.h"

#include <algorithm>
#include <chrono>
#include <cstdint>

#include "json_writer.h"
#include "merge_sort.h"
#include "min_heap.h"
#include "narrow_by.h"
#include "pagerank.h"
#include "reading_order.h"

namespace {

constexpr std::size_t kMaxQueryBytes = 200;
// The most papers one search can return. It is also the size of the "pool" for the sort options: Newest first,
// Most cited and Most important first take the best kMaxLimit matches by relevance, and sort THOSE.
constexpr std::size_t kMaxLimit = 200;
constexpr std::size_t kSnippetBytes = 260;
constexpr std::size_t kAuthorsInResults = 3;
constexpr std::size_t kAuthorsInDetails = 25;
constexpr std::size_t kLinkedPapersShown = 50;   // per list; "total" still tells the real size
constexpr std::size_t kRelatedShown = 10;
constexpr std::size_t kReadingListSize = 100;    // how many top matches go into a reading order
constexpr std::size_t kExpansionSeeds = 10;      // citation expansion starts from this many best results
constexpr std::size_t kExpansionShown = 5;
constexpr std::size_t kSuggestionsShown = 8;
constexpr std::size_t kAuthorsShown = 10;
constexpr std::size_t kNarrowSample = 500;       // "narrow by" looks at this many best matches
constexpr std::size_t kNarrowMinResults = 15;    // no suggestions for a search with fewer matches
constexpr std::size_t kNarrowShown = 8;
constexpr std::size_t kTopicWordsPerField = 24;
constexpr double kKeyPaperShare = 0.05;          // the top 5 percent by importance are "key papers"

// UTF-8: a byte that looks like 10xxxxxx is the middle of a letter, not the start of one.
bool isContinuationByte(unsigned char c) { return (c & 0xC0) == 0x80; }

// The longest start of `text` that is at most `maxBytes` long and does not split a letter.
std::string cutAtLetterBoundary(const std::string& text, std::size_t maxBytes) {
    if (text.size() <= maxBytes) {
        return text;
    }
    std::size_t end = maxBytes;
    while (end > 0 && isContinuationByte(static_cast<unsigned char>(text[end]))) {
        --end;
    }
    return text.substr(0, end);
}

std::string displayName(const std::string& domain) {
    if (domain == "cs") return "Computer Science";
    if (domain == "medbio") return "Medicine & Biology";
    if (domain == "rs") return "Remote Sensing";
    return domain;
}

void writeDomains(JsonWriter& json, const std::vector<std::string>& domains) {
    json.beginArray();
    for (const std::string& domain : domains) {
        json.value(domain);
    }
    json.endArray();
}

void writeAuthors(JsonWriter& json, const Paper& paper, std::size_t limit) {
    json.beginArray();
    for (std::size_t i = 0; i < paper.authors.size() && i < limit; ++i) {
        json.value(paper.authors[i].name);
    }
    json.endArray();
}

void writeStrings(JsonWriter& json, const std::vector<std::string>& items) {
    json.beginArray();
    for (const std::string& item : items) {
        json.value(item);
    }
    json.endArray();
}

// One paper inside a list of links: just enough to show a title line.
void writeLinkedPaper(JsonWriter& json, const Paper& paper) {
    json.key("id").value(paper.id);
    json.key("title").value(paper.title);
    json.key("year").value(paper.year);
}

// {"total": 120, "items": [...]} for a list of paper positions. The list is shown with the papers
// that the collection itself cites most first. (We use that count, not the real-world citedBy,
// because one wrong record in the data showed that the real-world number cannot be trusted.)
void writePaperList(JsonWriter& json, const std::vector<Paper>& papers, const CitationGraph& graph,
                    std::vector<std::uint32_t> list) {
    const std::size_t total = list.size();
    mergeSort(list, [&](std::uint32_t a, std::uint32_t b) {
        return graph.citedBy(a).size() > graph.citedBy(b).size();   // stable: ties keep their order
    });
    json.beginObject();
    json.key("total").value(total);
    json.key("items").beginArray();
    for (std::size_t i = 0; i < list.size() && i < kLinkedPapersShown; ++i) {
        json.beginObject();
        writeLinkedPaper(json, papers[list[i]]);
        json.key("citedHere").value(graph.citedBy(list[i]).size());
        json.endObject();
    }
    json.endArray();
    json.endObject();
}

bool containsPaper(const std::vector<Posting>& list, std::uint32_t paper) {
    const auto it = std::lower_bound(list.begin(), list.end(), paper,
                                     [](const Posting& posting, std::uint32_t value) { return posting.paper < value; });
    return it != list.end() && it->paper == paper;
}

bool inDomain(const Paper& paper, const std::string& domain) {
    return domain.empty() || std::find(paper.domains.begin(), paper.domains.end(), domain) != paper.domains.end();
}

// What the typed words look like to the search box: lowercase English letters, nothing else changed.
std::string lowercaseAscii(const std::string& text) {
    std::string lower = text;
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return lower;
}

std::string trimmed(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

}  // namespace

std::string makeSnippet(const std::string& text, std::size_t maxBytes) {
    if (text.size() <= maxBytes) {
        return text;
    }
    std::string cut = cutAtLetterBoundary(text, maxBytes);
    // Prefer ending at a space, if one is near the end (so we do not cut a word in half).
    const std::size_t lastSpace = cut.rfind(' ');
    if (lastSpace != std::string::npos && lastSpace + 40 > cut.size()) {
        cut.erase(lastSpace);
    }
    return cut + "...";
}

WebApi::WebApi(const std::vector<Paper>& papers, const InvertedIndex& index, const SearchEngine& engine)
    : papers_(papers), index_(index), engine_(engine), graph_(papers), suggester_(index), authorGraph_(papers) {
    topics_ = buildTopics(papers_, index_, kTopicWordsPerField);
    // PageRank once, when the program starts (about 10 ms for our collection).
    importance_ = computePageRank(graph_).score;
    if (!importance_.empty() && graph_.linkCount() > 0) {
        std::vector<double> sorted = importance_;
        mergeSort(sorted, [](double a, double b) { return a > b; });
        const std::size_t cut = std::max<std::size_t>(1, static_cast<std::size_t>(sorted.size() * kKeyPaperShare));
        // At least twice the average score, so a collection with almost no links has no "key papers".
        keyThreshold_ = std::max(sorted[cut - 1], 2.0 / static_cast<double>(sorted.size()));
    }
    for (const Paper& paper : papers_) {
        if (paper.year > 0 && (minYear_ == 0 || paper.year < minYear_)) minYear_ = paper.year;
        if (paper.year > maxYear_) maxYear_ = paper.year;
    }
    HashTable<std::size_t> sizes;
    for (std::size_t i = 0; i < papers_.size(); ++i) {
        positionById_.insert(papers_[i].id, i);
        linkCount_ += papers_[i].refs.size();
        for (const std::string& domain : papers_[i].domains) {
            ++sizes.findOrInsert(domain);
        }
    }
    sizes.forEach([&](const std::string& domain, std::size_t count) { domainSizes_.emplace_back(domain, count); });
    std::sort(domainSizes_.begin(), domainSizes_.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
}

std::string WebApi::search(const std::string& query, const std::string& domain, const std::string& sort,
                           std::size_t limit, bool requireAllWords, int fromYear, int toYear) const {
    SearchOptions options;
    options.fromYear = fromYear;
    options.toYear = toYear;
    const std::size_t wanted = std::min(std::max<std::size_t>(limit, 1), kMaxLimit);
    options.limit = wanted;
    options.domain = domain;
    options.requireAllWords = requireAllWords;
    // Newest / Most cited / Most important: first pick the best matches by relevance (so a famous paper that
    // only contains one weak word cannot jump the queue), THEN sort those. The pool is the best kMaxLimit matches,
    // so "Show more" never changes which papers can appear, only how many of the sorted list you see.
    const bool reorder = sort == "newest" || sort == "cited" || sort == "important";
    if (reorder) {
        options.limit = kMaxLimit;
    }

    const auto start = std::chrono::steady_clock::now();
    SearchResult result = engine_.search(cutAtLetterBoundary(query, kMaxQueryBytes), options);
    const std::vector<SearchHit> byRelevance = result.hits;   // kept for citation expansion below
    if (reorder) {
        // Stable merge sort: papers that tie keep their relevance order.
        mergeSort(result.hits, [&](const SearchHit& a, const SearchHit& b) {
            if (sort == "newest") return papers_[a.paper].year > papers_[b.paper].year;
            if (sort == "cited") return papers_[a.paper].citedBy > papers_[b.paper].citedBy;
            return importance_[a.paper] > importance_[b.paper];
        });
        if (result.hits.size() > wanted) {
            result.hits.resize(wanted);
        }
    }
    const auto micros =
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();

    JsonWriter json;
    json.beginObject();
    json.key("query").value(query);
    json.key("terms");
    writeStrings(json, result.queryTerms);
    json.key("total").value(result.totalMatches);
    json.key("totalAllDomains").value(result.matchesInAllDomains);
    json.key("micros").value(static_cast<long long>(micros));
    json.key("maxResults").value(kMaxLimit);

    // "Narrow by": words that are common in these results but rare in the collection (see narrow_by.h).
    json.key("narrowBy").beginArray();
    std::size_t narrowSample = 0;
    if (!result.queryTerms.empty() && result.totalMatches >= kNarrowMinResults) {
        SearchOptions wide = options;
        wide.limit = kNarrowSample;
        wide.sortBy = SortBy::Relevance;
        const SearchResult sample = engine_.search(cutAtLetterBoundary(query, kMaxQueryBytes), wide);
        std::vector<std::uint32_t> looked;
        for (const SearchHit& hit : sample.hits) looked.push_back(hit.paper);
        narrowSample = looked.size();
        for (const NarrowWord& word : suggestNarrowWords(papers_, index_, looked, result.queryTerms, kNarrowShown)) {
            json.beginObject().key("word").value(word.word).key("papers").value(word.inResults).endObject();
        }
    }
    json.endArray();
    json.key("narrowSample").value(narrowSample);

    // "Did you mean": fix the typed words that look like typos (see suggester.h).
    {
        std::vector<std::string> fixedTerms = result.queryTerms;
        std::vector<std::pair<std::string, std::string>> changes;
        for (std::string& term : fixedTerms) {
            const WordSuggestion fix = suggester_.fix(term);
            if (!fix.word.empty()) {
                changes.emplace_back(term, fix.word);
                term = fix.word;
            }
        }
        if (!changes.empty()) {
            std::string corrected;
            for (const std::string& term : fixedTerms) {
                corrected += (corrected.empty() ? "" : " ") + term;
            }
            json.key("didYouMean").beginObject();
            json.key("query").value(corrected);
            json.key("changes").beginArray();
            for (const auto& [from, to] : changes) {
                json.beginObject().key("from").value(from).key("to").value(to).endObject();
            }
            json.endArray();
            json.endObject();
        }
    }

    json.key("domains").beginArray();
    for (const auto& [key, count] : result.domainCounts) {
        json.beginObject().key("key").value(key).key("count").value(count).endObject();
    }
    json.endArray();

    json.key("results").beginArray();
    for (const SearchHit& hit : result.hits) {
        const Paper& paper = papers_[hit.paper];
        json.beginObject();
        json.key("id").value(paper.id);
        json.key("title").value(paper.title);
        json.key("year").value(paper.year);
        json.key("cited").value(paper.citedBy);
        json.key("score").value(hit.score);
        json.key("domains");
        writeDomains(json, paper.domains);
        json.key("authors");
        writeAuthors(json, paper, kAuthorsInResults);
        json.key("authorCount").value(paper.authors.size());
        json.key("key").value(importance_[hit.paper] >= keyThreshold_);
        json.key("phrase").value(hit.phrase);
        json.key("cites").value(graph_.cites(hit.paper).size());     // inside our collection
        json.key("citedIn").value(graph_.citedBy(hit.paper).size());
        json.key("snippet").value(makeSnippet(paper.abstractText, kSnippetBytes));
        json.key("matched");
        writeStrings(json, hit.matchedTerms);
        json.key("inTitle");
        writeStrings(json, hit.titleTerms);
        json.endObject();
    }
    json.endArray();

    // Citation expansion: papers the search did NOT match, but that the best results are strongly linked to.
    // A paper qualifies when at least 2 of the best results cite it or are cited by it.
    json.key("expanded").beginArray();
    if (!byRelevance.empty()) {
        std::vector<const SearchHit*> seeds;
        for (const SearchHit& hit : byRelevance) seeds.push_back(&hit);
        mergeSort(seeds, [](const SearchHit* a, const SearchHit* b) { return a->score > b->score; });
        if (seeds.size() > kExpansionSeeds) seeds.resize(kExpansionSeeds);

        std::vector<std::uint32_t> links(papers_.size(), 0);
        std::vector<std::uint32_t> touched;
        auto countLink = [&](std::uint32_t neighbour) {
            if (links[neighbour]++ == 0) touched.push_back(neighbour);
        };
        for (const SearchHit* seed : seeds) {
            for (const std::uint32_t n : graph_.cites(seed->paper)) countLink(n);
            for (const std::uint32_t n : graph_.citedBy(seed->paper)) countLink(n);
        }
        std::vector<std::uint32_t> chosen;
        for (const std::uint32_t candidate : touched) {
            if (links[candidate] < 2 || !inDomain(papers_[candidate], domain)) continue;
            const int year = papers_[candidate].year;
            if ((fromYear > 0 && year < fromYear) || (toYear > 0 && year > toYear)) continue;
            bool matchedByQuery = false;
            for (const std::string& term : result.queryTerms) {
                const std::vector<Posting>* list = index_.postings(term);
                if (list != nullptr && containsPaper(*list, candidate)) {
                    matchedByQuery = true;
                    break;
                }
            }
            if (!matchedByQuery) chosen.push_back(candidate);   // one the search could not find by words
        }
        mergeSort(chosen, [&](std::uint32_t a, std::uint32_t b) {
            return links[a] != links[b] ? links[a] > links[b] : importance_[a] > importance_[b];
        });
        for (std::size_t i = 0; i < chosen.size() && i < kExpansionShown; ++i) {
            const Paper& paper = papers_[chosen[i]];
            json.beginObject();
            writeLinkedPaper(json, paper);
            json.key("cited").value(paper.citedBy);
            json.key("linkedTo").value(links[chosen[i]]);
            json.key("key").value(importance_[chosen[i]] >= keyThreshold_);
            json.endObject();
        }
    }
    json.endArray();
    json.endObject();
    return json.str();
}

std::string WebApi::reading(const std::string& query, const std::string& domain, bool requireAllWords, int fromYear,
                            int toYear) const {
    SearchOptions options;
    options.limit = kReadingListSize;
    options.domain = domain;
    options.requireAllWords = requireAllWords;
    options.fromYear = fromYear;
    options.toYear = toYear;
    const SearchResult result = engine_.search(cutAtLetterBoundary(query, kMaxQueryBytes), options);

    std::vector<std::uint32_t> chosen;
    for (const SearchHit& hit : result.hits) chosen.push_back(hit.paper);
    const ReadingOrder order = makeReadingOrder(graph_, papers_, chosen);

    int lastStage = 0;
    for (const ReadingStep& step : order.steps) lastStage = std::max(lastStage, step.stage);

    JsonWriter json;
    json.beginObject();
    json.key("query").value(query);
    json.key("terms");
    writeStrings(json, result.queryTerms);
    json.key("total").value(result.totalMatches);
    json.key("totalAllDomains").value(result.matchesInAllDomains);
    json.key("domains").beginArray();
    for (const auto& [key, count] : result.domainCounts) {
        json.beginObject().key("key").value(key).key("count").value(count).endObject();
    }
    json.endArray();
    json.key("shown").value(order.steps.size());
    json.key("stages").value(lastStage);
    json.key("linksUsed").value(order.linksUsed);
    json.key("loops").value(order.loopCount);
    json.key("papersInLoops").value(order.papersInLoops);
    json.key("steps").beginArray();
    for (const ReadingStep& step : order.steps) {
        const Paper& paper = papers_[step.paper];
        json.beginObject();
        json.key("id").value(paper.id);
        json.key("title").value(paper.title);
        json.key("year").value(paper.year);
        json.key("stage").value(step.stage);
        json.key("loopSize").value(step.loopSize);
        json.key("key").value(importance_[step.paper] >= keyThreshold_);
        json.key("authors");
        writeAuthors(json, paper, kAuthorsInResults);
        json.endObject();
    }
    json.endArray();
    json.endObject();
    return json.str();
}

std::string WebApi::topics() const {
    JsonWriter json;
    json.beginObject();
    json.key("topics").beginArray();
    for (const DomainTopics& field : topics_) {
        json.beginObject();
        json.key("domain").value(field.domain);
        json.key("papers").value(field.paperCount);
        json.key("words").beginArray();
        for (const TopicWord& word : field.words) {
            json.beginObject().key("word").value(word.word).key("papers").value(word.papers).endObject();
        }
        json.endArray();
        json.endObject();
    }
    json.endArray();
    json.endObject();
    return json.str();
}

std::string WebApi::suggest(const std::string& prefix) const {
    const std::string word = lowercaseAscii(trimmed(prefix));
    JsonWriter json;
    json.beginObject();
    json.key("prefix").value(word);
    json.key("suggestions").beginArray();
    if (word.size() >= 2 && word.size() <= kMaxQueryBytes) {
        for (const WordSuggestion& suggestion : suggester_.complete(word, kSuggestionsShown)) {
            json.beginObject().key("word").value(suggestion.word).key("papers").value(suggestion.papers).endObject();
        }
    }
    json.endArray();
    json.endObject();
    return json.str();
}

std::string WebApi::authors(const std::string& query) const {
    JsonWriter json;
    json.beginObject();
    json.key("authors").beginArray();
    for (const std::uint32_t a : authorGraph_.search(cutAtLetterBoundary(query, kMaxQueryBytes), kAuthorsShown)) {
        const AuthorInfo& info = authorGraph_.author(a);
        json.beginObject();
        json.key("id").value(info.id);
        json.key("name").value(info.name);
        json.key("papers").value(info.paperCount);
        // One of their papers, so two people with the same name can be told apart.
        json.key("example").value(papers_[authorGraph_.papersOf(a).front()].title);
        json.endObject();
    }
    json.endArray();
    json.endObject();
    return json.str();
}

std::string WebApi::connect(const std::string& fromId, const std::string& toId) const {
    const std::size_t* from = authorGraph_.find(fromId);
    const std::size_t* to = authorGraph_.find(toId);
    if (from == nullptr || to == nullptr) {
        return "";
    }
    const Chain chain = authorGraph_.shortestChain(*from, *to);

    JsonWriter json;
    json.beginObject();
    json.key("found").value(chain.found);
    json.key("from").beginObject().key("id").value(authorGraph_.author(*from).id).key("name").value(authorGraph_.author(*from).name).endObject();
    json.key("to").beginObject().key("id").value(authorGraph_.author(*to).id).key("name").value(authorGraph_.author(*to).name).endObject();
    json.key("cost").value(chain.cost);
    json.key("visited").value(chain.pointsVisited);
    json.key("steps").beginArray();
    for (const ChainStep& step : chain.steps) {
        json.beginObject();
        if (step.isPaper) {
            const Paper& paper = papers_[step.index];
            json.key("type").value("paper");
            writeLinkedPaper(json, paper);
            json.key("authorCount").value(authorGraph_.authorsOf(step.index).size());
        } else {
            const AuthorInfo& info = authorGraph_.author(step.index);
            json.key("type").value("author");
            json.key("id").value(info.id);
            json.key("name").value(info.name);
        }
        json.endObject();
    }
    json.endArray();
    json.endObject();
    return json.str();
}

std::string WebApi::paper(const std::string& id) const {
    const std::size_t* position = positionById_.find(id);   // our hash table: id -> position
    if (position == nullptr) {
        return "";
    }
    const Paper& paper = papers_[*position];
    JsonWriter json;
    json.beginObject();
    json.key("id").value(paper.id);
    json.key("title").value(paper.title);
    json.key("year").value(paper.year);
    json.key("cited").value(paper.citedBy);
    json.key("domains");
    writeDomains(json, paper.domains);
    json.key("authors");
    writeAuthors(json, paper, kAuthorsInDetails);
    json.key("authorCount").value(paper.authors.size());
    json.key("abstract").value(paper.abstractText);
    json.key("refsInCollection").value(paper.refs.size());
    json.endObject();
    return json.str();
}

std::string WebApi::links(const std::string& id) const {
    const std::size_t* position = positionById_.find(id);
    if (position == nullptr) {
        return "";
    }
    const std::size_t p = *position;

    // BFS in both directions, two levels deep: how big is this paper's neighbourhood?
    std::size_t withinOne = 0;
    std::size_t withinTwo = 0;
    for (const Reached& reached : graph_.bfs(p, Direction::Both, 2)) {
        ++withinTwo;
        if (reached.distance == 1) {
            ++withinOne;
        }
    }

    JsonWriter json;
    json.beginObject();
    json.key("id").value(papers_[p].id);
    json.key("title").value(papers_[p].title);
    json.key("cites");
    writePaperList(json, papers_, graph_, graph_.cites(p));
    json.key("citedBy");
    writePaperList(json, papers_, graph_, graph_.citedBy(p));
    json.key("related").beginArray();
    for (const Related& related : graph_.related(p, kRelatedShown)) {
        json.beginObject();
        writeLinkedPaper(json, papers_[related.paper]);
        json.key("shared").value(related.sharedCiters);
        json.endObject();
    }
    json.endArray();
    json.key("withinOneStep").value(withinOne);
    json.key("withinTwoSteps").value(withinTwo);
    json.endObject();
    return json.str();
}

std::string WebApi::info() const {
    JsonWriter json;
    json.beginObject();
    json.key("papers").value(papers_.size());
    json.key("words").value(index_.vocabularySize());
    json.key("links").value(linkCount_);
    json.key("authors").value(authorGraph_.authorCount());
    json.key("minYear").value(minYear_);
    json.key("maxYear").value(maxYear_);
    json.key("domains").beginArray();
    for (const auto& [key, count] : domainSizes_) {
        json.beginObject().key("key").value(key).key("name").value(displayName(key)).key("count").value(count);
        json.endObject();
    }
    json.endArray();
    json.endObject();
    return json.str();
}
