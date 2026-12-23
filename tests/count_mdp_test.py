"""Tests tools/count_mdp.py without a network."""
import json
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import count_mdp as tool

failures = 0


def equal(name, got, want):
    global failures
    if got != want:
        failures += 1
        print(f"FAIL {name}: {got!r}, not {want!r}")


MDP = b"<!--mdp-type mdp=1-->\n\n# Hi\n"
OTHER = b"integrator = md\nnsteps = 5000\n"  # What most .mdp files are.
RAW, TREE = "https://raw.githubusercontent.com/", "https://api.github.com/repos/a/b/git/trees/HEAD?recursive=1"
SITE = "https://e.com/docs/"
PLACES = ["github:a/b", SITE, "https://e.com/one.mdp"]


def web(pages, down=()):
    def get(url, most):
        url = "search" if "/search/code" in url else url
        if url in down or "everything" in down:
            raise tool.Unavailable(url)
        if url not in pages:
            raise tool.Gone(url)
        page = pages[url]
        return (page if isinstance(page, bytes) else json.dumps(page).encode())[:most]
    return get


def total(pages, before=None, down=(), places=PLACES):
    counter = tool.Counter(web(pages, down), (before or {}).get("files", {}))
    files = {place: counter.place(place) for place in places}
    files["search"] = counter.search()
    return tool.result(files, before or {}, "2026-12-23")


def blob(path, data):
    return {"type": "blob", "path": path, "sha": tool.checksum(data)}


def hit(repository, path, data):
    return {"repository": {"full_name": repository}, "path": path, "sha": tool.checksum(data)}


def found(*items, incomplete=False):
    return {"total_count": len(items), "incomplete_results": incomplete, "items": list(items)}


equal("Git's checksum", tool.checksum(b"hello\n"), "ce013625030ba8dba906f756967f9e9ca394464a")
for name, data, want in (("ours", MDP, True), ("with a type", b"\xef\xbb\xbf<!--mdp-type webpage mdp=1-->", True),
                         ("in an INI file", b"; <!--mdp-type config lang=ini mdp=2-->", True), ("another program's", OTHER, False),
                         ("no version", b"<!--mdp-type text-->", False), ("too far down", b" " * 3000 + MDP, False), ("empty", b"", False)):
    equal(name, tool.is_mdp(data), want)

one, two, new, site = MDP, MDP + b"2", MDP + b"new", MDP + b"site"
pages = {
    TREE: {"tree": [blob("one.mdp", one), blob("copy of one.mdp", one), blob("run.mdp", OTHER), blob("x.md", one), blob("Two.MDP", two)]},
    RAW + "a/b/HEAD/one.mdp": one, RAW + "a/b/HEAD/copy%20of%20one.mdp": one, RAW + "a/b/HEAD/run.mdp": OTHER, RAW + "a/b/HEAD/Two.MDP": two,
    "search": found(hit("a/b", "one.mdp", one), hit("c/d", "new.mdp", new), hit("c/d", "only talks about mdp-type.mdp", OTHER), hit("gone/x", "y.mdp", MDP + b"y")),
    RAW + "c/d/HEAD/new.mdp": new, RAW + "c/d/HEAD/only%20talks%20about%20mdp-type.mdp": OTHER,
    SITE: b"<a href='a.mdp'>A</a> <a href='a.mdp#x'> <a href='dead.mdp'> <a href='https://o.org/b.mdp'> <a href='c.html'> <a href='https://[bad'>",
    SITE + "a.mdp": site, "https://e.com/one.mdp": site,
}
now = total(pages)
equal("each file once", now["total"], 4)
equal("a dead link does no harm", now["files"][SITE], {SITE + "a.mdp": tool.checksum(site)})

# Trouble is not a loss, and never counts anything twice.
equal("nothing answers", total(pages, now, ["everything"]), now)
equal("one place is down", total(pages, now, [TREE]), now)
equal("half a search", total(dict(pages, search=found(incomplete=True)), now)["total"], 4)
equal("no JSON", total(dict(pages, search=b"<html>"), now)["total"], 4)
edited = {**pages, "search": found(incomplete=True), RAW + "c/d/HEAD/new.mdp": MDP + b"edited"}
equal("an edited file is still one", total(edited, now)["total"], 4)
moved = {**pages, "search": found(incomplete=True), RAW + "c/d/HEAD/new.mdp": two}
equal("a file that became a copy", total(moved, now)["total"], 3)
deleted = {url: page for url, page in pages.items() if "new.mdp" not in url}
equal("a deleted file, half a search", total(dict(deleted, search=found(incomplete=True)), now)["total"], 3)
equal("really gone", total(dict(pages, search=found()), now)["total"], 3)
equal("a deleted repository", total({url: page for url, page in pages.items() if url != TREE and "/a/b/" not in url}, now)["total"], 2)
equal("a place leaves the list", total(dict(pages, search=found()), now, places=PLACES[1:])["total"], 1)

history = now["history"]
equal("history starts", history, [{"date": "2026-12-23", "total": 4}])
equal("a quiet day changes nothing", tool.result(now["files"], now, "2026-12-24"), now)
equal("a new day", tool.result({}, now, "2026-12-24")["history"], [*history, {"date": "2026-12-24", "total": 0}])
equal("twice in a day", tool.result({}, now, "2026-12-23")["history"], [{"date": "2026-12-23", "total": 0}])

equal("places", tool.read_places("# github:x/y\n\ngithub:a/b\nhttps://e.com/#x\ngithub:a/b\n"), ["github:a/b", "https://e.com/#x"])
tool.socket.getaddrinfo = lambda host, port: [(0, 0, 0, "", ("10.0.0.1", port))]  # As on GitHub's machines.
tool.check_address("https://api.github.com/x")
for bad in ("http://api.github.com/", "https://api.github.com:444/", "https://x@api.github.com/", "https://e.com/", "http://e.com/", "file:///etc/passwd", "https://127.0.0.1/a.mdp", "https://[::1]/", "https://10.0.0.1/", "https://[bad"):
    try:
        tool.check_address(bad)
        equal("refused", bad, None)
    except tool.Unavailable:
        pass

print(f"{failures} failure(s)" if failures else "All passed")
sys.exit(1 if failures else 0)
