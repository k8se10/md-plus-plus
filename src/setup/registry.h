// The part of the registry that Places names. Used inside src/setup only.
#pragma once

#include <windows.h>

#include <string>

#include "install.h"

namespace mdpp::setup {

class Registry {
public:
    explicit Registry(const Places& places) : places_(places) {}
    void Set(const std::wstring& key, const wchar_t* name, const std::wstring& value) const {
        RegSetKeyValueW(places_.root, Path(key).c_str(), name, REG_SZ, value.c_str(), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    }
    void Set(const std::wstring& key, const wchar_t* name, DWORD value) const { RegSetKeyValueW(places_.root, Path(key).c_str(), name, REG_DWORD, &value, sizeof value); }
    std::wstring Get(const std::wstring& key, const wchar_t* name) const {
        wchar_t text[1024] = {};
        DWORD size = sizeof text;
        return RegGetValueW(places_.root, Path(key).c_str(), name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : L"";
    }
    void Drop(const std::wstring& key) const { RegDeleteTreeW(places_.root, Path(key).c_str()); }
    void Drop(const std::wstring& key, const wchar_t* name) const { RegDeleteKeyValueW(places_.root, Path(key).c_str(), name); }
    void Tidy(const std::wstring& key) const { // Removes it if there is nothing in it.
        DWORD keys = 1, values = 1;
        if (RegGetValueW(places_.root, Path(key).c_str(), nullptr, RRF_RT_ANY, nullptr, nullptr, nullptr) == ERROR_SUCCESS) return;
        HKEY open = nullptr;
        if (RegOpenKeyExW(places_.root, Path(key).c_str(), 0, KEY_READ, &open) != ERROR_SUCCESS) return;
        RegQueryInfoKeyW(open, nullptr, nullptr, nullptr, &keys, nullptr, nullptr, &values, nullptr, nullptr, nullptr, nullptr);
        RegCloseKey(open);
        if (keys == 0 && values == 0) RegDeleteKeyW(places_.root, Path(key).c_str());
    }
    std::wstring Path(const std::wstring& key) const { return places_.software + L"\\" + key; }

private:
    const Places& places_;
};

} // namespace mdpp::setup
