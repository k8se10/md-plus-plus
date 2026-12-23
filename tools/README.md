# tools/

| Script | What it does |
|---|---|
| `package_release.ps1` | Names and signs the installer for a release |
| `make_signing_key.ps1` | Makes the signing key, once ever. Back the key up |
| `gen_versions_db.py` | Writes `versions.json`, which the updater reads. GitHub runs it |
| `make_payload.cmake` | Packs the app into the installer. The build runs it |
| `make_icons.py` | Makes the app and document icons from `assets/icon-source.png` |
| `make_readme_art.py` | Draws the README's animated panels into `assets/readme/` |
| `make_readme_live.py` | Draws the README's hero and numbers from real data. GitHub runs it every hour and publishes them to the `readme-live` branch |

[How to release a version](../src/update/README.md#releasing). The Python scripts name
the packages they need at the top. The `app-*.png` pictures in `assets/readme/` are of the
real app; take new ones when its look changes.
