"""Draws the README's animated panels into assets/readme/.

Usage: python tools/make_readme_art.py      Needs: pip install fonttools brotli

The hero and the numbers are live: make_readme_live.py draws those from real data, and
GitHub runs it. Nothing drawn here may hold a count, a date, a version or a status.

GitHub shows an SVG as a picture, so each one carries its own letters: a cut of
Isotherm Sans with only the characters it uses. Every panel must read well with its
animation off, which is also how it looks to someone who asks for less motion.
"""
import base64
import html
import io
import pathlib
import re

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets/readme"
FONTS = {800: "ExtraBold", 500: "Medium"}
TEXT, SOFT, LINE = "#eef3fa", "#a9b6ca", "#2a3b58"
BLUE, TEAL, VIOLET, ORANGE, GREEN, PINK = "#64b5ff", "#3ddcc8", "#c79bff", "#ffb067", "#7bd88f", "#ff8fb8"
FORMATS = [("Word", BLUE), ("OpenOffice", TEAL), ("HTML", ORANGE), ("BBCode", PINK), ("Textile", "#ffd479"), ("MediaWiki", GREEN), ("reStructuredText", BLUE), ("RTF", VIOLET), ("XML", GREEN)]


def font(weight, characters):
    options = subset.Options(flavor="woff2", layout_features=["kern"], name_IDs=[], notdef_outline=True, hinting=False)
    face = TTFont(ROOT / f"vendor/isotherm-sans/IsothermSans-{FONTS[weight]}.ttf", recalcTimestamp=False)  # The same panel every time.
    cutter = subset.Subsetter(options)
    cutter.populate(text=characters)
    cutter.subset(face)
    face.flavor = "woff2"
    data = io.BytesIO()
    face.save(data)
    return (f"@font-face{{font-family:Iso;font-weight:{weight};font-display:swap;"
            f"src:url(data:font/woff2;base64,{base64.b64encode(data.getvalue()).decode()}) format('woff2')}}")


def width(words, size, weight=500, faces={}):
    if weight not in faces:
        face = TTFont(ROOT / f"vendor/isotherm-sans/IsothermSans-{FONTS[weight]}.ttf")
        faces[weight] = face.getBestCmap(), face["hmtx"], face["head"].unitsPerEm
    names, advances, em = faces[weight]
    return sum(advances[names[ord(c)]][0] for c in words) * size / em


def text(x, y, words, size=20, color=TEXT, bold=False, anchor="start", more=""):
    kind = "b" if bold else "t"
    return f'<text x="{x}" y="{y}" class="{kind}" font-size="{size}" fill="{color}" text-anchor="{anchor}" {more}>{html.escape(words)}</text>'


def code(x, y, words, size=19, color=SOFT):
    return f'<text x="{x}" y="{y}" class="c" font-size="{size}" fill="{color}" xml:space="preserve">{html.escape(words)}</text>'


def box(x, y, w, h, r=14, fill="#ffffff0d", stroke=LINE, more=""):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" {more}/>'


