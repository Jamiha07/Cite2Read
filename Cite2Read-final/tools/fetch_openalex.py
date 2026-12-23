#!/usr/bin/env python3
"""
Step 1 of the data pipeline: download papers from OpenAlex into a raw JSONL file.

Run this ONCE on your own laptop (needs internet). Standard library only.

    python3 tools/fetch_openalex.py --limit 200 --out data/raw_test.jsonl      # quick test
    python3 tools/fetch_openalex.py --limit 25000 --out data/raw.jsonl         # real run

Why these filters?
  * field 17 = Computer Science (change it for another field, see README)
  * cited_by_count > 100  -> famous papers. Famous papers cite EACH OTHER a lot,
    so inside our small subset the citation graph stays dense and useful.
    (A random sample would have almost no links between its papers.)
  * has_abstract:true     -> we need text to search.

OpenAlex returns results in pages. "Cursor paging" means: each response gives a
`next_cursor` token, and you send it back to get the next page.
"""
import argparse
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

API = "https://api.openalex.org/works"
FIELDS = ",".join([
    "id", "title", "publication_year", "cited_by_count",
    "referenced_works", "authorships", "abstract_inverted_index",
])


def get_json(url, retries=5):
    """GET a URL and parse JSON. Retries with a growing wait if the server is busy."""
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "cite2read-student-project"})
            with urllib.request.urlopen(req, timeout=60) as resp:
                return json.load(resp)
        except urllib.error.HTTPError as err:
            if err.code == 401:  # retrying will never fix this one
                sys.exit("\nERROR 401: OpenAlex needs a free API key to load page 2 and beyond.\n"
                         "Get one (free) at openalex.org/signup -> Settings -> API key, then run again with:\n"
                         "    --api-key YOUR_KEY")
            wait = 2 ** attempt
            print(f"  request failed ({err}); retrying in {wait}s", file=sys.stderr)
            time.sleep(wait)
        except Exception as err:  # network error, 429 (too many requests), 5xx
            wait = 2 ** attempt
            print(f"  request failed ({err}); retrying in {wait}s", file=sys.stderr)
            time.sleep(wait)
    sys.exit("Giving up after several failed requests.")


def build_filter(field, search, years, min_cites):
    """Put the 'question' together. Each piece narrows the papers we receive."""
    parts = []
    if field:
        parts.append(f"primary_topic.field.id:{field}")
    if search:
        # "remote sensing, satellite imagery" -> "remote sensing" OR "satellite imagery"
        terms = [t.strip().strip('"') for t in search.split(",") if t.strip()]
        parts.append("title_and_abstract.search:" + " OR ".join(f'"{t}"' for t in terms))
    parts += [f"publication_year:{years}", f"cited_by_count:>{min_cites}",
              "has_abstract:true", "type:article"]
    return ",".join(parts)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=25000, help="how many papers to download")
    ap.add_argument("--out", default="data/raw.jsonl")
    ap.add_argument("--field", default="",
                    help="OpenAlex field id (17 = Computer Science). Join several with | like 27|13. "
                         "If you give neither --field nor --search, 17 is used.")
    ap.add_argument("--search", default="",
                    help="phrases to look for in title or abstract, separated by commas, for topics that "
                         'are not a whole field, e.g. --search "remote sensing, satellite imagery"')
    ap.add_argument("--years", default="2000-2024", help="publication year range, like 2000-2024")
    ap.add_argument("--min-cites", type=int, default=100)
    ap.add_argument("--per-page", type=int, default=100, help="page size (100 is safe)")
    ap.add_argument("--api-key", default="", help="optional free OpenAlex key (raises daily budget)")
    ap.add_argument("--mailto", default="", help="optional: your email, OpenAlex asks for it")
    args = ap.parse_args()

    field = args.field or ("" if args.search else "17")
    filt = build_filter(field, args.search, args.years, args.min_cites)

    cursor, saved = "*", 0
    with open(args.out, "w", encoding="utf-8") as out:
        while saved < args.limit and cursor:
            params = {
                "filter": filt,
                "select": FIELDS,
                "per-page": args.per_page,
                "cursor": cursor,
                "sort": "cited_by_count:desc",
            }
            if args.api_key:
                params["api_key"] = args.api_key
            if args.mailto:
                params["mailto"] = args.mailto
            data = get_json(API + "?" + urllib.parse.urlencode(params, safe=":,>*"))

            results = data.get("results", [])
            if not results:
                break
            for work in results:
                out.write(json.dumps(work, ensure_ascii=False) + "\n")
                saved += 1
                if saved >= args.limit:
                    break
            cursor = data.get("meta", {}).get("next_cursor")
            print(f"saved {saved} papers", flush=True)
            time.sleep(1.0 if args.search else 0.2)  # search queries are slower, go gently

    print(f"Done. {saved} papers written to {args.out}")


if __name__ == "__main__":
    main()
