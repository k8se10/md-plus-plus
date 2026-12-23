/* The library's header must be plain C. */
#include <string.h>

#include "../src/library/mdp.h"

int UseFromC(void) {
    const char* text = "**Hi**";
    size_t size = 0;
    mdp_document* document = mdp_open(text, strlen(text));
    const char* html = mdp_html(document, NULL, NULL, 0, &size);
    const int wrong = html == NULL || strcmp(html, "<p><strong>Hi</strong></p>\n") != 0 || size != strlen(html);
    mdp_close(document);
    return wrong;
}