def panel(name, w, h, title, body, style="", accent=BLUE, heading=None, below=None, out=OUT):
    top = "".join([text(48, 62, heading, 34, bold=True) if heading else "", text(48, 95, below, 20, SOFT) if below else ""])
    body = top + body
    letters = {"b": set(" "), "t": set(" ")}
    for kind, inside in re.findall(r'<text [^>]*class="([bt])"[^>]*>(.*?)</text>', body, re.S):
        letters[kind] |= set(html.unescape(re.sub(r"<[^>]+>", "", inside)))
    letters["b"] |= set(html.unescape("".join(re.findall(r'<tspan class="b">(.*?)</tspan>', body))))
    faces = "".join(font(weight, "".join(sorted(letters[kind]))) for weight, kind in ((800, "b"), (500, "t")) if len(letters[kind]) > 1)
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img"><title>{html.escape(title)}</title>'
           f"<style>{faces}.b{{font-family:Iso,'Segoe UI',sans-serif;font-weight:800}}.t{{font-family:Iso,'Segoe UI',sans-serif;font-weight:500}}"
           f".c{{font-family:Consolas,Menlo,'DejaVu Sans Mono',monospace}}{style}"
           "@media(prefers-reduced-motion:reduce){*{animation:none!important}}</style>"
           f'<defs><clipPath id="edge"><rect x="1" y="1" width="{w - 2}" height="{h - 2}" rx="22"/></clipPath>'
           f'<radialGradient id="glow1"><stop stop-color="{accent}" stop-opacity=".30"/><stop offset="1" stop-color="{accent}" stop-opacity="0"/></radialGradient>'
           '<radialGradient id="glow2"><stop stop-color="#1f6fd6" stop-opacity=".34"/><stop offset="1" stop-color="#1f6fd6" stop-opacity="0"/></radialGradient>'
           '<linearGradient id="shine" x2="0" y2="1"><stop stop-color="#fff" stop-opacity=".10"/><stop offset=".3" stop-color="#fff" stop-opacity="0"/></linearGradient></defs>'
           f'<g clip-path="url(#edge)"><rect width="{w}" height="{h}" fill="#0a1120"/>'
           f'<ellipse cx="{w * .86}" cy="0" rx="{w * .42}" ry="{h * .95}" fill="url(#glow1)"/><ellipse cx="0" cy="{h}" rx="{w * .45}" ry="{h * .8}" fill="url(#glow2)"/>'
           f'<rect width="{w}" height="{h}" fill="url(#shine)"/>{body}</g>'
           f'<rect x="1" y="1" width="{w - 2}" height="{h - 2}" rx="22" fill="none" stroke="#8fbfff" stroke-opacity=".28" stroke-width="2"/></svg>\n')
    (out / f"{name}.svg").write_text(svg, encoding="utf-8", newline="\n")
    print(f"{name}.svg {len(svg) // 1024} KB")


def tiles():
    icons = {
        "page": '<rect x="8" y="4" width="80" height="92" rx="10"/><path d="M24 28H60M24 48H72M24 64H72M24 80H52"/>',
        "file": '<path d="M12 14a10 10 0 0 1 10-10H60L86 30V86a10 10 0 0 1-10 10H22a10 10 0 0 1-10-10Z"/><path d="M58 4V32H86"/><circle cx="34" cy="50" r="8"/><path d="M24 82L44 62L56 74L64 66L76 80"/>',
        "back": '<path d="M12 50a38 38 0 1 1 12 28"/><path d="M8 26L12 52L36 46"/><path d="M50 28V52L66 62"/>',
        "say": '<rect x="4" y="20" width="92" height="60" rx="14"/><path d="M38 34L26 66"/><path class="spark" d="M52 36V64"/>',
        "learn": '<path d="M4 36L50 16L96 36L50 56Z"/><path d="M22 46V70C34 84 66 84 78 70V46"/><path class="spark" d="M96 36V66"/>',
        "live": '<path d="M8 86L16 62L62 16L82 36L36 82Z"/><path class="spark" d="M78 60V84M66 72H90"/>',
    }
    for name, title, one, two, accent, icon in (
            ("tile-view", "Opens as a page", "Rendered the way GitHub does.", "Ctrl+E when you want to write.", BLUE, "page"),
            ("tile-mdp", "One file, everything", "Style, motion, data and files,", "still plain text.", TEAL, "file"),
            ("tile-quick", "Say it, and it's there", "Type / and what you want.", "No syntax to know.", GREEN, "say"),
            ("tile-learn", "Learn by writing", "HTML, CSS, JSON and more,", "one small step at a time.", PINK, "learn"),
            ("tile-history", "Work that comes back", "After a crash, or a change of mind.", "Even just one part of it.", VIOLET, "back"),
            ("tile-ai", "Write with an AI, live", "See each change as it is made.", "Keep it or undo it.", ORANGE, "live")):
        body = (text(36, 118, title, 38, bold=True) + text(36, 168, one, 25, SOFT) + text(36, 202, two, 25, SOFT)
                + f'<rect x="36" y="44" width="64" height="8" rx="4" fill="{accent}"/>'
                + f'<g class="i" transform="translate(478 26) scale(.78)" fill="none" stroke="{accent}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round">{icons[icon]}</g>')
        panel(name, 590, 240, title, body, ".i>*{animation:d 5s ease-in-out infinite}.i>*:nth-child(2){animation-delay:.4s}.i>*:nth-child(3){animation-delay:.8s}@keyframes d{50%{transform:translateY(-7px)}}.i .spark{animation:z 1.6s ease-in-out infinite}@keyframes z{50%{opacity:.25}}", accent)


