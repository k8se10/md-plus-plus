/* SPDX-License-Identifier: MIT
 * The MDP library: reads .mdp and Markdown and gives HTML that is safe to put in a
 * page. Plain C, so any language can use it. No files, no network, no globals: every
 * function may be called from any thread, as long as each document stays in one.
 *
 *   mdp_document* document = mdp_open(text, size);
 *   size_t length;
 *   const char* html = mdp_html(document, "https://example.com/docs/", NULL, 0, &length);
 *   ...
 *   mdp_close(document);
 *
 * Text is UTF-8. Every string ends with a zero byte, which the size leaves out, and
 * lives until mdp_close or the same function is called again. NULL means that there
 * was not enough memory. */
#ifndef MDP_H
#define MDP_H

#include <stddef.h>

#ifndef MDP_API
#ifdef __EMSCRIPTEN__
#define MDP_API __attribute__((used)) /* Reachable from JavaScript. */
#else
#define MDP_API
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mdp_document mdp_document;

/* The newest version of the MDP format that this library knows. */
MDP_API int mdp_format_version(void);

/* Never fails on bad input: what is wrong is said in the notes. */
MDP_API mdp_document* mdp_open(const char* text, size_t size);
MDP_API void mdp_close(mdp_document* document);

/* What the document says about itself: its version of the format (0: it does not say),
 * what it is ("webpage", "config"; often empty) and the language it is also a file in
 * ("ini"; often empty). */
MDP_API int mdp_version(const mdp_document* document);
MDP_API const char* mdp_type(const mdp_document* document);
MDP_API const char* mdp_language(const mdp_document* document);

enum {
    MDP_WEB_PICTURES = 1 /* Let pictures from other sites load. Each tells its site who opened the document. */
};

/* Safe HTML: nothing in it can run, load styles, send a form or leave its place in the
 * page. base_url, if not NULL, is where the document is: relative links and pictures
 * start from it. Packed files are put into the HTML, or, if asset_prefix is not NULL,
 * linked as asset_prefix and their path; serve anything but pictures as a download.
 * The looks are in viewer.css. */
MDP_API const char* mdp_html(mdp_document* document, const char* base_url, const char* asset_prefix, unsigned options, size_t* size);

/* 1 if the document uses more of HTML (styles, forms, scripts...). mdp_html leaves
 * those parts out; mdp-renderer.js shows them, sealed off, in a browser. */
MDP_API int mdp_uses_full_html(mdp_document* document);
/* 1 if there are pictures from other sites, as mdp_html last found. */
MDP_API int mdp_has_web_pictures(const mdp_document* document);

/* UNSAFE to show: the HTML before cleaning, for a caller with a sealed place for it.
 * Packed files are linked as mdp-asset/ and their path. */
MDP_API const char* mdp_unsafe_html(mdp_document* document, size_t* size);

/* Ordinary Markdown, for GitHub and other tools. Packed files are linked in folder. */
MDP_API const char* mdp_markdown(mdp_document* document, const char* folder, size_t* size);

/* The files packed in the document, drawings included. */
MDP_API int mdp_asset_count(const mdp_document* document);
MDP_API const char* mdp_asset_path(const mdp_document* document, int index);
MDP_API const char* mdp_asset_bytes(const mdp_document* document, int index, size_t* size);

/* One line for people about each problem found, and about each thing that ordinary
 * Markdown cannot say. */
enum { MDP_NOTE_WARNING = 1, MDP_NOTE_SIMPLIFIED = 2 };
MDP_API int mdp_note_count(const mdp_document* document);
MDP_API int mdp_note_kind(const mdp_document* document, int index);
MDP_API const char* mdp_note(const mdp_document* document, int index);

#ifdef __cplusplus
}
#endif

#endif
