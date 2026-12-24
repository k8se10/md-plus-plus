# tools/

| Script | What it does |
|---|---|
| `package_release.ps1` | Names and signs the installer for a release |
| `make_signing_key.ps1` | Makes the signing key, once ever. Back the key up |
| `gen_versions_db.py` | Writes `versions.json`, which the updater reads. GitHub runs it |
| `make_payload.cmake` | Packs the app into the installer. The build runs it |
| `make_icons.py` | Makes the app and document icons from `assets/icon-source.png` |
| `make_readme_art.py` | Draws the README's animated panels into `assets/readme/` |
| `make_readme_live.py` | Draws the README's live panels from real data: the hero, the numbers, what works, and what is going on. GitHub runs it every hour and publishes them to the `readme-live` branch |
| `count_mdp.py` | Counts public `.mdp` files, from [`docs/mdp-places.txt`](../docs/mdp-places.txt) and GitHub's search. Runs with the panels |

So far GitHub's search refuses the hourly job with "too many requests" (HTTP 429), so new files
are only found through the list. The job's log says so each time.

Widgets can read the count from
`https://raw.githubusercontent.com/k8se10/md-plus-plus/readme-live/mdp-count.json`: `total`
is the number now, `history` has each day it changed.

[How to release a version](../src/update/README.md#releasing). The Python scripts name
the packages they need at the top. The `app-*.png` pictures in `assets/readme/` are of the
real app; take new ones when its look changes.