def view():
    raw = [("# Night walk", BLUE), ("", ""), ("The light came at **04:12**, first", SOFT), ("<!--mdp color=green-->green<!--/mdp-->, then all of it.", SOFT), ("", ""),
           ("- [x] Flask", SOFT), ("- [ ] Warmer gloves", SOFT), ("", ""), ("> [!TIP]", GREEN), ("> Look up.", SOFT)]
    body = box(48, 122, 542, 304, 16, "#0b1322") + "".join(code(70, 162 + i * 27, words, 16, color) for i, (words, color) in enumerate(raw) if words)
    x = 640
    body += (box(610, 122, 542, 304, 16, "#0d1626") + text(x, 172, "Night walk", 34, bold=True) + f'<path d="M{x} 188H1124" stroke="#2a3b58" stroke-width="2"/>'
             + f'<text x="{x}" y="222" class="t" font-size="20" fill="{TEXT}">The light came at <tspan class="b">04:12</tspan>, first <tspan fill="{GREEN}">green</tspan>, then all of it.</text>'
             + f'<rect x="{x}" y="246" width="19" height="19" rx="5" fill="{BLUE}"/><path d="M{x + 5} 256L{x + 9} 260L{x + 15} 251" fill="none" stroke="#05203a" stroke-width="3"/>' + text(x + 32, 263, "Flask", 21)
             + f'<rect x="{x + 1}" y="279" width="17" height="17" rx="5" fill="none" stroke="{SOFT}" stroke-width="2"/>' + text(x + 32, 295, "Warmer gloves", 21)
             + f'<rect x="{x}" y="326" width="5" height="68" rx="2" fill="{GREEN}"/>' + text(x + 22, 352, "Tip", 20, GREEN, True) + text(x + 22, 384, "Look up.", 21))
    body += (box(940, 40, 212, 48, 24, "#ffffff12") + f'<rect class="on" x="944" y="44" width="102" height="40" rx="20" fill="{BLUE}" fill-opacity=".45"/>'
             + text(995, 71, "View", 20, bold=True, anchor="middle") + text(1098, 71, "Edit", 20, bold=True, anchor="middle")
             + f'<rect class="frame" x="610" y="122" width="542" height="304" rx="16" fill="none" stroke="{BLUE}" stroke-width="3"/>')
    panel("view", 1200, 458, "The same document as text and as a page", body,
          ".on{animation:w 8s cubic-bezier(.3,1.2,.5,1) infinite}@keyframes w{0%,44%,100%{transform:none}50%,94%{transform:translateX(102px)}}"
          ".frame{animation:v 8s cubic-bezier(.3,1.1,.5,1) infinite}@keyframes v{0%,44%,100%{transform:none}50%,94%{transform:translateX(-562px)}}",
          BLUE, "One document, two ways to see it", "Files open as a page, so nothing changes by accident. Ctrl+E switches.")


