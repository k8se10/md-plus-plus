// Builds dialogs in code, so they need no resource script, and gives them the
// app's theme.
#pragma once

#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace mdpp::ui {

// Sizes are in dialog units, which follow the font and DPI.
class Dialog {
public:
    Dialog(const wchar_t* title, short width, short height);
    // procedure receives WM_INITDIALOG with parameter in lParam.
    INT_PTR Run(HINSTANCE instance, HWND parent, DLGPROC procedure, void* parameter);

private:
    std::vector<WORD> template_;
};

// Creates a control inside a dialog, using the dialog's font.
HWND AddControl(HWND dialog, const wchar_t* type, const std::wstring& text, DWORD style, RECT units, int id, DWORD extendedStyle = 0);

// MessageBox in the app's look. Takes the same flags for buttons and icon.
int ShowMessage(HWND parent, HINSTANCE instance, const std::wstring& text, UINT flags);

// Answers the messages with which standard controls ask for their colours.
// Empty for any other message.
std::optional<LRESULT> ColorControls(UINT message, WPARAM w, LPARAM l);

} // namespace mdpp::ui
