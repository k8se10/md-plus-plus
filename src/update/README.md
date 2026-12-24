# src/update/

Updates the app, the way MW32011NCP does.

1. At the start, or with Help > Check for Updates, the app loads `versions.json`
   from this repository. `tools/gen_versions_db.py` makes that file from the
   GitHub releases and `release_policy.json`. Nothing about the user is sent.
2. If there is a newer version, it asks: install, not now, or skip this one. A
   version marked `required` for the running one installs without asking.
3. It downloads `mdpp-vN-setup.exe`, the installer, from the GitHub release and checks its size,
   GitHub's SHA-256, our own signature (`.sig`), and that the `mdpp.exe` inside is
   really version N. Anything that does not fit is thrown away.
4. The old files are renamed and the new ones put in their place, all or none.
   They run from the next start, which also deletes the old ones or finishes an
   installation that was cut off. `.ini` files are never touched.

Versions are whole numbers: 1, 2, 3. The number is `MDPP_VERSION` in `CMakeLists.txt`.
The MDP format has its own (`src/mdp/version.h`), which a release does not change.

## Releasing

Once ever: run `tools/make_signing_key.ps1`, back up the key file it names, and
commit `signing_key.h`. **While that file has no key, the app never looks for
updates.** A lost key means installed copies can never be updated again.

For each version:

1. Raise `MDPP_VERSION`, move the notes in `PATCHNOTES.md` under it, and build.
2. Run `tools/package_release.ps1`, and install the result once by hand.
3. Make a GitHub release with the tag it names and attach both files.
   `.github/workflows/versions-db.yml` then updates `versions.json`.

A new version of the MDP format is a release of its own, with the tag `mdp-vN` and the
specification attached. Don't mark it as the latest: that link is the app's download. The
updater and the README's panels only look at `vN`.

If the version fixes something critical, first add it to `release_policy.json` with
`"update": "required"` and the versions it is for.
