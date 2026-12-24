#!/usr/bin/env python3
"""Draws the README's live panels from real data: the hero, the numbers, what works, and what is going on.

Usage: GITHUB_TOKEN=... python3 tools/make_readme_live.py --repo k8se10/md-plus-plus --count mdp-count.json --out live
Needs: pip install fonttools brotli pillow, and the full history (git fetch --unshallow)

.github/workflows/readme-live.yml runs it every hour, on every release and on every push to
master. No count, date, version or status is typed in here. To change one, change its source:

  what it is            the repository's description on GitHub
  release, downloads    GitHub Releases, drafts included (they are archived releases)
  before a release      the Status badge in README.md
  commits, latest work  git history, without the bots. Changes are the "feat:" and "fix:" commits
  languages to learn    Courses() in src/learn/courses.cpp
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

from fontTools.ttLib import TTFont
from PIL import Image

from make_readme_art import BLUE, GREEN, LINE, ORANGE, PINK, ROOT, SOFT, TEAL, TEXT, VIOLET, box, panel, text, width

LONDON = ZoneInfo("Europe/London")
LETTERS = set(map(chr, TTFont(ROOT / "vendor/isotherm-sans/IsothermSans-Medium.ttf").getBestCmap()))
CODE = {".cpp", ".h", ".c", ".js", ".mjs", ".ts", ".py", ".ps1", ".cmake", ".html", ".css"}


MARKS = {"Tested": GREEN, "Partly tested": ORANGE, "Not tested": PINK, "Not built": "#8795a8"}
MADE = {"feat": "New", "fix": "Fixed"}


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
    parts = [(re.sub(r"`| \([^)]*\)", "", name), mark) for name, mark in re.findall(r"^\| ([^|]+) \| <img [^>]*alt=\"([^\"]+)\"", table, re.M)]
    marks = [mark for _, mark in parts]
    if unknown := set(marks) - set(MARKS):
        raise SystemExit(f"README.md has a status that no panel knows: {unknown}")
    log = [line.split("\t", 2) for line in git("log", "--format=%aI%x09%an%x09%s")]
    log = [(when, subject) for when, who, subject in log if "[bot]" not in who]
    changes = [(MADE[kind], words, day(when)) for when, subject in log for kind, _, words in [subject.partition(": ")] if kind in MADE]
    courses = re.findall(r"\{Subject::", find(r"Courses\(\) \{(.*?)\n\}", "src/learn/courses.cpp"))
    files = [ROOT / name for name in git("ls-files", "src", "tests", "tools") if pathlib.PurePath(name).suffix in CODE]
    data = {
        "about": about, "formats": formats, "variants": [name for name in variants if name != "GitHub"], "suites": len(suites),
        "tested": marks.count("Tested"), "parts": len(marks), "board": parts, "commits": len(log), "last": max(day(when) for when, _ in log),
        "days": [day(when) for when, _ in log], "changes": changes[:4], "courses": len(courses),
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

    # mdp-v1 and the like are releases of the format, with nothing to install.
    app = [each for each in data["releases"] if re.fullmatch(r"v\d+", each["tag_name"])]
    public = [each for each in app if not each["draft"]]
    facts = [f"{many(data['commits'], 'commit')}, the latest {ago(data['last'])}",
             f"{many(data['suites'], 'test suite')}, {data['tested']} of {data['parts']} parts fully tested"]
    if public:
        newest = max(public, key=lambda each: each["published_at"])
        got = sum(asset["download_count"] for each in app for asset in each["assets"])
        facts = [f"{newest['tag_name']}, released {ago(day(newest['published_at']))}",
                 f"{many(got, 'download')} across {many(len(app), 'release')}", *facts]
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
             (data["lines"], "lines of our own code", VIOLET), (data["courses"], "languages to learn in it", TEAL)]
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


def cut(words, size, room):
    """Whole words only, with an ellipsis if some had to go."""
    if width(known(words), size) <= room:
        return known(words)
    kept = known(words).split()
    while kept and width(" ".join(kept).rstrip(",;:") + "…", size) > room:
        kept.pop()
    return " ".join(kept).rstrip(",;:") + "…"


def known(words):
    """Commit messages may hold letters that the font lacks."""
    return "".join(c if c in LETTERS else " " for c in words)


def sign(x, y, mark, color):
    inside = {"Tested": '<path d="M-6 0L-2 5L7 -5"/>', "Partly tested": '<path d="M-6 0H6"/>', "Not tested": '<path d="M0 -6V1M0 5V6"/>', "Not built": '<path d="M-5 -5L5 5M5 -5L-5 5"/>'}[mark]
    return (f'<g transform="translate({x} {y})" fill="none" stroke="#0a1120" stroke-width="3" stroke-linecap="round" stroke-linejoin="round">'
            f'<circle r="13" fill="{color}" stroke="none"/>{inside}</g>')


def works(data, out):
    """Every row of the README's table, with a sign of its own for each status, so colour is never the only clue."""
    board, rows = data["board"], (len(data["board"]) + 1) // 2
    counts = [(mark, sum(status == mark for _, status in board)) for mark in MARKS]
    counts = [(mark, count) for mark, count in counts if count]
    body, x, gap = "", 48, 4
    for i, (mark, count) in enumerate(counts):  # The bar, then its key.
        wide = (1104 - gap * (len(counts) - 1)) * count / len(board)
        body += f'<rect class="w" style="animation-delay:{i * .6}s" x="{x:.1f}" y="118" width="{wide:.1f}" height="16" rx="5" fill="{MARKS[mark]}"/>'
        x += wide + gap
    x = 48
    for mark, count in counts:
        words = f"{count} {mark.lower()}"
        body += sign(x + 13, 164, mark, MARKS[mark]) + text(x + 36, 171, words, 20, TEXT)
        x += 36 + width(words, 20) + 40
    for i, (name, mark) in enumerate(board):
        x, y = 48 + i // rows * 562, 200 + i % rows * 46
        body += box(x, y, 542, 38, 10, "#ffffff0a", LINE) + sign(x + 24, y + 19, mark, MARKS[mark]) + text(x + 50, y + 26, cut(name, 18, 474), 18, TEXT)
    panel("works", 1200, 200 + rows * 46 + 22, "What works, from the table below", body,
          ".w{animation:w 6s ease-in-out infinite}@keyframes w{0%,24%,100%{opacity:1}10%{opacity:.55}}",
          GREEN, "What works right now", "Drawn from the table below.", out=out)


