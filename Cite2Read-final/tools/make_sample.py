#!/usr/bin/env python3
"""
Makes FAKE (synthetic) data in the exact shape OpenAlex returns, so the pipeline and the
C++ program can be built and tested before the real download.

    python3 tools/make_sample.py

Creates:
  data/tiny_raw.jsonl    8 hand-written papers   -> small enough to check every answer by hand
  data/sample_raw.jsonl  300 generated papers    -> big enough to feel like a real search

The data is invented. Titles and abstracts are not real papers.
"""
import json
import random

random.seed(7)  # same output every run


def inverted(text):
    """words -> positions, the format OpenAlex uses for abstracts."""
    idx = {}
    for pos, word in enumerate(text.split()):
        idx.setdefault(word, []).append(pos)
    return idx


def work(n, title, year, cites, refs, authors, abstract):
    return {
        "id": f"https://openalex.org/W{n}",
        "title": title,
        "publication_year": year,
        "cited_by_count": cites,
        "referenced_works": [f"https://openalex.org/W{r}" for r in refs],
        "authorships": [{"author": {"id": f"https://openalex.org/A{a}" if a else None,
                                    "display_name": name}} for a, name in authors],
        "abstract_inverted_index": inverted(abstract) if abstract else None,
    }


def tiny():
    """
    Citation picture (arrow = cites):
        W4 -> W3 -> W2 -> W1          a clean chain, reading order must be 1,2,3,4
        W5 -> W3, W5 -> W2            a second paper built on the same base
        W6 <-> W7                     a CYCLE (6 cites 7 and 7 cites 6)
        W8                            has no abstract -> must be skipped
    Authors: Ana(A1) writes W1,W2,W3 ; Ben(A2) writes W3,W4 ; Cy(A3) writes W4,W5
             so Ana -- Ben -- Cy is a path, Ana to Cy goes through Ben.
    """
    return [
        work(1, "Neural networks for image recognition", 2010, 900, [], [(1, "Ana Khan")],
             "We train neural networks for image recognition and report accuracy on images"),
        work(2, "Deep learning for images", 2013, 700, [1], [(1, "Ana Khan")],
             "Deep learning improves image recognition with many layers of neural networks"),
        work(3, "Attention for language", 2016, 500, [2], [(1, "Ana Khan"), (2, "Ben Ali")],
             "Attention lets language models focus on words and improves translation"),
        work(4, "Transformers for translation", 2018, 300, [3], [(2, "Ben Ali"), (3, "Cy Raza")],
             "Transformers use attention for fast language translation"),
        work(5, "Fast attention for images", 2019, 100, [3, 2], [(3, "Cy Raza")],
             "We make attention fast and apply it to image recognition"),
        work(6, "Loop paper one", 2020, 10, [7], [(4, "Dee\tTab")],
             "A paper that cites the next one"),
        work(7, "Loop paper two", 2020, 10, [6, 999], [(0, "No Id Person"), (4, "Dee\tTab")],
             "A paper that cites the previous one, and a paper outside the dataset"),
        work(8, "Paper without abstract", 2021, 5, [1], [(1, "Ana Khan")], None),
    ]


TOPICS = {
    "vision": ["image", "convolution", "segmentation", "detection", "pixels", "camera", "object", "recognition"],
    "language": ["text", "translation", "tokens", "grammar", "sentence", "attention", "words", "dialogue"],
    "graphs": ["graph", "nodes", "edges", "shortest", "path", "network", "community", "centrality"],
    "systems": ["database", "latency", "cache", "memory", "threads", "storage", "query", "throughput"],
}
FILLER = "we propose a method and show results on several benchmarks with improved performance".split()
FIRST = ["Aiza", "Bilal", "Chen", "Dina", "Emre", "Farah", "Gul", "Hassan", "Iman", "Jo",
         "Kiran", "Lena", "Mo", "Nida", "Omar", "Priya", "Qasim", "Rana", "Sana", "Tariq"]
LAST = ["Abbas", "Baig", "Cheema", "Dar", "Elahi", "Farooq", "Gill", "Hashmi", "Iqbal", "Javed"]


def sample(count=300):
    authors = [(1000 + i, f"{random.choice(FIRST)} {random.choice(LAST)}") for i in range(80)]
    works, years = [], {}
    topic_names = list(TOPICS)
    for i in range(count):
        n = 100 + i
        topic = random.choice(topic_names)
        year = random.randint(2005, 2024)
        words = random.sample(TOPICS[topic], 4) + random.sample(FILLER, 4)
        if random.random() < 0.2:  # some papers mix two topics, like real research
            other = random.choice(topic_names)
            words += random.sample(TOPICS[other], 2)
        title = (" ".join(random.sample(words, 3))).capitalize() + f" {n}"
        abstract = " ".join(random.choices(words + FILLER, k=40))
        # cite older papers, preferring papers that already have many citations
        older = [w for w in works if years[w["id"]] < year]
        refs = []
        if older:
            weights = [1 + w["cited_by_count"] for w in older]
            refs = {int(w["id"].rsplit("W", 1)[1]) for w in random.choices(older, weights, k=random.randint(0, 6))}
            refs = list(refs)
        if random.random() < 0.03 and works:  # rare: cites a newer paper -> creates cycle risk
            refs.append(int(random.choice(works)["id"].rsplit("W", 1)[1]))
        team = random.sample(authors, random.randint(1, 4))
        w = work(n, title, year, random.randint(5, 2000), refs, team, abstract)
        years[w["id"]] = year
        works.append(w)
    return works


def write(path, items):
    with open(path, "w", encoding="utf-8") as f:
        for w in items:
            f.write(json.dumps(w, ensure_ascii=False) + "\n")
    print(f"wrote {len(items)} records to {path}")


if __name__ == "__main__":
    write("data/tiny_raw.jsonl", tiny())
    write("data/sample_raw.jsonl", sample())
