# src/

| Folder | What it does | Needs a window | Licence |
|---|---|---|---|
| [`ui`](ui/README.md) | The app: window, glass, command deck, View mode, dialogs | Yes | App |
| [`editor`](editor/README.md) | Scintilla, opening and saving, formatting commands | Only `editor_view` | App |
| [`history`](history/README.md) | Versions and crash recovery | No | App |
| [`convert`](convert/README.md) | Every other format to and from MDP | No | App, but `mdp_to_markdown` is MIT |
| [`learn`](learn/README.md) | The lessons, and how they are checked | No | App |
| [`mdp`](mdp/README.md) | Packed files and document types | No | MIT |
| [`markdown`](markdown/README.md) | Markdown to HTML | No | MIT |
| [`markup`](markup/README.md) | Reads BBCode, Textile, MediaWiki, reStructuredText and XML into MDP | No | MIT |
| [`library`](library/README.md) | MDP to safe HTML, with a C interface | No | MIT |
| [`web`](web/README.md) | The MDP core for browsers | No | MIT |
| [`mcp`](mcp/README.md) | Live editing with an AI | No | App |
| [`update`](update/README.md) | New versions | No | App |
| [`setup`](setup/README.md) | The installer and uninstaller | Only `main.cpp` | App |
| [`shell`](shell/README.md) | "Edit with MD++" in Windows 11's right-click menu | No | App |
| [`platform`](platform/README.md) | Small Windows helpers | No | App |
| `tools` | The command-line programs `mdp2md` and `mdpp-mcp` | No | App |

"App" means the source-available [`LICENSE`](../LICENSE).

- Only `ui` knows about the window. Nothing else may include from it.
- The MIT folders must not include app code, so that others can use them alone.
- `mdp`, `markdown`, `markup`, `library` and `mdp_to_markdown` use nothing from Windows: the same code runs
  in browsers.
- All file content is untrusted, whoever it comes from.
