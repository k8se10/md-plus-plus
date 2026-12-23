"""Writes tests/fixtures/import/report.docx and report.odt.

They follow what Word and LibreOffice write, spelling and attributes included, but were
made here: neither program was at hand. Run it only to change them.
"""
import pathlib
import struct
import zipfile
import zlib

FOLDER = pathlib.Path(__file__).parent / "fixtures" / "import"
HEAD = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\r\n'
W = ('xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" '
     'xmlns:wp="http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing" xmlns:mc="http://schemas.openxmlformats.org/markup-compatibility/2006" '
     'xmlns:w14="http://schemas.microsoft.com/office/word/2010/wordml" mc:Ignorable="w14"')
REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships/"
KIND = "application/vnd.openxmlformats-officedocument.wordprocessingml."


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


# A green box, 10 by 5.
PNG = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 10, 5, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress((b"\0" + b"\x2e\xa0\x43" * 10) * 5)) + chunk(b"IEND", b""))


def save(name, parts, stored=()):
    with zipfile.ZipFile(FOLDER / name, "w", zipfile.ZIP_DEFLATED) as file:
        for path, data in parts.items():
            info = zipfile.ZipInfo(path, (2026, 12, 23, 12, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if path in stored else zipfile.ZIP_DEFLATED
            file.writestr(info, data)


# --- Word ---------------------------------------------------------------------


def run(text, look=""):
    return f'<w:r w:rsidRPr="00A10001">{"<w:rPr>" + look + "</w:rPr>" if look else ""}<w:t xml:space="preserve">{text}</w:t></w:r>'


def para(inner, shape=""):
    return f'<w:p w14:paraId="1A2B3C4D" w:rsidR="00A10001" w:rsidRDefault="00A10001">{"<w:pPr>" + shape + "</w:pPr>" if shape else ""}{inner}</w:p>'


def item(inner, number, level=0):
    return para(inner, f'<w:pStyle w:val="Listenabsatz"/><w:numPr><w:ilvl w:val="{level}"/><w:numId w:val="{number}"/></w:numPr>')


def cell(inner, more=""):
    return f'<w:tc><w:tcPr><w:tcW w:w="3005" w:type="dxa"/>{more}</w:tcPr>{inner}</w:tc>'


PICTURE = ('<w:r><w:rPr><w:noProof/></w:rPr><w:drawing><wp:inline distT="0" distB="0" distL="0" distR="0"><wp:extent cx="952500" cy="476250"/><wp:docPr id="1" name="Grafik 1" descr="A green box"/>'
           '<a:graphic xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"><a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/picture"><pic:pic xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/picture">'
           '<pic:nvPicPr><pic:cNvPr id="1" name="Grafik 1"/><pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip r:embed="rId5"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr/></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>')
FIELD = ('<w:r><w:fldChar w:fldCharType="begin"/></w:r><w:r><w:instrText xml:space="preserve"> HYPERLINK "https://example.org/field" </w:instrText></w:r><w:r><w:fldChar w:fldCharType="separate"/></w:r>'
         + run("a field", '<w:rStyle w:val="Hyperlink"/>') + '<w:r><w:fldChar w:fldCharType="end"/></w:r>')
MONO = '<w:rFonts w:ascii="Consolas" w:hAnsi="Consolas"/>'
BODY = "".join([
    para(run("Quarterly report"), '<w:pStyle w:val="Titel"/>'),
    para(run("Plain, ") + run("bold", "<w:b/><w:bCs/>") + run(", ") + run("italic", "<w:i/>") + run(", ") + run("under", '<w:u w:val="single"/>') + run(", ") + run("gone", "<w:strike/>") + run(" and H")
         + run("2", '<w:vertAlign w:val="subscript"/>') + run("O.") + '<w:proofErr w:type="spellStart"/>'),
    para(run("Red", '<w:color w:val="FF0000"/>') + run(", ") + run("marked", '<w:highlight w:val="yellow"/>') + run(", ") + run("big", '<w:sz w:val="36"/><w:szCs w:val="36"/>') + run(", ")
         + run("Georgia", '<w:rFonts w:ascii="Georgia" w:hAnsi="Georgia"/>') + run(" and ") + run("code()", '<w:rFonts w:ascii="Courier New" w:hAnsi="Courier New" w:cs="Courier New"/>') + run(".")),
    para(""),
    para(run("Numbers"), '<w:pStyle w:val="berschrift1"/>'),
    para(run("A ") + '<w:hyperlink r:id="rId4" w:history="1">' + run("link", '<w:rStyle w:val="Hyperlink"/>') + "</w:hyperlink>" + run(", ") + FIELD + run(" and a note")
         + '<w:r><w:rPr><w:rStyle w:val="Funotenzeichen"/></w:rPr><w:footnoteReference w:id="1"/></w:r>' + run(".")),
    item(run("first"), 1), item(run("second"), 1), item(run("inside"), 1, 1), item(run("third"), 1),
    item(run("one"), 2), item(run("two"), 2),
    para(run("Between the lists.")),
    item(run("three goes on"), 2),
    item(run("&#x2610; open"), 1), item(run("&#x2612; done"), 1),
    para(run("Words of others."), '<w:pStyle w:val="Zitat"/>'),
    para(run("Centred"), '<w:jc w:val="center"/>'),
    '<w:tbl><w:tblPr><w:tblStyle w:val="Tabellenraster"/><w:tblW w:w="0" w:type="auto"/><w:tblLook w:val="04A0" w:firstRow="1" w:lastRow="0"/></w:tblPr><w:tblGrid><w:gridCol w:w="3005"/><w:gridCol w:w="3005"/></w:tblGrid><w:tr>'
    + cell(para(run("Item", "<w:b/>"))) + cell(para(run("Price", "<w:b/>"), '<w:jc w:val="right"/>')) + "</w:tr><w:tr>" + cell(para(run("Tea"))) + cell(para(run("2 | 3"), '<w:jc w:val="right"/>')) + "</w:tr></w:tbl>",
    para(run("Merged:")),
    '<w:tbl><w:tblPr><w:tblW w:w="0" w:type="auto"/></w:tblPr><w:tr>' + cell(para(run("wide")), '<w:gridSpan w:val="2"/>') + "</w:tr><w:tr>" + cell(para(run("tall")), '<w:vMerge w:val="restart"/>') + cell(para(run("a"))) + "</w:tr><w:tr>"
    + cell(para(""), "<w:vMerge/>") + cell(para(run("b"))) + "</w:tr></w:tbl>",
    para(PICTURE),
    para(run("Changed ") + '<w:ins w:id="7" w:author="A"><w:r><w:t>in</w:t></w:r></w:ins><w:del w:id="8" w:author="A"><w:r><w:delText>out</w:delText></w:r></w:del>'),
    para(run("Remarked") + '<w:commentRangeStart w:id="0"/><w:r><w:commentReference w:id="0"/></w:r>', '<w:spacing w:before="600"/>'),
    para(run("x = 1", MONO)), para(run("  y = 2", MONO)),
    para("", '<w:pBdr><w:bottom w:val="single" w:sz="6" w:space="1" w:color="auto"/></w:pBdr>'),
    para(run("The end &amp; caf&#233; &#x1F600;.")),
])


def style(name, english, rest="", default=False):
    return (f'<w:style w:type="paragraph"{" w:default=" + chr(34) + "1" + chr(34) if default else ""} w:styleId="{name}"><w:name w:val="{english}"/>'
            + ("" if default else '<w:basedOn w:val="Standard"/>') + rest + "</w:style>")


MAJOR = '<w:rFonts w:asciiTheme="majorHAnsi" w:hAnsiTheme="majorHAnsi"/>'
STYLES = (HEAD + f'<w:styles {W}><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:asciiTheme="minorHAnsi" w:eastAsiaTheme="minorHAnsi" w:hAnsiTheme="minorHAnsi" w:cstheme="minorBidi"/><w:sz w:val="22"/><w:szCs w:val="22"/><w:lang w:val="de-DE"/></w:rPr></w:rPrDefault>'
          '<w:pPrDefault><w:pPr><w:spacing w:after="160" w:line="259" w:lineRule="auto"/></w:pPr></w:pPrDefault></w:docDefaults>'
          + style("Standard", "Normal", default=True) + style("Titel", "Title", f'<w:rPr>{MAJOR}<w:sz w:val="56"/></w:rPr>')
          + style("berschrift1", "heading 1", f'<w:pPr><w:keepNext/><w:outlineLvl w:val="0"/></w:pPr><w:rPr>{MAJOR}<w:color w:val="2F5496" w:themeColor="accent1"/><w:sz w:val="32"/></w:rPr>')
          + style("Listenabsatz", "List Paragraph", '<w:pPr><w:ind w:left="720"/><w:contextualSpacing/></w:pPr>') + style("Zitat", "Quote", '<w:rPr><w:i/></w:rPr>') + style("Funotentext", "footnote text", '<w:rPr><w:sz w:val="20"/></w:rPr>')
          + '<w:style w:type="character" w:styleId="Hyperlink"><w:name w:val="Hyperlink"/><w:rPr><w:color w:val="0563C1" w:themeColor="hyperlink"/><w:u w:val="single"/></w:rPr></w:style>'
          '<w:style w:type="character" w:styleId="Funotenzeichen"><w:name w:val="footnote reference"/><w:rPr><w:vertAlign w:val="superscript"/></w:rPr></w:style>'
          '<w:style w:type="table" w:styleId="Tabellenraster"><w:name w:val="Table Grid"/></w:style></w:styles>')
NUMBERING = (HEAD + f'<w:numbering {W}>' + "".join(
    f'<w:abstractNum w:abstractNumId="{i}">' + "".join(f'<w:lvl w:ilvl="{level}"><w:start w:val="1"/><w:numFmt w:val="{kind}"/><w:lvlText w:val="%{level + 1}."/></w:lvl>' for level in range(9)) + "</w:abstractNum>"
    for i, kind in enumerate(["bullet", "decimal"])) + '<w:num w:numId="1"><w:abstractNumId w:val="0"/></w:num><w:num w:numId="2"><w:abstractNumId w:val="1"/></w:num></w:numbering>')
RELATIONS = "".join(f'<Relationship Id="{i}" Type="{REL}{kind}" Target="{target}"/>' for i, kind, target in [
    ("rId1", "styles", "styles.xml"), ("rId2", "numbering", "numbering.xml"), ("rId3", "footnotes", "footnotes.xml"), ("rId5", "image", "media/image1.png"), ("rId6", "theme", "theme/theme1.xml"),
    ("rId7", "header", "header1.xml"), ("rId8", "comments", "comments.xml")]) + f'<Relationship Id="rId4" Type="{REL}hyperlink" Target="https://example.org/a?b=1&amp;c=2" TargetMode="External"/>'
PACKAGE = "http://schemas.openxmlformats.org/package/2006/"
save("report.docx", {
    "[Content_Types].xml": HEAD + f'<Types xmlns="{PACKAGE}content-types"><Default Extension="png" ContentType="image/png"/><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        f'<Default Extension="xml" ContentType="application/xml"/><Override PartName="/word/document.xml" ContentType="{KIND}document.main+xml"/>' + "".join(
            f'<Override PartName="/word/{part}.xml" ContentType="{KIND}{kind}+xml"/>' for part, kind in [("styles", "styles"), ("numbering", "numbering"), ("footnotes", "footnotes"), ("header1", "header"), ("comments", "comments")]) + "</Types>",
    "_rels/.rels": HEAD + f'<Relationships xmlns="{PACKAGE}relationships"><Relationship Id="rId1" Type="{REL}officeDocument" Target="word/document.xml"/></Relationships>',
    "word/document.xml": HEAD + f'<w:document {W}><w:body>{BODY}<w:sectPr w:rsidR="00A10001"><w:headerReference w:type="default" r:id="rId7"/><w:pgSz w:w="11906" w:h="16838"/><w:pgMar w:top="1417" w:right="1417" w:bottom="1134" w:left="1417"/></w:sectPr></w:body></w:document>',
    "word/_rels/document.xml.rels": HEAD + f'<Relationships xmlns="{PACKAGE}relationships">{RELATIONS}</Relationships>',
    "word/styles.xml": STYLES,
    "word/numbering.xml": NUMBERING,
    "word/footnotes.xml": HEAD + f'<w:footnotes {W}><w:footnote w:type="separator" w:id="-1"><w:p><w:r><w:separator/></w:r></w:p></w:footnote><w:footnote w:type="continuationSeparator" w:id="0"><w:p><w:r><w:continuationSeparator/></w:r></w:p></w:footnote>'
        '<w:footnote w:id="1">' + para('<w:r><w:rPr><w:rStyle w:val="Funotenzeichen"/></w:rPr><w:footnoteRef/></w:r>' + run(" The ") + run("source", "<w:b/>") + run("."), '<w:pStyle w:val="Funotentext"/>') + "</w:footnote></w:footnotes>",
    "word/theme/theme1.xml": HEAD + '<a:theme xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" name="Office"><a:themeElements><a:fontScheme name="Office"><a:majorFont><a:latin typeface="Calibri Light"/></a:majorFont><a:minorFont><a:latin typeface="Calibri"/></a:minorFont></a:fontScheme></a:themeElements></a:theme>',
    "word/header1.xml": HEAD + f'<w:hdr {W}>{para(run("Page heading"))}</w:hdr>',
    "word/comments.xml": HEAD + f'<w:comments {W}><w:comment w:id="0" w:author="A">{para(run("Really?"))}</w:comment></w:comments>',
    "word/media/image1.png": PNG,
})

# --- OpenOffice ----------------------------------------------------------------

HEAD = '<?xml version="1.0" encoding="UTF-8"?>\n'
N = "urn:oasis:names:tc:opendocument:xmlns:"
O = (f'xmlns:office="{N}office:1.0" xmlns:style="{N}style:1.0" xmlns:text="{N}text:1.0" xmlns:table="{N}table:1.0" xmlns:draw="{N}drawing:1.0" xmlns:fo="{N}xsl-fo-compatible:1.0" '
     f'xmlns:xlink="http://www.w3.org/1999/xlink" xmlns:svg="{N}svg-compatible:1.0" xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:officeooo="http://openoffice.org/2009/office" office:version="1.3"')
FACES = ('<office:font-face-decls><style:font-face style:name="Liberation Serif" svg:font-family="&apos;Liberation Serif&apos;" style:font-family-generic="roman"/><style:font-face style:name="Georgia1" svg:font-family="Georgia"/>'
         '<style:font-face style:name="Liberation Mono" svg:font-family="&apos;Liberation Mono&apos;" style:font-pitch="fixed"/></office:font-face-decls>')


def text_style(name, look):
    return f'<style:style style:name="{name}" style:family="text"><style:text-properties {look}/></style:style>'


def para_style(name, parent, shape=""):
    return (f'<style:style style:name="{name}" style:family="paragraph" style:parent-style-name="{parent}">' + (f"<style:paragraph-properties {shape}/>" if shape else "")
            + '<style:text-properties officeooo:rsid="001a"/></style:style>')


def p(inner, style="P1"):
    return f'<text:p text:style-name="{style}">{inner}</text:p>' if inner else f'<text:p text:style-name="{style}"/>'


def span(text, style):
    return f'<text:span text:style-name="{style}">{text}</text:span>'


def items(style, *texts, more=""):
    return f'<text:list text:style-name="{style}"{more}>' + "".join(f"<text:list-item>{each}</text:list-item>" for each in texts) + "</text:list>"


def list_style(name, numbered):
    kind = "number" if numbered else "bullet"
    look = 'style:num-suffix="." style:num-format="1"' if numbered else 'text:bullet-char="&#x2022;"'
    return f'<text:list-style style:name="{name}">' + "".join(f'<text:list-level-style-{kind} text:level="{i}" {look}/>' for i in range(1, 11)) + "</text:list-style>"


def odt_cell(inner, more=""):
    return f'<table:table-cell table:style-name="T.A1" office:value-type="string"{more}>{inner}</table:table-cell>'


AUTOMATIC = ("<office:automatic-styles>" + para_style("P1", "Text_20_body") + para_style("P2", "Text_20_body", 'fo:text-align="center" style:justify-single-word="false"') + para_style("P3", "Text_20_body", 'fo:margin-top="1cm"')
             + para_style("P4", "Table_20_Contents", 'fo:text-align="end"') + text_style("T1", 'fo:font-weight="bold" style:font-weight-asian="bold"') + text_style("T2", 'fo:font-style="italic"')
             + text_style("T3", 'style:text-underline-style="solid" style:text-underline-width="auto"') + text_style("T4", 'style:text-line-through-style="solid" style:text-line-through-type="single"') + text_style("T5", 'style:text-position="sub 58%"')
             + text_style("T6", 'fo:color="#ff0000"') + text_style("T7", 'fo:background-color="#ffff00"') + text_style("T8", 'fo:font-size="18pt"') + text_style("T9", 'style:font-name="Georgia1"')
             + text_style("T10", 'style:font-name="Liberation Mono"') + list_style("L1", False) + list_style("L2", True) + "</office:automatic-styles>")
NOTE = '<text:note text:id="ftn1" text:note-class="footnote"><text:note-citation>1</text:note-citation><text:note-body><text:p text:style-name="Footnote">The ' + span("source", "T1") + ".</text:p></text:note-body></text:note>"
FRAME = ('<draw:frame draw:style-name="fr1" draw:name="Image1" text:anchor-type="as-char" svg:width="2.646cm" svg:height="1.323cm" draw:z-index="0">'
         '<draw:image xlink:href="Pictures/100.png" xlink:type="simple" xlink:show="embed" xlink:actuate="onLoad" draw:mime-type="image/png"/><svg:desc>A green box</svg:desc></draw:frame>')
TEXT = "".join([
    '<text:sequence-decls><text:sequence-decl text:display-outline-level="0" text:name="Illustration"/></text:sequence-decls>',
    p("Quarterly report", "Title"),
    p("Plain, " + span("bold", "T1") + ", " + span("italic", "T2") + ", " + span("under", "T3") + ", " + span("gone", "T4") + " and H" + span("2", "T5") + "O."),
    p(span("Red", "T6") + ", " + span("marked", "T7") + ", " + span("big", "T8") + ", " + span("Georgia", "T9") + " and " + span("code()", "T10") + "."),
    p(""),
    '<text:h text:style-name="Heading_20_1" text:outline-level="1"><text:bookmark-start text:name="a"/>Numbers<text:bookmark-end text:name="a"/></text:h>',
    p('A <text:a xlink:type="simple" xlink:href="https://example.org/a?b=1&amp;c=2" text:style-name="Internet_20_link">link</text:a> and a note' + NOTE + "."),
    items("L1", p("first"), p("second") + items("L1", p("inside")), p("third")),
    items("L2", p("one"), p("two")),
    p("Between the lists."),
    items("L2", p("three goes on"), more=' text:continue-numbering="true"'),
    items("L1", p("&#x2610; open"), p("&#x2612; done")),
    p("Words of others.", "Quotations"),
    p("Centred", "P2"),
    '<table:table table:name="T" table:style-name="T"><table:table-column table:style-name="T.A" table:number-columns-repeated="2"/><table:table-header-rows><table:table-row>' + odt_cell(p("Item", "Table_20_Heading")) + odt_cell(p("Price", "Table_20_Heading"))
    + "</table:table-row></table:table-header-rows><table:table-row>" + odt_cell(p("Tea", "Table_20_Contents")) + odt_cell(p("2 | 3", "P4")) + "</table:table-row></table:table>",
    p("Merged:"),
    '<table:table table:name="U"><table:table-column table:number-columns-repeated="2"/><table:table-row>' + odt_cell(p("wide"), ' table:number-columns-spanned="2"') + "<table:covered-table-cell/></table:table-row><table:table-row>"
    + odt_cell(p("tall"), ' table:number-rows-spanned="2"') + odt_cell(p("a")) + "</table:table-row><table:table-row><table:covered-table-cell/>" + odt_cell(p("b")) + "</table:table-row></table:table>",
    p(FRAME),
    p('Remarked<office:annotation office:name="1"><dc:creator>A</dc:creator><text:p>Really?</text:p></office:annotation> late', "P3"),
    p("x = 1", "Preformatted_20_Text"), p('<text:s text:c="2"/>y = 2', "Preformatted_20_Text"),
    p("", "Horizontal_20_Line"),
    p('The end &amp;\n   caf&#233; &#x1F600;<text:s/> on<text:tab/>page <text:page-number text:select-page="current">3</text:page-number>.'),
])


def named(name, parent="", rest=""):
    parent = f' style:parent-style-name="{parent}"' if parent else ""
    return f'<style:style style:name="{name}" style:display-name="{name.replace("_20_", " ")}" style:family="paragraph"{parent}>{rest}</style:style>'


STYLES = (HEAD + f"<office:document-styles {O}>{FACES}<office:styles>" + '<style:default-style style:family="paragraph"><style:paragraph-properties fo:orphans="2"/><style:text-properties style:font-name="Liberation Serif" fo:font-size="12pt" fo:language="de"/></style:default-style>'
          + named("Standard") + named("Text_20_body", "Standard", '<style:paragraph-properties fo:margin-top="0cm" fo:margin-bottom="0.247cm"/>') + named("Heading", "Standard", '<style:text-properties fo:font-size="14pt"/>')
          + named("Title", "Heading", '<style:paragraph-properties fo:text-align="center"/><style:text-properties fo:font-size="28pt" fo:font-weight="bold"/>') + named("Heading_20_1", "Heading", '<style:text-properties fo:font-size="130%" fo:font-weight="bold"/>')
          + named("Quotations", "Standard", '<style:paragraph-properties fo:margin-left="1cm"/>') + named("Table_20_Contents", "Standard") + named("Table_20_Heading", "Table_20_Contents", '<style:text-properties fo:font-weight="bold"/>')
          + named("Preformatted_20_Text", "Standard", '<style:text-properties style:font-name="Liberation Mono" fo:font-size="10pt"/>') + named("Horizontal_20_Line", "Standard", '<style:paragraph-properties fo:border-bottom="0.5pt solid #808080"/>')
          + named("Footnote", "Standard", '<style:text-properties fo:font-size="10pt"/>')
          + '</office:styles><office:automatic-styles><style:page-layout style:name="Mpm1"/></office:automatic-styles><office:master-styles><style:master-page style:name="Standard" style:page-layout-name="Mpm1"><style:header><text:p>Page heading</text:p></style:header></style:master-page></office:master-styles></office:document-styles>')
save("report.odt", {
    "mimetype": "application/vnd.oasis.opendocument.text",
    "META-INF/manifest.xml": HEAD + f'<manifest:manifest xmlns:manifest="{N}manifest:1.0" manifest:version="1.3">' + "".join(f'<manifest:file-entry manifest:full-path="{path}" manifest:media-type="{kind}"/>' for path, kind in [
        ("/", "application/vnd.oasis.opendocument.text"), ("content.xml", "text/xml"), ("styles.xml", "text/xml"), ("Pictures/100.png", "image/png")]) + "</manifest:manifest>",
    "content.xml": HEAD + f"<office:document-content {O}>{FACES}{AUTOMATIC}<office:body><office:text>{TEXT}</office:text></office:body></office:document-content>",
    "styles.xml": STYLES,
    "Pictures/100.png": PNG,
}, stored=("mimetype",))
print("written")