def what():
    parts = [("Markdown", "words, lists, tables", BLUE, '<path d="M8 82V14L36 48L64 14V82"/><path d="M92 14V78M74 60L92 80L110 60"/>'),
             ("Colour", "size and font too", PINK, '<path d="M60 6C82 34 92 46 92 62a32 32 0 0 1-64 0C28 46 38 34 60 6Z"/>'),
             ("Motion", "live drawings", GREEN, '<circle cx="60" cy="48" r="20" fill="#7bd88f"/><g transform="translate(60 48) rotate(-28)"><path d="M-21 -10C-70 8 -50 24 0 24S70 8 21 -10"/><circle class="orbit" r="7" fill="#eef3fa" stroke="none"/></g>'),
             ("Web pages", "forms, scripts", ORANGE, '<rect x="10" y="10" width="100" height="76" rx="10"/><path d="M10 34H110M26 22H28M42 22H44"/>'),
             ("Files", "packed inside", VIOLET, '<path d="M84 34L48 70a13 13 0 0 1-19-19L69 12a21 21 0 0 1 30 30L56 85"/>')]
    body = ""
    for i, (name, words, color, icon) in enumerate(parts):
        x = 48 + i * 176
        body += (f'<g class="part" style="animation-delay:{i * 1.2:.1f}s">{box(x, 128, 148, 190, 16, color + "1c", color + "88")}</g>'
                 + f'<g transform="translate({x + 38} 150) scale(.6)" fill="none" stroke="{color}" stroke-width="9" stroke-linecap="round" stroke-linejoin="round">{icon}</g>'
                 + text(x + 74, 256, name, 23, bold=True, anchor="middle") + text(x + 74, 288, words, 14.5, SOFT, anchor="middle")
                 + text(x + 162, 236, "=" if i == 4 else "+", 32, SOFT, True, "middle"))
    body += (f'<g class="all">{box(928, 128, 224, 190, 20, "#3ddcc833", TEAL, "stroke-width=%s2%s" % (chr(34), chr(34)))}' + text(1040, 222, ".mdp", 58, bold=True, anchor="middle") + text(1040, 262, "one text file", 20, SOFT, anchor="middle") + "</g>")
    for i, words in enumerate(("Your .md files already work", "Any text editor can open it", "Nothing else to send along")):
        x = 48 + i * 376
        body += box(x, 342, 352, 52, 14) + f'<path d="M{x + 24} 368L{x + 32} 376L{x + 46} 360" fill="none" stroke="{TEAL}" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>' + text(x + 62, 375, words, 20)
    panel("what", 1200, 420, "An .mdp file is Markdown plus colour, motion, web pages and files", body,
          ".part rect{animation:q 7.2s infinite;animation-delay:inherit}@keyframes q{0%,22%,100%{stroke-width:1;fill-opacity:1}9%{stroke-width:4;fill-opacity:2.4}}"
          ".all{animation:e 7.2s ease-in-out infinite;transform-origin:1040px 223px}@keyframes e{0%,82%,100%{transform:none}91%{transform:scale(1.05)}}"
          ".orbit{animation:u 4s linear infinite;offset-path:path('M-21 -10C-70 8 -50 24 0 24S70 8 21 -10');animation-direction:alternate}@keyframes u{from{offset-distance:12%}to{offset-distance:88%}}",
          TEAL, "What is an .mdp file?", "MDP is short for Markdown Plus: Markdown, and everything it leaves out.")


