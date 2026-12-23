#!/usr/bin/env python3
"""Draws the README's two live panels, the hero and the numbers, from real data.

Usage: GITHUB_TOKEN=... python3 tools/make_readme_live.py --repo k8se10/md-plus-plus --count mdp-count.json --out live
Needs: pip install fonttools brotli pillow, and the full history (git fetch --unshallow)

.github/workflows/readme-live.yml runs it every hour, on every release and on every push to
master. No count, date, version or status is typed in here. To change one, change its source:

  what it is            the repository's description on GitHub
  release, downloads    GitHub Releases, drafts included (they are archived releases)
  before a release      the Status badge in README.md
  commits               git history, without the bots
  formats               kKnown in src/ui/import_export.cpp
  Markdown variants     kNames in src/convert/markdown_variants.cpp
  100 MB file           PATCHNOTES.md: the newest "A 100 MB file opens in about ..."
  test suites           tests/CMakeLists.txt
  what is tested        the table under "What works today" in README.md
  lines of code         the tracked source files in src, tests and tools
  MDP files             the result of tools/count_mdp.py

If a source is missing, it stops. Nothing is published then, and the last good panels stay up.
"""
import argparse
import base64
import datetime as dt
import io
import json
import os
import pathlib
import re
import subprocess
import urllib.parse
import urllib.request
from zoneinfo import ZoneInfo

from PIL import Image

from make_readme_art import BLUE, GREEN, ORANGE, PINK, ROOT, SOFT, TEAL, TEXT, VIOLET, box, panel, text, width

LONDON = ZoneInfo("Europe/London")
CODE = {".cpp", ".h", ".c", ".js", ".mjs", ".ts", ".py", ".ps1", ".cmake", ".html", ".css"}


def api(path):
    request = urllib.request.Request(f"https://api.github.com/{path}", headers={
        "Accept": "application/vnd.github+json", "User-Agent": "md-plus-plus-readme"})
    if token := os.environ.get("GITHUB_TOKEN"):
        request.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(request, timeout=30) as answer:
        return json.load(answer)


def releases(repo):
    found, page = [], 1
    while batch := api(f"repos/{repo}/releases?per_page=100&page={page}"):
        found += batch
        page += 1
    return found


def git(*arguments):
    return subprocess.run(["git", *arguments], cwd=ROOT, check=True, capture_output=True, text=True, encoding="utf-8").stdout.splitlines()


def read(path):
    return (ROOT / path).read_text(encoding="utf-8-sig")


def find(pattern, path, flags=re.S):
    if not (found := re.search(pattern, read(path), flags)):
        raise SystemExit(f"{path} no longer holds /{pattern}/, so the last panels stay up")
    return found[1]


def day(stamp):
    return dt.datetime.fromisoformat(stamp.replace("Z", "+00:00")).astimezone(LONDON).date()


def ago(then):
    days = (dt.datetime.now(LONDON).date() - then).days
    return "today" if days <= 0 else "yesterday" if days == 1 else f"{days:,} days ago"


def many(number, word):
    return f"{number:,} {word}" + ("" if number == 1 else "s")


def collect(repo, count):
    about = (api(f"repos/{repo}").get("description") or "").strip().rstrip(".")
    if not about:
        raise SystemExit("the repository has no description, so the last panels stay up")

    # "Rich Text (RTF)" is shown as RTF. Plain text has no markup, so it isn't one of the formats.
    names = re.findall(r'\{Format::(\w+), L"([^"]+)"', find(r"kKnown\[\] = \{(.*?)\n\};", "src/ui/import_export.cpp"))
    formats = [re.sub(r"^.*\((.+)\)$", r"\1", name) for kind, name in names if kind != "PlainText"]
    variants = re.findall(r'"([^"]+)"', find(r"kNames\[kVariants\] = \{(.*?)\}", "src/convert/markdown_variants.cpp"))

    # npm_package_made only prepares npm_package. The function's own add_test has a variable for a name.
    suites = re.findall(r"^\s*(?:add_test\(NAME|add_cmark_spec_test\()\s*(\w+)", read("tests/CMakeLists.txt"), re.M)
    suites = {name for name in suites if name != "npm_package_made"}

    table = find(r"## What works today\n(.*?)\n## ", "README.md")
    marks = re.findall(r"^\| [^|]+ \| <img [^>]*alt=\"([^\"]+)\"", table, re.M)
    log = [line.split("\t") for line in git("log", "--format=%aI%x09%an") if "[bot]" not in line]
    files = [ROOT / name for name in git("ls-files", "src", "tests", "tools") if pathlib.PurePath(name).suffix in CODE]
    data = {
        "about": about, "formats": formats, "variants": [name for name in variants if name != "GitHub"], "suites": len(suites),
        "tested": marks.count("Tested"), "parts": len(marks), "commits": len(log), "last": max(day(when) for when, _ in log),
        "lines": sum(len(path.read_text(encoding="utf-8", errors="replace").splitlines()) for path in files),
        "speed": find(r"100 MB file opens in about ([\d.]+ m?s)\b", "PATCHNOTES.md"),
        "status": urllib.parse.unquote(find(r"/badge/Status-((?:[^-]|--)+)-", "README.md")).replace("_", " ").replace("--", "-"),
        "mdp": json.loads(count.read_text(encoding="utf-8"))["total"], "releases": releases(repo),
    }
    for name, value in data.items():
        if not value and name not in ("releases", "tested"):
            raise SystemExit(f"nothing found for {name}, so the last panels stay up")
    return data


