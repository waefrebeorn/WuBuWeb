/* wubu_html.h -- HTML in, reading text out.
 *
 * The first honest browser step is not JavaScript: it is showing what a page
 * SAYS. This tokenizer extracts a title, the visible text, and the links a user
 * could click, and it refuses to leak script/style bodies into the text.
 */
#ifndef WUBU_HTML_H
#define WUBU_HTML_H

#include <stddef.h>

#define WUBU_HTML_MAX_LINKS 32

typedef struct {
    char title[256];
    char text[8192];          /* collapsed, entity-decoded, no markup */
    int  n_links;
    char links[WUBU_HTML_MAX_LINKS][512];
} WubuPage;

/* Extract from an HTML document. Returns 0 ok, -1 bad args. Never overflows. */
int wubu_html_extract(const char *html, size_t len, WubuPage *out);

/* "&amp;" -> '&', numeric refs included. Returns the length, -1 on overflow. */
int wubu_html_entity_decode(const char *in, char *out, size_t n);

#endif
