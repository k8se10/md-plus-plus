// SPDX-License-Identifier: MIT
#include "mdp.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../convert/mdp_to_markdown.h"
#include "../markdown/gfm.h"
#include "../markup/document_tree.h"
#include "../mdp/data_block.h"
#include "../mdp/document_type.h"
#include "../mdp/version.h"
#include "safe_html.h"

using namespace mdpp;

struct mdp_document {
    std::string source;
    mdp::DocumentType type;
    convert::MdpResult styled; // As HTML inside Markdown.
    std::vector<std::pair<int, std::string>> notes;
    bool parsed = false, full = false, webPictures = false;
    std::string unsafe, html, markdown;
};

namespace {

template <typename Work>
auto Guarded(Work work) -> decltype(work()) {
    try {
        return work();
    } catch (...) { // Only memory can run out; nothing may leave through a C function.
        return {};
    }
}

const char* Give(const std::string& text, size_t* size) {
    if (size) *size = text.size();
    return text.c_str();
}

const std::string& Unsafe(mdp_document& document) {
    if (!std::exchange(document.parsed, true)) {
        document.unsafe = document.type.language == "html" ? document.source : markdown::RenderUnsafeHtml(document.styled.markdown);
        bool dropped = false;
        const convert::Node tree = convert::ParseHtml(document.unsafe, &dropped);
        document.full = dropped || document.type.language == "html" || library::UsesFullHtml(tree);
    }
    return document.unsafe;
}

const char* PictureType(std::string_view path) {
    static const std::map<std::string, const char*, std::less<>> kTypes = {{"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"},
        {"webp", "image/webp"}, {"avif", "image/avif"}, {"svg", "image/svg+xml"}};
    const auto found = kTypes.find(convert::Lower(path.substr(path.rfind('.') + 1)));
    return found == kTypes.end() ? nullptr : found->second;
}

std::string PathInUrl(std::string_view path) {
    constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const char c : path) {
        const auto byte = static_cast<unsigned char>(c);
        if (isalnum(byte) || std::string_view("-._~/").find(c) != std::string_view::npos) out += c;
        else out.append("%").append(1, kHex[byte >> 4]).append(1, kHex[byte & 15]);
    }
    return out;
}

bool Within(const mdp_document* document, int index) { return document && index >= 0 && static_cast<std::size_t>(index) < document->styled.assets.size(); }

} // namespace

extern "C" {

int mdp_format_version(void) { return mdp::kFormatVersion; }

mdp_document* mdp_open(const char* text, size_t size) {
    return Guarded([&]() -> mdp_document* {
        auto document = std::make_unique<mdp_document>();
        if (text) document->source.assign(text, size);
        document->type = mdp::ReadDocumentType(document->source);
        document->styled = convert::ConvertMdp(document->source, {std::string(library::kAssetFolder), convert::StyleMode::AsHtml});
        for (std::string& each : document->styled.warnings) document->notes.emplace_back(MDP_NOTE_WARNING, std::move(each));
        for (std::string& each : document->styled.simplified) document->notes.emplace_back(MDP_NOTE_SIMPLIFIED, std::move(each));
        return document.release();
    });
}

void mdp_close(mdp_document* document) { delete document; }

int mdp_version(const mdp_document* document) { return document ? document->type.version : 0; }
const char* mdp_type(const mdp_document* document) { return document ? document->type.type.c_str() : ""; }
const char* mdp_language(const mdp_document* document) { return document ? document->type.language.c_str() : ""; }

const char* mdp_html(mdp_document* document, const char* base_url, const char* asset_prefix, unsigned options, size_t* size) {
    if (size) *size = 0;
    if (!document) return nullptr;
    return Guarded([&]() -> const char* {
        library::SafeOptions safe;
        safe.baseUrl = base_url ? base_url : "";
        safe.webPictures = (options & MDP_WEB_PICTURES) != 0;
        safe.asset = [&](const std::string& path, bool picture) -> std::string {
            for (const mdp::Attachment& each : document->styled.assets) {
                if (each.path != path) continue;
                const char* type = PictureType(path);
                if (picture && !type) return {};
                // Only pictures keep a real type: anything else must download, never open.
                return asset_prefix ? asset_prefix + PathInUrl(path) : std::string("data:") + (picture ? type : "application/octet-stream") + ";base64," + mdp::Base64(each.bytes);
            }
            return {};
        };
        library::SafeHtml made = library::WriteSafeHtml(convert::ParseHtml(Unsafe(*document)), safe);
        document->html = std::move(made.html);
        document->webPictures = made.webPictures;
        return Give(document->html, size);
    });
}

int mdp_uses_full_html(mdp_document* document) {
    return document ? Guarded([&] { return Unsafe(*document), document->full ? 1 : 0; }) : 0;
}
int mdp_has_web_pictures(const mdp_document* document) { return document && document->webPictures; }

const char* mdp_unsafe_html(mdp_document* document, size_t* size) {
    if (size) *size = 0;
    return document ? Guarded([&] { return Give(Unsafe(*document), size); }) : nullptr;
}

const char* mdp_markdown(mdp_document* document, const char* folder, size_t* size) {
    if (size) *size = 0;
    if (!document) return nullptr;
    return Guarded([&]() -> const char* {
        convert::MdpResult result = convert::ConvertMdp(document->source, {folder ? folder : "document.assets", convert::StyleMode::Drop});
        document->markdown = std::move(result.markdown);
        std::erase_if(document->notes, [](const auto& each) { return each.first == MDP_NOTE_SIMPLIFIED; });
        for (std::string& each : result.simplified) document->notes.emplace_back(MDP_NOTE_SIMPLIFIED, std::move(each));
        return Give(document->markdown, size);
    });
}

int mdp_asset_count(const mdp_document* document) { return document ? static_cast<int>(document->styled.assets.size()) : 0; }
const char* mdp_asset_path(const mdp_document* document, int index) { return Within(document, index) ? document->styled.assets[static_cast<std::size_t>(index)].path.c_str() : nullptr; }
const char* mdp_asset_bytes(const mdp_document* document, int index, size_t* size) {
    if (size) *size = 0;
    return Within(document, index) ? Give(document->styled.assets[static_cast<std::size_t>(index)].bytes, size) : nullptr;
}

int mdp_note_count(const mdp_document* document) { return document ? static_cast<int>(document->notes.size()) : 0; }
int mdp_note_kind(const mdp_document* document, int index) { return index >= 0 && index < mdp_note_count(document) ? document->notes[static_cast<std::size_t>(index)].first : 0; }
const char* mdp_note(const mdp_document* document, int index) {
    return index >= 0 && index < mdp_note_count(document) ? document->notes[static_cast<std::size_t>(index)].second.c_str() : nullptr;
}

} // extern "C"