def formats():
    body = ""
    for i, (name, color) in enumerate(FORMATS):
        y = 128 + i * 36
        for side, x, path in (("in", 48, f"M248 {y + 15}C390 {y + 15} 390 278 500 278"), ("out", 952, f"M700 278C810 278 810 {y + 15} 952 {y + 15}")):
            body += (f'<path d="{path}" fill="none" stroke="{color}" stroke-opacity=".3" stroke-width="2"/>'
                     f'<path class="go" pathLength="100" d="{path}" fill="none" stroke="{color}" stroke-width="5" stroke-linecap="round" style="animation-delay:{(i * .5 + (1.4 if side == "out" else 0)) % 3 - 3:.1f}s"/>'
                     + box(x, y, 200, 30, 10, color + "26", color + "99") + text(x + 100, y + 21, name, 17, anchor="middle"))
    body += (f'<g class="core">{box(500, 208, 200, 140, 26, "#64b5ff33", BLUE, "stroke-width=%s2%s" % (chr(34), chr(34)))}' + text(600, 284, "MDP", 54, bold=True, anchor="middle") + text(600, 318, "one shared form", 18, SOFT, anchor="middle") + "</g>")
    panel("formats", 1200, 462, "Nine formats convert into MDP and back out", body,
          ".go{stroke-dasharray:8 200;stroke-dashoffset:9;animation:g 3s linear infinite}@keyframes g{to{stroke-dashoffset:-100}}.core{animation:p 3s ease-in-out infinite;transform-origin:600px 278px}@keyframes p{50%{transform:scale(1.03)}}",
          TEAL, "Nine formats in, nine formats out", "Bring a Word file, a forum post or a web page. Leave in whichever one you need.")


def history():
    body = '<path d="M130 382H1070" stroke="#2a3b58" stroke-width="4"/>'
    for i, (name, good) in enumerate((("Monday", 0), ("Tuesday", 1), ("Wednesday", 0), ("Now", 0))):
        x = 60 + i * 280
        now = name == "Now"
        body += box(x, 128, 240, 216, 16, "#ffffff14" if now else "#ffffff0a", VIOLET if now else LINE)
        for row, width in enumerate((150, 190, 170)):
            for line in range(2):
                part = row == 1
                color = VIOLET if part and (good or now) else "#f0787855" if part and i == 2 else "#a9b6ca55"
                body += f'<rect x="{x + 24}" y="{152 + row * 62 + line * 22}" width="{width - line * 40}" height="11" rx="5" fill="{color}"/>'
        body += f'<circle cx="{x + 120}" cy="382" r="9" fill="{VIOLET if good or now else "#4a5c7c"}"/>' + text(x + 120, 420, name, 20, TEXT if now or good else SOFT, now, "middle")
    body += (f'<path d="M480 252C560 320 860 320 940 252" fill="none" stroke="{VIOLET}" stroke-opacity=".5" stroke-width="3" stroke-dasharray="4 10" stroke-linecap="round"/>'
             f'<g class="fly">{box(348, 202, 224, 62, 12, "#c79bff2e", VIOLET, "stroke-width=%s2%s" % (chr(34), chr(34)))}</g>')
    panel("history", 1200, 450, "Restore one part of an older version", body,
          ".fly{animation:y 7s ease-in-out infinite}@keyframes y{0%,18%{transform:none;opacity:1}34%{transform:translate(280px,34px)}52%,84%{transform:translate(560px,0);opacity:1}94%{transform:translate(560px,0);opacity:0}95%{transform:none;opacity:0}}",
          VIOLET, "Take back one part, not the whole day", "Tuesday's middle section was right. Restore only that, and keep everything since.")