def hero(data, out):
    picture = Image.open(ROOT / "assets/icon.png").convert("RGBA").resize((560, 560), Image.LANCZOS)
    packed = io.BytesIO()
    picture.save(packed, "WEBP", quality=88)
    icon = base64.b64encode(packed.getvalue()).decode()

    public = [each for each in data["releases"] if not each["draft"]]
    facts = [f"{many(data['commits'], 'commit')}, the latest {ago(data['last'])}",
             f"{many(data['suites'], 'test suite')}, {data['tested']} of {data['parts']} parts fully tested"]
    if public:
        newest = max(public, key=lambda each: each["published_at"])
        got = sum(asset["download_count"] for each in data["releases"] for asset in each["assets"])
        facts = [f"{newest['tag_name']}, released {ago(day(newest['published_at']))}",
                 f"{many(got, 'download')} across {many(len(data['releases']), 'release')}", *facts]
    else:
        facts = [data["status"], *facts]
    turn = 100 / len(facts)
    live = "".join(text(60, 328, words, 22, TEAL, more=f'style="animation:r {3 * len(facts)}s infinite {3 * i}s both" opacity="{int(i == 0)}"')
                   for i, words in enumerate(facts))

    about = [""]  # Two lines at most; the icon starts at 850.
    for word in data["about"].split():
        if about[-1] and width(f"{about[-1]} {word}", 23) > (520 if len(about) == 1 else 760):
            about.append(word)
        else:
            about[-1] = f"{about[-1]} {word}".strip()
    about = [about[0], " ".join(about[1:]) + "."] if len(about) > 1 else [about[0] + "."]

    names = ["Markdown", "MDP", *data["formats"], "any text file"]
    chips, size = "", 18
    while sum(width(name, size) + 42 for name in names) - 10 > 1080:  # More formats make smaller chips.
        size -= .5
    x = 60
    for i, name in enumerate(names):
        wide = round(width(name, size)) + 32
        chips += f'<g class="chip" style="animation-delay:{i * .45:.2f}s">{box(x, 362, wide, 40, 20)}{text(x + wide / 2, 388, name, size, anchor="middle")}</g>'
        x += wide + 10
    body = (text(56, 142, "MD++", 104, bold=True) + text(60, 206, "Read it like a page. Edit it like text.", 34, "#cfe4ff")
            + "".join(text(60, 250 + i * 31, words, 23, SOFT) for i, words in enumerate(about)) + live + chips
            + f'<g class="float"><image x="850" y="30" width="290" height="290" href="data:image/webp;base64,{icon}"/></g>')
    panel("hero", 1200, 440, "MD++: read it like a page, edit it like text", body,
          ".float{animation:f 6s ease-in-out infinite}@keyframes f{50%{transform:translateY(-9px)}}"
          f"@keyframes r{{0%{{opacity:0;transform:translateY(10px)}}3%,{turn - 3:.1f}%{{opacity:1;transform:none}}{turn:.1f}%,100%{{opacity:0;transform:translateY(-10px)}}}}"
          f".chip rect{{animation:c {len(names) * .45:.2f}s infinite;animation-delay:inherit}}@keyframes c{{0%,18%,100%{{fill:#ffffff0d;stroke:#2a3b58}}7%{{fill:#64b5ff55;stroke:#64b5ff}}}}",
          TEAL, out=out)


def numbers(data, out):
    facts = [(len(data["formats"]), "markup formats, both ways", PINK), (len(data["variants"]), "other Markdowns recognised", ORANGE),
             (data["speed"], "to open a 100 MB file*", GREEN), (data["suites"], "test suites, one drives the app", BLUE),
             (data["lines"], "lines of our own code", VIOLET), (data["commits"], "commits", TEAL)]
    body = ""
    for i, (number, words, color) in enumerate(facts):
        x, y = 24 + i % 3 * 390, 24 + i // 3 * 150
        shown = number if isinstance(number, str) else f"{number:,}"
        body += (f'<g class="n" style="animation-delay:{i * .5}s">{box(x, y, 372, 134, 18, color + "1f", color + "88")}'
                 + text(x + 26, y + 72, shown, 56, color, True) + text(x + 26, y + 108, words, 21, TEXT) + "</g>")
    count, words = f"{data['mdp']:,}", "public Markdown Plus file" + ("" if data["mdp"] == 1 else "s") + " found so far"
    body += (f'<g class="n" style="animation-delay:{len(facts) * .5}s">{box(24, 324, 1152, 104, 18, PINK + "1f", PINK + "88")}'
             + text(50, 395, count, 56, PINK, True) + text(50 + width(count, 56) * 1.1 + 24, 388, words, 26, TEXT) + "</g>")
    panel("numbers", 1200, 452, "MD++ in numbers", body, ".n rect{animation:n 6s ease-in-out infinite;animation-delay:inherit}@keyframes n{0%,30%,100%{fill-opacity:1}12%{fill-opacity:2.6;stroke-width:3}}", BLUE, out=out)


def main():
    arguments = argparse.ArgumentParser(description="Draws the README's live panels.")
    arguments.add_argument("--repo", required=True)
    arguments.add_argument("--count", required=True, type=pathlib.Path, help="the result of count_mdp.py")
    arguments.add_argument("--out", required=True, type=pathlib.Path)
    arguments = arguments.parse_args()
    data = collect(arguments.repo, arguments.count)
    arguments.out.mkdir(parents=True, exist_ok=True)
    hero(data, arguments.out)
    numbers(data, arguments.out)
    print({name: value if name != "releases" else len(value) for name, value in data.items()})


if __name__ == "__main__":
    main()
