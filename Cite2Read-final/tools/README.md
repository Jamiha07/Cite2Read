# Data pipeline (Phase 1)

Run from the project root. Python 3 only, no extra packages.

1. `python3 tools/make_sample.py`  makes fake data (tiny: 8 papers, sample: 300 papers). Use this to start coding.
2. `python3 tools/fetch_openalex.py --limit 200 --out data/raw_test.jsonl`  quick real test (needs internet).
3. `python3 tools/fetch_openalex.py --limit 25000 --out data/raw.jsonl`  the real download.
4. `python3 tools/build_papers_tsv.py data/raw.jsonl data/papers.tsv`  makes the file the C++ program reads, and prints a health report.

If the API says it needs a key, get a free one from openalex.org and add `--api-key YOUR_KEY`.
Other fields: change `--field` (17 = Computer Science). Fewer links than expected: lower `--min-cites` is wrong, RAISE it, or download more papers.

See the top of `build_papers_tsv.py` for the exact 8-column file format.