def activity(data, out):
    """Commits on each of the last 14 days, and the latest changes in their own words."""
    today = dt.datetime.now(LONDON).date()
    days = [today - dt.timedelta(back) for back in range(13, -1, -1)]
    counts = [data["days"].count(each) for each in days]
    most, busiest = max(counts), max(range(14), key=lambda i: counts[i])
    body = text(48, 146, f"{many(sum(counts), 'commit')} in 14 days", 24, bold=True) + f'<path d="M48 352H528" stroke="{LINE}" stroke-width="2"/>'
    for i, (each, count) in enumerate(zip(days, counts)):
        x, high = 50 + i * 34.4, 150 * count / most if most else 0
        if count:
            high = max(high, 6)
            body += f'<path class="bar" style="animation-delay:{i * .05:.2f}s" d="M{x:.1f} 351V{351 - high + 4:.1f}q0 -4 4 -4h16q4 0 4 4V351Z" fill="{BLUE}"/>'
        if count and i in (busiest, 13):
            body += text(x + 12, 340 - high, str(count), 18, bold=True, anchor="middle")
        if i in (0, 13):
            body += text(48 if i == 0 else 528, 380, "today" if i == 13 else f"{each.day} {each:%b}", 17, SOFT, anchor="start" if i == 0 else "end")
    body += text(588, 146, "Latest changes", 24, bold=True)
    for i, (made, words, when) in enumerate(data["changes"]):
        y, color = 166 + i * 54, GREEN if made == "New" else ORANGE
        body += (f'<g class="late" style="animation-delay:{i * 1.5}s">{box(588, y, 564, 46, 12, "#ffffff0a", LINE)}</g>' + box(598, y + 9, 66, 28, 14, color, color) + text(631, y + 29, made, 16, "#0a1120", True, "middle")
                 + text(678, y + 30, cut(words, 18, 462), 18))
    panel("activity", 1200, 408, "What is going on: commits on each of the last 14 days, and the latest changes", body,
          ".bar{animation:u 1s cubic-bezier(.2,.9,.3,1) both;transform-origin:0 351px}@keyframes u{from{transform:scaleY(0)}}"
          ".late rect{animation:t 6s infinite;animation-delay:inherit}@keyframes t{0%,28%,100%{stroke-opacity:1;stroke-width:1}10%{stroke:#64b5ff;stroke-width:3}}",
          BLUE, "Going on now", "Straight from the project's history.", out=out)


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
    works(data, arguments.out)
    activity(data, arguments.out)
    print({name: value if name != "releases" else len(value) for name, value in data.items()})


if __name__ == "__main__":
    main()