def deck():
    keys = [("B", "Bold"), ("I", "Italic"), ("U", "Underline"), ("S", "Strike"), ("C", "Code"), ("K", "Link"), ("T", "Colour"), ("M", "Highlight"), ("X", "Size"), ("N", "Font")]
    body = ""
    for i, name in enumerate(("Text", "Blocks", "Insert", "Lines", "File")):
        x = 48 + i * 138
        body += box(x, 124, 126, 44, 14, "#64b5ff40" if i == 0 else "#ffffff0a", BLUE if i == 0 else LINE) + text(x + 18, 152, str(i + 1), 17, SOFT) + text(x + 42, 153, name, 20, TEXT, i == 0)
    body += text(1152, 152, "Alt + a number switches the set", 19, SOFT, anchor="end")
    for i, (key, name) in enumerate(keys):
        x = 48 + i * 111
        body += box(x, 186, 105, 104, 14) + text(x + 52, 238, key, 34, bold=True, anchor="middle") + text(x + 52, 272, name, 17, SOFT, anchor="middle")
    body += f'<rect class="bub" x="48" y="186" width="105" height="104" rx="14" fill="{BLUE}" fill-opacity=".22" stroke="{BLUE}" stroke-width="3"/>'
    body += box(48, 314, 1104, 74, 14, "#0b1322")
    x = 76
    for words, kind in (("Some words are ", ""), ("bold", "bold"), (", some have a ", ""), ("colour", GREEN), (", and some are ", ""), ("highlighted", "mark"), (".", "")):
        wide = width(words, 26, 800 if kind == "bold" else 500)
        if kind == "mark":
            x += 6
            body += f'<rect x="{x - 6:.1f}" y="334" width="{wide + 12:.1f}" height="36" rx="6" fill="#ffd479"/>'
        body += text(round(x, 1), 360, words, 26, "#0a1120" if kind == "mark" else GREEN if kind == GREEN else TEXT, kind == "bold", more='xml:space="preserve"')
        x += wide + (8 if kind == "mark" else 0)
    panel("deck", 1200, 412, "The command deck", body,
          ".bub{animation:b 9s cubic-bezier(.3,1.3,.5,1) infinite}@keyframes b{0%,26%,100%{transform:none}33%,59%{transform:translateX(666px)}66%,92%{transform:translateX(777px)}}",
          BLUE, "Hold Alt and press the letter you see", "Nothing to memorise. The mouse and the arrow keys work too.")


def quick():
    """Three things typed after a slash, one after the other, with what each becomes."""
    def table(y):
        rows = [("Name", "Price", "Stock"), ("Tea", "3.20", "14"), ("Cake", "4.50", "6")]
        return "".join(box(640 + c * 160, y + r * 46, 160, 46, 0, "#7bd88f2e" if r == 0 else "#ffffff0a", "#4a6a7c") + text(720 + c * 160, y + 30 + r * 46, words, 20, bold=r == 0, anchor="middle")
                       for r, row in enumerate(rows) for c, words in enumerate(row))

    def ticks(y):
        return "".join(f'<rect x="642" y="{y + i * 46 + 8}" width="24" height="24" rx="6" fill="none" stroke="{GREEN}" stroke-width="2.5"/>' + text(684, y + i * 46 + 29, words, 24) for i, words in enumerate(("Milk", "Eggs", "Bread")))

    def bar(y):
        return (text(640, y + 40, "Painting the shed", 24) + text(1120, y + 40, "70%", 24, bold=True, anchor="end") + box(640, y + 60, 480, 20, 10)
                + f'<rect x="640" y="{y + 60}" width="336" height="20" rx="10" fill="{GREEN}"/>')

    body = box(48, 124, 520, 206, 16, "#0b1322") + box(610, 124, 542, 206, 16, "#0d1626")
    for i, (typed, result, made) in enumerate((("/table Name, Price, Stock", "Table, 3 columns", table(158)), ("/checklist milk, eggs and bread", "Tasks, 3 things", ticks(158)), ("/progress 70 Painting the shed", "Progress bar, 70%", bar(158)))):
        body += (f'<g class="q" style="animation-delay:{i * 4 - 12}s" opacity="{int(i == 0)}">' + code(76, 180, typed, 24, TEXT)
                 + box(76, 206, 464, 62, 12, "#7bd88f26", GREEN) + text(98, 245, result, 22, bold=True) + text(518, 244, "Enter", 17, SOFT, anchor="end") + made + "</g>")
    body += text(76, 306, "Esc leaves what you typed as text.", 17, SOFT)
    panel("quick", 1200, 360, "Quick commands: type a slash and what you want", body,
          ".q{animation:q 12s infinite}@keyframes q{0%{opacity:0;transform:translateY(8px)}3%,31%{opacity:1;transform:none}34%,100%{opacity:0}}",
          GREEN, "Say it, and it's there", "On an empty line, type / and what you want. Slips are fine, and so is any of six languages.")


