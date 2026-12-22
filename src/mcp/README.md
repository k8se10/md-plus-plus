# Live editing with an AI (MCP)

An AI application starts `mdpp-mcp.exe`, which talks to the open MD++ window.
The user and the AI then edit the same documents at the same time.

- `json`: a small JSON reader and writer.
- `protocol`: the Model Context Protocol, without input or output. Speaks
  2026-07-28 and the four older versions that begin with a handshake. The rules
  and the tool list every AI receives are here.
- `pipe`: the private connection to the app. Only this Windows user can open it,
  never another computer, and it exists only while AI > Let AI Apps Connect is on.
- `../tools/mdpp_mcp.cpp`: the program itself.
- `../editor/change_set`: what the AI wrote and what stood there before.
- `../ui/main_window_ai.cpp`: carries out the tools; the bar for the user.

## Rules the app enforces

- Off until switched on, and each document needs its own yes. A yes lasts until
  the tab closes or the user presses Stop. Documents the AI starts are allowed.
- An edit must match exactly one place. Nothing is guessed.
- Allowing AI in another format first asks the keep-or-expand question.
- Text the user types is theirs, even inside the AI's: undoing the AI keeps it.
- Nothing opens, closes or switches while the user is typing.
- No tool can switch AI access on, close documents, exit or clear history.
- Requests wait while the app has a question open, and lapse after ten seconds.

## Tokens

Seven tools, plain-text answers. A long document answers `read` with its outline;
an edit answers "Done." plus only what the user changed meanwhile, so there is
nothing to read again. `tests/mcp_test.cpp` limits the size of the tool list and
the rules. Raise a limit only on purpose.

## Connecting

AI > How to Connect an AI App shows the program's path. For Claude Code:

    claude mcp add mdpp -- "C:\path\to\mdpp-mcp.exe"
