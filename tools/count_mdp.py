#!/usr/bin/env python3
"""Counts the public .mdp files it can find, for the README's numbers and for widgets.

Many other programs use the ending .mdp, so a file only counts if its start says that it
is Markdown Plus: <!--mdp-type ... mdp=1-->. Identical copies count once. It looks in

- the repositories and websites listed in docs/mdp-places.txt, which anyone may join, and
- GitHub's code search, which does not know every repository.

So the number is "at least this many". MD++ and the renderer report nothing: nobody's
reading or writing is tracked.

.github/workflows/readme-live.yml runs this and publishes the result, mdp-count.json, to
the readme-live branch. The last result is read back in, so that a place that does not
answer keeps the files it had.

Usage: GITHUB_TOKEN=... python3 tools/count_mdp.py --places docs/mdp-places.txt --before old.json --out mdp-count.json
"""
import argparse
import datetime
import hashlib
import html.parser
import ipaddress
import json
import os
import pathlib
import re
import socket
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

SAYS_SO = re.compile(rb"<!--mdp-type\b[^>\r\n]*\bmdp=\d+[^>\r\n]*-->")
REPOSITORY = re.compile(r"github:([\w.-]+/[\w.-]+)")
START = 2048  # Bytes. The type line is at the start of a file.
MOST_BYTES = 20_000_000
MOST_LINKS = 500
PAGE = 100
MOST_RESULTS = 1000  # GitHub gives no more than this for one search.
SEARCH_PAUSE = 7  # Seconds. Ten searches a minute are allowed.
BUSY_PAUSE = 65  # Seconds, when GitHub says that it was asked too often.
# GitHub's own machines, where this runs, may reach these at an internal address.
GITHUB = {"api.github.com", "raw.githubusercontent.com"}


class Unavailable(Exception):
    """A place could not be asked, which says nothing about what is there."""


class Gone(Unavailable):
    """The place answered that there is no such thing."""


def check_address(url):
    """Only public websites, also after a redirect."""
    try:
        parts = urllib.parse.urlsplit(url)
        if parts.scheme != "https" or not parts.hostname:
            raise ValueError("not an https address")
        if parts.netloc in GITHUB:
            return
        found = socket.getaddrinfo(parts.hostname, parts.port or 443)
        if not all(ipaddress.ip_address(entry[4][0]).is_global for entry in found):
            raise ValueError("not a public address")
    except (OSError, ValueError) as error:
        raise Unavailable(f"{url}: {error}") from None


class Redirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, file, code, message, headers, url):
        check_address(url)
        return super().redirect_request(request, file, code, message, headers, url)


def fetch(url, token, most, again=True):
    check_address(url)
    request = urllib.request.Request(url, headers={"User-Agent": "mdp-count"})
    if token and url.startswith("https://api.github.com/"):
        request.add_unredirected_header("Authorization", f"Bearer {token}")
    try:
        with urllib.request.build_opener(Redirects).open(request, timeout=30) as response:
            return response.read(most)
    except urllib.error.HTTPError as error:
        if error.code == 429 and again and url.startswith("https://api.github.com/"):
            time.sleep(BUSY_PAUSE)
            return fetch(url, token, most, again=False)
        raise (Gone if error.code in (404, 410) else Unavailable)(f"{url}: {error}") from None
    except (OSError, ValueError) as error:
        raise Unavailable(f"{url}: {error}") from None


def is_mdp(data):
    return SAYS_SO.search(data[:START]) is not None


def checksum(data):
    """The same one that Git and GitHub use, so copies are known wherever they are."""
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


class Links(html.parser.HTMLParser):
    def __init__(self):
        super().__init__()
        self.found = []

    def handle_starttag(self, tag, attributes):
        self.found += [value for name, value in attributes if name in ("href", "src") and value]


def files_linked(address, page):
    """The .mdp files on the same site that a page links to."""
    links, files = Links(), set()
    links.feed(page.decode("utf-8", "replace"))
    for link in links.found:
        try:
            url = urllib.parse.urldefrag(urllib.parse.urljoin(address, link))[0]
            parts = urllib.parse.urlsplit(url)
        except ValueError:
            continue
        if parts.netloc == urllib.parse.urlsplit(address).netloc and parts.path.lower().endswith(".mdp"):
            files.add(url)
    return sorted(files)[:MOST_LINKS]


