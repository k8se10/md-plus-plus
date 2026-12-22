// Proves the vendored Scintilla and Lexilla builds work together: a real
// (hidden) Scintilla window, real text, and every bundled lexer.
#include <windows.h>

#include <cstdio>
#include <string>

#include <ILexer.h>
#include <Lexilla.h>
#include <SciLexer.h>
#include <Scintilla.h>

namespace {
int failures = 0;
void True(const char* name, bool value) {
    if (value) return;
    ++failures;
    std::printf("FAIL %s\n", name);
}
} // namespace

int main() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    True("register", Scintilla_RegisterClasses(instance) != 0);
    const HWND window = CreateWindowExW(0, L"Scintilla", L"", WS_POPUP, 0, 0, 400, 300, nullptr, nullptr, instance, nullptr);
    True("create", window != nullptr);
    if (!window) return 1;
    const auto send = [&](UINT message, WPARAM w = 0, LPARAM l = 0) { return SendMessageW(window, message, w, l); };

    const std::string code = "int main() { return 42; } // done\n";
    send(SCI_SETCODEPAGE, SC_CP_UTF8);
    Scintilla::ILexer5* lexer = CreateLexer("cpp");
    True("cpp lexer", lexer != nullptr);
    send(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(lexer));
    send(SCI_SETKEYWORDS, 0, reinterpret_cast<LPARAM>("int return"));
    send(SCI_SETTEXT, 0, reinterpret_cast<LPARAM>(code.c_str()));
    send(SCI_COLOURISE, 0, -1);
    True("keyword", send(SCI_GETSTYLEAT, 0) == SCE_C_WORD);
    True("number", send(SCI_GETSTYLEAT, code.find("42")) == SCE_C_NUMBER);
    True("comment", send(SCI_GETSTYLEAT, code.find("done")) == SCE_C_COMMENTLINE);

    send(SCI_INSERTTEXT, 0, reinterpret_cast<LPARAM>("\xC3\xA9"));
    True("insert", send(SCI_GETLENGTH) == static_cast<LRESULT>(code.size() + 2));
    send(SCI_UNDO);
    True("undo", send(SCI_GETLENGTH) == static_cast<LRESULT>(code.size()));

    const std::string mixed = "# T\n<a b=\"c\">'d'</a>\n```\n{\"x\": [1]}\n\\begin{y} [b]z[/b]\n\xFF";
    const int count = GetLexerCount();
    for (int i = 0; i < count; ++i) {
        char name[64] = {};
        GetLexerName(static_cast<unsigned>(i), name, sizeof name);
        Scintilla::ILexer5* each = CreateLexer(name);
        True(name, each != nullptr);
        if (!each) continue;
        send(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(each));
        send(SCI_SETTEXT, 0, reinterpret_cast<LPARAM>(mixed.c_str()));
        send(SCI_COLOURISE, 0, -1);
        True(name, send(SCI_GETLENGTH) == static_cast<LRESULT>(mixed.size()));
    }
    True("lexers", count > 100);
    True("markdown lexer", CreateLexer("markdown") != nullptr);
    std::printf("%d lexers\n", count);
    DestroyWindow(window);
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