def learn():
    """A lesson: the text on the left, its page on the right, and the word that it worked."""
    body = (box(48, 124, 1104, 62, 14, "#ffffff10") + text(76, 163, "Put <b> before the word and </b> after it.", 22) + f'<g class="ok">{box(966, 134, 162, 42, 21, GREEN, GREEN)}{text(1047, 162, "That's it!", 20, "#06230f", True, "middle")}</g>'
            + box(48, 200, 542, 128, 16, "#0b1322") + box(610, 200, 542, 128, 16, "#0d1626"))
    typed = "<p>I like <b>tea</b>.</p>"
    body += (code(76, 272, typed, 26, TEXT) + f'<clipPath id="left"><rect x="60" y="210" width="518" height="108"/></clipPath><g clip-path="url(#left)"><rect class="cover" x="74" y="236" width="500" height="56" fill="#0b1322"/></g>'
             + f'<rect class="caret" x="74" y="246" width="3" height="34" fill="{PINK}"/>'
             + f'<g class="page"><text x="640" y="274" class="t" font-size="32" fill="{TEXT}">I like <tspan class="b">tea</tspan>.</text></g>')
    x = 48
    for name, color in (("HTML", ORANGE), ("CSS", BLUE), ("SVG", TEAL), ("Markdown", GREEN), ("BBCode", PINK), ("Wiki", GREEN), ("JSON", "#ffd479"), ("YAML", VIOLET), ("INI", BLUE), ("XML", TEAL), ("Search patterns", ORANGE)):
        wide = round(width(name, 18)) + 34
        body += box(x, 348, wide, 38, 19, color + "26", color + "99") + text(x + wide / 2, 373, name, 18, anchor="middle")
        x += wide + 11
    steps = len(typed)
    panel("learn", 1200, 414, "A lesson in MD++: you type, and the page follows", body,
          f".cover{{animation:o 10s steps({steps}) infinite}}@keyframes o{{0%{{transform:none}}45%,100%{{transform:translateX({steps * 14.3:.0f}px);}}}}.cover{{opacity:0;animation:o 10s steps({steps}) infinite,h 10s infinite}}@keyframes h{{0%,45%{{opacity:1}}46%,100%{{opacity:0}}}}"
          f".caret{{opacity:0;animation:o 10s steps({steps}) infinite,k 10s infinite}}@keyframes k{{0%,96%{{opacity:1}}97%,100%{{opacity:0}}}}"
          ".page{animation:l 10s infinite}.ok{animation:l 10s infinite;transform-origin:1047px 155px}@keyframes l{0%,46%{opacity:0;transform:scale(.96)}50%,96%{opacity:1;transform:none}100%{opacity:0}}",
          PINK, "Learn a language by writing it", "Help > Learn. You type, the page follows, and MD++ says when it works.")


def ai():
    body = box(48, 122, 1104, 236, 16, "#0b1322") + text(80, 172, "Trip plan", 32, bold=True)
    body += text(80, 216, "We leave on Friday, after breakfast.", 23) + f'<g class="you"><rect x="466" y="196" width="3" height="28" fill="{BLUE}"/>{box(476, 197, 58, 28, 14, BLUE, BLUE)}{text(505, 217, "You", 17, "#05203a", True, "middle")}</g>'
    body += (f'<g class="add"><rect x="68" y="240" width="1064" height="92" rx="10" fill="{ORANGE}" fill-opacity=".13"/><rect x="68" y="240" width="5" height="92" rx="2" fill="{ORANGE}"/>'
             + text(92, 274, "The road closes at six, so stop in Selfoss for the night.", 23) + text(92, 312, "Snow is likely. Take the winter tyres.", 23) + "</g>"
             + box(1064, 226, 48, 28, 14, ORANGE, ORANGE) + text(1088, 246, "AI", 17, "#3a2200", True, "middle"))
    body += (box(48, 374, 1104, 56, 14, "#ffffff10") + text(76, 409, "The AI changed 1 place", 20, SOFT)
             + "".join(box(x, 384, w, 36, 18, fill, stroke) + text(x + w / 2, 408, name, 18, color, True, "middle")
                       for x, w, name, fill, stroke, color in ((774, 104, "Show", "#ffffff14", LINE, TEXT), (890, 104, "Keep", GREEN, GREEN, "#06230f"), (1006, 104, "Undo", "#ffffff14", LINE, TEXT))))
    panel("ai", 1200, 452, "You and an AI in the same document", body,
          ".you{animation:k 1.1s steps(1) infinite}@keyframes k{50%{opacity:.35}}.add{animation:a 8s ease-in-out infinite}@keyframes a{0%{opacity:0}14%,92%{opacity:1}100%{opacity:0}}",
          ORANGE, "The two of you, in one document", "Its changes appear where you are looking, marked, while you keep typing.")


