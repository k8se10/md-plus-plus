// The app's own icons: two tones, drawn as shapes so they are sharp at any size.
#pragma once

#include <string_view>

namespace mdpp::ui {

enum class Icon {
    Bold, Italic, Underline, Strike, Code, Link, Color, Highlight, Size, Font, Raised, Lowered,
    Heading1, Heading2, Heading3, Paragraph, Bullets, Numbers, Tasks, Quote,
    Attach, Table, CodeBlock, Image, Note, Spoiler, Rule, Drawing,
    MoveUp, MoveDown, Duplicate, Delete, Join, Sort, Indent, Outdent, Upper, Lower, Trim,
    New, Open, Save, SaveAs, History, Packed, Import, Export, Convert,
    Edit, View, Find, Copy, SelectAll, ZoomIn, ZoomOut, ActualSize,
    Text, Blocks, Insert, Lines, File, Heading, Page, Document, Theme, Close, Settings, Ai, Minimize, Maximize, Restore, Bookmark, Fold, Spelling, Beside, Count
};

// Shapes on a 24 by 24 grid, separated by '|'. The first letter of each says how
// to draw it: s, a line; w, a wide line; f, filled with the soft tone; d, filled
// with the strong one; p, a line in the colour behind the icon. Then absolute SVG path commands M L H V C Z, and two of
// our own: O (circle: x y radius) and R (rounded box: x y width height radius).
std::string_view IconShapes(Icon icon);

} // namespace mdpp::ui
