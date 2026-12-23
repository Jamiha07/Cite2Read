#!/usr/bin/env python3
"""
Step 2 of the data pipeline: raw OpenAlex JSONL files  ->  one simple papers.tsv for the C++ program.

TWO WAYS TO RUN IT

  Old way (one raw file, no domain labels):
      python3 tools/build_papers_tsv.py data/raw.jsonl data/papers.tsv

  New way (several raw files, each with a domain label):
      python3 tools/build_papers_tsv.py data/papers.tsv medbio=data/raw_medbio.jsonl cs=data/raw_cs.jsonl cs=data/raw_cs_recent.jsonl rs=data/raw_rs.jsonl
  The first argument is the OUTPUT file. After it come label=file pairs. The same label can be used
  for several files. A paper found in files with different labels gets ALL of those labels,
  for example a deep learning paper about satellite images gets "cs,rs".

Output format: ONE PAPER PER LINE, 9 columns separated by a TAB character.

  col  name           example
  ---  -------------  -----------------------------------------------------
   1   id             W2741809807
   2   year           2017
   3   cited_by       48213            (total citations in the real world)
   4   n_refs_total   41               (how many papers it cites in reality)
   5   title          Attention is all you need
   6   authors        A5001|Ashish Vaswani;A5002|Noam Shazeer
   7   refs           W2963403868 W2194775991     (space separated, ONLY papers inside this file)
   8   abstract       The dominant sequence transduction models are ...
   9   domains        cs,rs            (comma separated labels; empty with the old way)

Rules that make the C++ side easy:
  * No tab or newline ever appears inside a column (we clean them out).
  * Empty column = empty text (e.g. a paper with no refs inside the subset).
  * Ids are the short form (W123...), not the long https://openalex.org/W123 URL.
  * Every id in column 7 exists as a paper in column 1 (the graph is "closed").
  * Authors: "id|name" pairs joined by ';'. We use the id as the real identity,
    because two different people can share a name.
"""
import json
import os
import re
import sys
from collections import Counter


def short_id(url):
    """'https://openalex.org/W123' -> 'W123'"""
    return url.rsplit("/", 1)[-1] if url else ""


def clean(text):
    """Remove characters that would break the one-line-per-paper, tab-separated format."""
    return " ".join((text or "").replace("\t", " ").split())


def rebuild_abstract(inverted):
    """
    OpenAlex stores an abstract as an INVERTED INDEX:  {"word": [positions...]}
    e.g. {"Deep": [0], "learning": [1, 7], "is": [2], ...}
    To get the text back, put every word at each of its positions, then read in order.
    """
    if not inverted:
        return ""
    slots = {}
    for word, positions in inverted.items():
        for pos in positions:
            slots[pos] = word
    return " ".join(slots[p] for p in sorted(slots))


def parse_work(work):
    """Turn one raw OpenAlex record into a dict, or None if it is unusable."""
    title = clean(work.get("title"))
    year = work.get("publication_year")
    abstract = clean(rebuild_abstract(work.get("abstract_inverted_index")))
    pid = short_id(work.get("id"))
    if not (pid and title and year and abstract):
        return None

    authors = []
    seen = set()
    for a in work.get("authorships") or []:
        author = a.get("author") or {}
        aid, name = short_id(author.get("id")), clean(author.get("display_name"))
        if aid and name and aid not in seen:  # skip authors with no id, skip duplicates
            seen.add(aid)
            authors.append(f"{aid}|{name.replace(';', ',').replace('|', ' ')}")

    refs = [short_id(r) for r in work.get("referenced_works") or []]
    return {
        "id": pid, "year": int(year), "cited_by": int(work.get("cited_by_count") or 0),
        "title": title, "authors": authors, "refs_all": refs, "abstract": abstract,
        "domains": set(),
    }


def parse_arguments(args):
    """Returns (output_path, [(label, raw_path), ...]) for both ways of running."""
    old_way = len(args) == 2 and "=" not in args[0] and "=" not in args[1]
    if old_way:
        return args[1], [("", args[0])]
    if len(args) >= 2 and all("=" in a for a in args[1:]) and "=" not in args[0]:
        inputs = []
        for pair in args[1:]:
            label, path = pair.split("=", 1)
            if not re.fullmatch(r"[a-z0-9_-]+", label):
                sys.exit(f"Bad label '{label}': use only lowercase letters, digits, - and _")
            inputs.append((label, path))
        return args[0], inputs
    sys.exit(__doc__)


def main():
    out_path, inputs = parse_arguments(sys.argv[1:])

    papers = {}  # dict by id also removes duplicates
    bad = 0
    for label, raw_path in inputs:
        if not os.path.isfile(raw_path):
            sys.exit(f"Cannot find the file: {raw_path}\nCheck the name and that you are inside the Cite2Read folder.")
        with open(raw_path, encoding="utf-8") as f:
            for line in f:
                p = parse_work(json.loads(line))
                if p is None:
                    bad += 1
                    continue
                paper = papers.setdefault(p["id"], p)
                if label:
                    paper["domains"].add(label)

    # Keep only citation links whose target is ALSO in our file, and never a self-link.
    ids = set(papers)
    for p in papers.values():
        p["refs"] = sorted({r for r in p["refs_all"] if r in ids and r != p["id"]})

    ordered = sorted(papers.values(), key=lambda p: (-p["cited_by"], p["id"]))
    with open(out_path, "w", encoding="utf-8", newline="\n") as out:
        for p in ordered:
            out.write("\t".join([
                p["id"], str(p["year"]), str(p["cited_by"]), str(len(p["refs_all"])),
                p["title"], ";".join(p["authors"]), " ".join(p["refs"]), p["abstract"],
                ",".join(sorted(p["domains"])),
            ]) + "\n")

    report(ordered, bad, out_path)


def report(papers, bad, out_path):
    """Print numbers so you can SEE if the dataset is healthy before writing any C++."""
    n = len(papers)
    edges = sum(len(p["refs"]) for p in papers)
    indeg = Counter(r for p in papers for r in p["refs"])
    years = [p["year"] for p in papers]
    author_ids = {a.split("|")[0] for p in papers for a in p["authors"]}
    words = sum(len(p["abstract"].split()) for p in papers)

    print(f"wrote {n} papers to {out_path}  (skipped {bad} unusable records)")
    if n == 0:
        return
    print(f"citation links kept inside subset : {edges}  (avg {edges / n:.2f} per paper)")
    print(f"papers with 0 links out           : {sum(1 for p in papers if not p['refs'])}")
    print(f"papers never cited inside subset  : {sum(1 for p in papers if p['id'] not in indeg)}")
    print(f"most cited inside subset          : {indeg.most_common(1)[0] if indeg else 'none'}")
    print(f"years                             : {min(years)} to {max(years)}")
    print(f"distinct authors                  : {len(author_ids)}")
    print(f"avg abstract length               : {words / n:.0f} words")

    # Papers citing a NEWER paper are cycle hints. Real data has some.
    year = {p["id"]: p["year"] for p in papers}
    odd = sum(1 for p in papers for r in p["refs"] if year[r] > p["year"])
    print(f"links pointing to a NEWER paper   : {odd}  (cycle risk, topological sort must cope)")

    per_domain = Counter(d for p in papers for d in p["domains"])
    if per_domain:
        print("papers per domain                 : " + ", ".join(f"{d} {c}" for d, c in sorted(per_domain.items())))
        print(f"papers in more than one domain    : {sum(1 for p in papers if len(p['domains']) > 1)}")


if __name__ == "__main__":
    main()
