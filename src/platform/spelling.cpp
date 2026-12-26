#include "spelling.h"

#include <spellcheck.h>
#include <wrl/client.h>

#include <algorithm>

namespace mdpp::platform {
namespace {

using Microsoft::WRL::ComPtr;

ComPtr<ISpellCheckerFactory> Factory() {
    ComPtr<ISpellCheckerFactory> factory;
    CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    return factory;
}

std::vector<std::wstring> All(IEnumString* list) {
    std::vector<std::wstring> texts;
    for (PWSTR each = nullptr; list && list->Next(1, &each, nullptr) == S_OK; each = nullptr) {
        texts.emplace_back(each);
        CoTaskMemFree(each);
    }
    return texts;
}

// The user's own languages first, as Windows lists them.
std::wstring Usual(ISpellCheckerFactory& factory) {
    std::vector<std::wstring> wanted;
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(locale, ARRAYSIZE(locale))) wanted.emplace_back(locale);
    ULONG count = 0, size = 0;
    if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) && size > 1) {
        std::wstring names(size, L'\0');
        if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names.data(), &size)) {
            for (const wchar_t* at = names.c_str(); *at; at += wcslen(at) + 1) wanted.emplace_back(at);
        }
    }
    wanted.emplace_back(L"en-US");
    for (const std::wstring& each : wanted) {
        BOOL known = FALSE;
        if (SUCCEEDED(factory.IsSupported(each.c_str(), &known)) && known) return each;
    }
    return {};
}

} // namespace

struct Speller::Inside {
    ComPtr<ISpellChecker> checker;
    std::wstring language;
};

Speller::Speller(const std::wstring& language) : inside_(std::make_unique<Inside>()) {
    const auto factory = Factory();
    if (!factory) return;
    BOOL known = FALSE;
    inside_->language = !language.empty() && SUCCEEDED(factory->IsSupported(language.c_str(), &known)) && known ? language : Usual(*factory.Get());
    if (!inside_->language.empty()) factory->CreateSpellChecker(inside_->language.c_str(), &inside_->checker);
}
Speller::~Speller() = default;
Speller::Speller(Speller&&) noexcept = default;

bool Speller::Ready() const { return inside_->checker != nullptr; }
std::wstring Speller::Language() const { return inside_->language; }

std::vector<std::pair<std::size_t, std::size_t>> Speller::Wrong(const std::wstring& text) const {
    std::vector<std::pair<std::size_t, std::size_t>> places;
    ComPtr<IEnumSpellingError> errors;
    if (!Ready() || text.empty() || FAILED(inside_->checker->Check(text.c_str(), &errors)) || !errors) return places;
    for (ComPtr<ISpellingError> each; errors->Next(&each) == S_OK; each.Reset()) {
        ULONG begin = 0, size = 0;
        CORRECTIVE_ACTION action{};
        each->get_StartIndex(&begin);
        each->get_Length(&size);
        each->get_CorrectiveAction(&action);
        // A word that stands there twice is no misspelling, and what lies between can be something we left out.
        if (action != CORRECTIVE_ACTION_DELETE && size > 0 && begin + size <= text.size()) places.emplace_back(begin, size);
    }
    return places;
}

std::vector<std::wstring> Speller::Suggestions(const std::wstring& word) const {
    ComPtr<IEnumSpellingError> errors;
    if (!Ready() || word.empty()) return {};
    ComPtr<ISpellingError> first;
    if (FAILED(inside_->checker->Check(word.c_str(), &errors)) || !errors || errors->Next(&first) != S_OK) return {}; // The word is right.
    CORRECTIVE_ACTION action{};
    PWSTR instead = nullptr;
    if (SUCCEEDED(first->get_CorrectiveAction(&action)) && action == CORRECTIVE_ACTION_REPLACE && SUCCEEDED(first->get_Replacement(&instead)) && instead) { // Windows is sure of some.
        std::vector<std::wstring> one{instead};
        CoTaskMemFree(instead);
        return one;
    }
    ComPtr<IEnumString> list;
    if (FAILED(inside_->checker->Suggest(word.c_str(), &list))) return {};
    return All(list.Get());
}

void Speller::Add(const std::wstring& word) {
    if (Ready()) inside_->checker->Add(word.c_str());
}

std::vector<std::pair<std::wstring, std::wstring>> SpellingLanguages() {
    std::vector<std::pair<std::wstring, std::wstring>> languages;
    ComPtr<IEnumString> list;
    if (const auto factory = Factory(); !factory || FAILED(factory->get_SupportedLanguages(&list))) return languages;
    for (const std::wstring& tag : All(list.Get())) {
        wchar_t name[128] = {};
        GetLocaleInfoEx(tag.c_str(), LOCALE_SLOCALIZEDDISPLAYNAME, name, ARRAYSIZE(name));
        languages.emplace_back(tag, name[0] ? name : tag.c_str());
    }
    std::ranges::sort(languages, {}, &std::pair<std::wstring, std::wstring>::second);
    return languages;
}

} // namespace mdpp::platform