def sealed():
    body = box(48, 126, 520, 250, 18, "#0b1322") + text(80, 172, "Your .mdp", 24, bold=True)
    for i, (name, color) in enumerate((("Styles", PINK), ("Forms", ORANGE), ("Drawings", GREEN), ("Scripts", BLUE))):
        body += box(80 + i % 2 * 236, 196 + i // 2 * 80, 220, 64, 12, color + "26", color + "88") + text(190 + i % 2 * 236, 236 + i // 2 * 80, name, 23, anchor="middle")
    body += f'<rect class="wall" x="612" y="118" width="12" height="266" rx="6" fill="{TEAL}"/>'
    for i, name in enumerate(("Your files", "The internet", "Other documents")):
        y = 150 + i * 92
        body += (box(860, y - 24, 292, 64, 14) + text(1006, y + 16, name, 23, anchor="middle") + f'<path d="M640 {y + 8}H844" stroke="#2a3b58" stroke-width="3" stroke-dasharray="3 11" stroke-linecap="round"/>'
                 f'<circle class="ball" cx="588" cy="{y + 8}" r="8" fill="{BLUE}" style="animation-delay:{-i * .55}s"/>')
    panel("sealed", 1200, 408, "Documents are sealed off", body,
          ".ball{animation:o 1.8s cubic-bezier(.4,0,.7,1) infinite alternate}@keyframes o{from{transform:translateX(-14px)}to{transform:translateX(14px)}}.wall{animation:l 1.8s ease-in infinite alternate}@keyframes l{to{opacity:.65}}",
          TEAL, "All of HTML, sealed off", "Scripts wait for your click. Then they run without your files or a network.")


def install():
    steps = [("1", "Run it", "One file. No administrator,", "nothing else to install.", BLUE), ("2", "Pick one", "Install for yourself, or a", "portable copy in one folder.", VIOLET),
             ("3", "Get shown around", "A walkthrough in the real app.", "Skip it whenever you like.", TEAL)]
    body = ""
    for i, (number, title, one, two, color) in enumerate(steps):
        x = 48 + i * 376
        body += (f'<g class="s" style="animation-delay:{i * 1.5}s">{box(x, 124, 352, 168, 18, color + "1c", color + "88")}</g>' + f'<circle cx="{x + 44}" cy="168" r="20" fill="{color}"/>' + text(x + 44, 176, number, 23, "#0a1120", True, "middle")
                 + text(x + 78, 176, title, 26, bold=True) + text(x + 26, 228, one, 21, SOFT) + text(x + 26, 258, two, 21, SOFT))
    panel("install", 1200, 324, "Installing MD++", body, ".s rect{animation:s 4.5s infinite;animation-delay:inherit}@keyframes s{0%,34%,100%{stroke-width:1}14%{stroke-width:4}}", BLUE, "One installer, no administrator", "It brings everything MD++ needs, and removing it leaves your own files alone.")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for draw in (tiles, what, view, quick, learn, formats, history, deck, ai, sealed, install):
        draw()
