"""Checks the guide and the README against the app's own menus, keys and command deck."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
read = lambda name: (root / name).read_text(encoding="utf-8")
window, layers, guide, readme = (read(name) for name in ("src/ui/main_window.cpp", "src/ui/command_layers.cpp", "docs/GUIDE.md", "README.md"))
plain = " ".join(guide.split())
failures = []


def check(good, message):
    if not good:
        failures.append(message)


def name(text):  # "Save &As...\tCtrl+Alt+S" in the code is "Save As" to a reader.
    return text.split("\\t")[0].replace("&", "").removesuffix("...")


# The menus: what is in each, and the keys written beside it.
items = {}  # Command: (name, keys).
menus = {}  # Menu: names.
popups = re.split(r"\bpopup\(", window)[1:]
for part in popups:
    title = re.match(r'(?:L"([^"]*)"|nullptr), ', part)
    if not title:
        continue
    names = menus.setdefault(name(title[1] or ""), [])
    for command, text in re.findall(r'\{(k\w+), L"((?:[^"\\]|\\.)*)"\}', part.split("});")[0]):
        items[command] = (name(text), text.split("\\t")[1].replace("\\\\", "\\") if "\\t" in text else "")
        names.append(name(text))
for parent, text in re.findall(r'InsertMenuW\((\w+|GetSubMenu\([^)]*\)), [^,]+, MF_BYPOSITION \| MF_POPUP, [^"]*L"([^"]*)"\)', window):
    menus["File" if "file" in parent else "Edit" if "edit" in parent else "View" if "Sub" in parent else "Format"].append(name(text))
check(len(items) > 60 and {"File", "Edit", "View", "AI", "Format", "Help"} <= menus.keys(), "the menus were not found in the code; this test needs an update")

# Do Anything has everything that the menus have, and an AI is told of the commands it can run.
finder = window.split("kExtras[] = {")[1].split("};")[0]
found = set(re.findall(r"\{(k\w+), L", finder)) | set(re.findall(r"Does\('.', L\"[^\"]+\", (k\w+)", layers.split("kRead[]")[0])) | {"kToggleView", "kConvert", "kFindAnything"}
for command, (title, keys) in items.items():
    check(command in found, f"Do Anything does not find {title}")
for command in found - items.keys():
    check(command.startswith("kLine"), f"{command} is not in a menu")
runs = set(re.findall(r'\{"(\w+)", k\w+, (?:true|false)\}', read("src/ui/main_window_ai.cpp")))
told_ai = re.search(r'"command":\{"type":"string","enum":\[([^\]]+)\]', read("src/mcp/protocol.cpp"))[1]
check(runs == set(re.findall(r'"(\w+)"', told_ai)), "the AI is told of other commands than it can run")

# The keys that work.
KEYS = {"VK_TAB": "Tab", "VK_OEM_PLUS": "+", "VK_OEM_MINUS": "-", "VK_OEM_2": "/", "VK_OEM_COMMA": ",", "VK_OEM_4": "[", "VK_OEM_6": "]", "VK_F2": "F2", "VK_F4": "F4", "VK_F6": "F6", "VK_F7": "F7", "VK_F8": "F8", "VK_OEM_5": "\\", "VK_F3": "F3", "VK_F5": "F5"}
works = {}
for table in ("kKeys", "kEditKeys"):
    body = window.split(f"ACCEL {table}[]")[1].split("};")[0]
    for flags, key, command in re.findall(r"\{([A-Z| ]+), ('.'|VK_\w+), (k\w+)\}", body):
        held = "".join(word + "+" for flag, word in (("FCONTROL", "Ctrl"), ("FALT", "Alt"), ("FSHIFT", "Shift")) if flag in flags)
        works[held + KEYS.get(key, key.strip("'"))] = command
for command, (title, keys) in items.items():
    check(not keys or keys == "Alt+F4" or works.get(keys) == command, f'the menu says {keys} for "{title}", which does something else')
for key in re.search(r'string_view\("([A-Z]+)"\)\) keys_\.push_back\(\{FCONTROL', window)[1]:
    works["Ctrl+" + key] = "the Text set's " + key

# Every "Menu > Item" in the text leads somewhere.
for file, text in (("GUIDE.md", plain), ("README.md", " ".join(readme.split()))):
    for menu, item in re.findall(r"\b(File|Edit|View|AI|Format|Help) > ([^*.,:]+)", text):
        choices = menus[menu] + menus[""]
        check(any(item.startswith(each) for each in choices), f"{file}: there is no {menu} > {item[:40]}")
listed = {each for names in menus.values() for each in names}
for item in ("Convert This File to MDP", "Clear History of This File", "Save with Encoding"):
    check(item in listed and f"**{item}**" in plain, f"GUIDE.md and the menus differ about {item}")

# Every menu command is in the guide, by its name or by its keys.
SELF_EVIDENT = {"kExit", "kReopenUtf8", "kReopenUtf16Le", "kReopenUtf16Be", "kReopenAnsi", "kEncodeUtf8", "kEncodeUtf8Bom", "kEncodeUtf16Le", "kEncodeUtf16Be",
                "kEncodeAnsi", "kEolCrLf", "kEolLf", "kEolCr", "kThemeSystem", "kThemeLight", "kThemeDark", "kAiPause", "kAiStop", "kAiNext", "kAiKeepOne",
                "kAiUndoOne", "kAiKeepAll", "kAiUndoAll", "kCheckUpdates", "kAbout", "kZoomIn", "kZoomOut", "kZoomReset", "kRunScripts"}  # The guide describes these in groups.
shortcuts = guide.split("## Shortcuts")[1].split("\n## ")[0]
for command, (title, keys) in items.items():
    check(command in SELF_EVIDENT or title.lower() in plain.lower() or (keys and f"`{keys}`" in shortcuts), f"GUIDE.md does not mention {title}")

# The table of shortcuts, both ways.
told = set(re.findall(r"`((?:Ctrl\+|Alt\+|Shift\+)*[^`]+)`", shortcuts))
for keys in told:
    check(keys in works, f"GUIDE.md: {keys} does nothing")
ALSO = {"Ctrl+Shift+Z": "Ctrl+Y"}  # A second way to the same.
for keys in works:
    check(keys in told or keys in ALSO or keys in ("Ctrl++", "Ctrl+-", "Ctrl+0"), f"GUIDE.md does not list {keys}")

# The command deck: each set's commands with their letters, in the same order.
deck = {}
for table, body in re.findall(r"LayerAction (k\w+)\[\] = \{(.*?)\n\};", layers, re.S):
    deck[table] = re.findall(r"(?:\{|Does\()'(.)', L\"([^\"]+)\"", body)
for number, title, table in re.findall(r'\{(\d), L"(\w+)", [^}]*, (k\w+)\},', layers):
    actions = deck[table]
    row = re.search(rf"\| \*\*{number} {title}\*\* \| (.*) \|", guide) or re.search(rf"\*\*{title}\*\*: (.*?)\.\n", guide, re.S)
    check(row, f"GUIDE.md has no {title} set")
    if not row:
        continue
    text = " ".join(row[1].split())
    if "Heading 1, 2, 3" in text:
        text = text.replace("Heading 1, 2, 3 (**A**, **S**, **D**)", "Heading 1 (**A**), Heading 2 (**S**), Heading 3 (**D**)")
    written = text.split(", ")
    check(len(written) == len(actions), f"GUIDE.md lists {len(written)} commands in {title}, the app has {len(actions)}")
    for (key, action), entry in zip(actions, written):
        letter = re.search(r"\(\**([A-Z])\**\)", entry) or re.search(r"\*\*(\w)\*\*", entry)
        word = re.sub(r" \(\**[A-Z]\**\)", "", entry).replace("*", "")
        check(word.lower() == action.lower() and letter and letter[1].upper() == key, f'GUIDE.md says "{entry}" where the app has {action} ({key})')

# Sizes that are named.
for source, pattern, words in (("src/ui/main_window.cpp", r"kLargeFile = (\d+) \* 1024 \* 1024", "Files over {} MB"),):
    found = re.search(pattern, read(source))
    check(found and words.format(found[1]) in plain, f"GUIDE.md should say: {words.format(found[1] if found else '?')}")

print("\n".join("FAIL " + each for each in failures) or "All passed")
sys.exit(bool(failures))
