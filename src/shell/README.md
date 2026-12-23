# src/shell/

"Edit with MD++" in the menu that a right-click on a file opens.

- `edit_menu.cpp` becomes `mdpp-menu.dll`. It only starts `mdpp.exe --edit FILES`. It runs in
  a process of its own, never inside Explorer.
- Windows 11 shows an entry in its first menu only for an app with a package.
  `AppxManifest.xml` and `logo.png` are that package. They are put in a `menu` folder beside
  the app, and the programs stay where they are.
- `src/setup/edit_menu` adds and removes it. `tests/edit_menu_live.cpp` tries it with Windows
  itself; run it by hand.

**Signing.** Windows takes this package only with a signature from a certificate it
trusts, or on a PC in developer mode. Without either, the entry goes under "Show more
options", and MD++ says so. The updater's signing key is not such a certificate. Once
there is one: build `menu` into an `.msix` with `makeappx`, give the manifest that
certificate's subject as its `Publisher` (also in `src/setup/edit_menu.cpp`), sign it, and
add it with `AddPackageByUriAsync`.

Explorer is asked to start MD++, outside the package, so that Windows never gives it a second,
hidden set of settings.