class Counter:
    """Each way of looking returns {address of a file: its checksum}.

    get(url, most) returns bytes, or raises Unavailable. before is the last result's "files".
    """

    def __init__(self, get, before, pause=lambda: None):
        self.get, self.before, self.pause = get, before, pause
        self.known = {each for files in before.values() for each in files.values()}
        self.problems = []

    def _json(self, url):
        try:
            return json.loads(self.get(url, MOST_BYTES))
        except ValueError:
            raise Unavailable(f"{url}: no JSON") from None

    def _in_repository(self, repository, path, sha, sure):
        # HEAD is the default branch, whatever its name.
        url = f"https://raw.githubusercontent.com/{repository}/HEAD/{urllib.parse.quote(path)}"
        # When the file is sure to be there, one seen before needs no second look.
        return {url: sha} if sure and sha in self.known or is_mdp(self.get(url, START)) else {}

    def _file(self, url):
        data = self.get(url, MOST_BYTES)
        return {url: checksum(data)} if is_mdp(data) else {}

    def repository(self, name):
        files = {}
        for each in self._json(f"https://api.github.com/repos/{name}/git/trees/HEAD?recursive=1").get("tree", []):
            if each["type"] == "blob" and each["path"].lower().endswith(".mdp"):
                files |= self._in_repository(name, each["path"], each["sha"], sure=True)
        return files

    def website(self, address):
        if urllib.parse.urlsplit(address).path.lower().endswith(".mdp"):
            return self._file(address)
        files = {}
        for url in files_linked(address, self.get(address, MOST_BYTES)):
            try:
                files |= self._file(url)
            except Gone:
                pass  # A dead link.
        return files

    def _search(self, files):
        """Adds to files. Returns whether that is all there is."""
        complete = True
        query = urllib.parse.quote('"mdp-type" extension:mdp')
        for page in range(1, MOST_RESULTS // PAGE + 1):
            answer = self._json(f"https://api.github.com/search/code?q={query}&per_page={PAGE}&page={page}")
            complete = complete and not answer.get("incomplete_results", True) and answer.get("total_count", 0) <= MOST_RESULTS
            for each in answer.get("items", []):
                try:
                    files |= self._in_repository(each["repository"]["full_name"], each["path"], each["sha"], sure=False)
                except Gone:
                    pass
                except Unavailable as error:
                    complete = False
                    self.problems.append(str(error))
            if len(answer.get("items", [])) < PAGE:
                break
            self.pause()
        return complete

    def search(self):
        files = {}
        try:
            complete = self._search(files)
        except Unavailable as error:
            self.problems.append(str(error))
            complete = False
        if not complete:  # Files found before may only be missing from the answer, so look at each.
            for url, sha in self.before.get("search", {}).items():
                if url in files:
                    continue
                try:
                    files |= self._file(url)
                except Gone:
                    pass
                except Unavailable:
                    files[url] = sha
        return files

    def place(self, place):
        repository = REPOSITORY.fullmatch(place)
        try:
            return self.repository(repository[1]) if repository else self.website(place)
        except Unavailable as error:
            self.problems.append(str(error))
            return {} if isinstance(error, Gone) else self.before.get(place, {})


def read_places(text):
    lines = [line.strip() for line in text.splitlines()]
    places = list(dict.fromkeys(line for line in lines if line and not line.startswith("#")))
    for place in places:
        if not REPOSITORY.fullmatch(place) and not place.startswith("https://"):
            sys.exit(f"mdp-places.txt: '{place}' is neither github:owner/name nor an https address")
    return places


def result(files, before, today):
    """The history only grows when the total changes, so a quiet hour changes nothing."""
    total = len({sha for found in files.values() for sha in found.values()})
    history = list(before.get("history", []))
    if not history or history[-1]["total"] != total:
        history = [each for each in history if each["date"] != today] + [{"date": today, "total": total}]
    return {"schema": 1, "about": "Public Markdown Plus files found by tools/count_mdp.py. There are at least this many.",
            "total": total, "history": history, "files": files}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--places", required=True, type=pathlib.Path)
    parser.add_argument("--before", type=pathlib.Path, help="the last result, if there is one")
    parser.add_argument("--out", required=True, type=pathlib.Path)
    arguments = parser.parse_args()
    places = read_places(arguments.places.read_text(encoding="utf-8"))
    before = json.loads(arguments.before.read_text(encoding="utf-8")) if arguments.before else {}
    token = os.environ.get("GITHUB_TOKEN", "")
    counter = Counter(lambda url, most: fetch(url, token, most), before.get("files", {}), lambda: time.sleep(SEARCH_PAUSE))
    files = {place: counter.place(place) for place in places}
    files["search"] = counter.search()
    for problem in counter.problems:
        print("note:", problem, file=sys.stderr)
    now = result(files, before, datetime.datetime.now(datetime.timezone.utc).date().isoformat())
    arguments.out.parent.mkdir(parents=True, exist_ok=True)
    arguments.out.write_text(json.dumps(now, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"at least {now['total']} public .mdp files")


if __name__ == "__main__":
    main()
