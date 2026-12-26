// Windows' own spell checker, with the languages and the dictionary the user has there.
// Needs COM on the thread that uses it.
#pragma once

#include <windows.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mdpp::platform {

class Speller {
public:
    explicit Speller(const std::wstring& language); // Empty: the user's own.
    ~Speller();
    Speller(Speller&&) noexcept;

    bool Ready() const;             // False if Windows has no dictionary for the language.
    std::wstring Language() const;  // "en-GB".
    std::vector<std::pair<std::size_t, std::size_t>> Wrong(const std::wstring& text) const; // Where, and how long.
    std::vector<std::wstring> Suggestions(const std::wstring& word) const;
    void Add(const std::wstring& word); // To the user's dictionary, which other apps use too.

private:
    struct Inside;
    std::unique_ptr<Inside> inside_;
};

std::vector<std::pair<std::wstring, std::wstring>> SpellingLanguages(); // Tag and name, by name.

} // namespace mdpp::platform
