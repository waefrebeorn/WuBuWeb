/* wubu_html.c -- HTML in, text and links out. See include/wubu_html.h. */
#include "wubu_html.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

/* Our own byte search and case-folding prefix compare: the project's rule is
 * C11 with POSIX feature macros only, so memmem/strncasecmp are not available
 * (and an implicit declaration of memmem returning int is a segfault waiting to
 * happen -- it did, in this file's first build). */
static const char *mem_find(const char *hay, size_t hlen, const char *needle, size_t nlen) {
    if (!hay || !needle || nlen == 0 || hlen < nlen) return NULL;
    for (size_t i = 0; i + nlen <= hlen; i++)
        if (hay[i] == needle[0] && memcmp(hay + i, needle, nlen) == 0) return hay + i;
    return NULL;
}
static int ci_prefix(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    return 1;
}

static void append(char *dst, size_t cap, size_t *o, const char *src, size_t n) {
    for (size_t i = 0; i < n && *o + 1 < cap; i++) dst[(*o)++] = src[i];
    dst[*o] = '\0';
}

/* Collapse runs of whitespace (including newlines from source formatting) so
 * extracted text reads like a page, not like the markup. */
static void append_text(char *dst, size_t cap, size_t *o, const char *src, size_t n) {
    for (size_t i = 0; i < n && *o + 1 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (*o > 0 && dst[*o - 1] != ' ') dst[(*o)++] = ' ';
        } else dst[(*o)++] = (char)c;
    }
    dst[*o] = '\0';
}

int wubu_html_entity_decode(const char *in, char *out, size_t n) {
    if (!in || !out || n == 0) return -1;
    size_t o = 0;
    for (const char *p = in; *p; p++) {
        if (*p != '&') { if (o + 1 >= n) return -1; out[o++] = *p; continue; }
        const char *semi = strchr(p, ';');
        if (!semi || semi - p > 12) { if (o + 1 >= n) return -1; out[o++] = '&'; continue; }
        char ent[16];
        size_t el = (size_t)(semi - p - 1);
        memcpy(ent, p + 1, el); ent[el] = '\0';
        char rep = 0;
        if (!strcmp(ent, "amp")) rep = '&';
        else if (!strcmp(ent, "lt")) rep = '<';
        else if (!strcmp(ent, "gt")) rep = '>';
        else if (!strcmp(ent, "quot")) rep = '"';
        else if (!strcmp(ent, "apos")) rep = '\'';
        else if (!strcmp(ent, "nbsp")) rep = ' ';
        else if (ent[0] == '#') {
            long v = 0;
            if (ent[1] == 'x' || ent[1] == 'X') v = strtol(ent + 2, NULL, 16);
            else v = strtol(ent + 1, NULL, 10);
            rep = (v > 0 && v < 128) ? (char)v : '?';
        } else { if (o + 1 >= n) return -1; out[o++] = '&'; continue; }
        if (o + 1 >= n) return -1;
        out[o++] = rep;
        p = semi;
    }
    out[o] = '\0';
    return (int)o;
}

/* Does the tag at p open one whose body must not reach the text? */
static int raw_element(const char *p, size_t len, const char **close_tag) {
    static const char *const raw[] = { "script", "style", "noscript", "template" };
    if (len < 2) return 0;
    for (size_t i = 0; i < sizeof raw / sizeof raw[0]; i++) {
        size_t n = strlen(raw[i]);
        if (len > n + 1 && ci_prefix(p + 1, raw[i], n)) {
            *close_tag = raw[i];
            return 1;
        }
    }
    return 0;
}

int wubu_html_extract(const char *html, size_t len, WubuPage *out) {
    if (!html || !out) return -1;
    memset(out, 0, sizeof *out);

    size_t ti = 0, xi = 0;
    int in_title = 0;
    for (size_t i = 0; i < len; ) {
        if (html[i] != '<') {
            size_t start = i;
            while (i < len && html[i] != '<') i++;
            char raw[4096];
            size_t rl = i - start;
            if (rl > sizeof raw - 1) rl = sizeof raw - 1;
            memcpy(raw, html + start, rl);
            raw[rl] = '\0';          /* the run is not NUL-terminated in the source */
            char dec[4096];
            if (wubu_html_entity_decode(raw, dec, sizeof dec) < 0) continue;
            if (in_title) append(out->title, sizeof out->title, &ti, dec, strlen(dec));
            else append_text(out->text, sizeof out->text, &xi, dec, strlen(dec));
            continue;
        }

        /* comment or declaration */
        if (len > i + 3 && html[i+1] == '!' ) {
            if (len > i + 3 && html[i+2] == '-' && html[i+3] == '-') {
                const char *end = mem_find(html + i, len - i, "-->", 3);
                i = end ? (size_t)(end - html) + 3 : len;
            } else {
                const char *end = memchr(html + i, '>', len - i);
                i = end ? (size_t)(end - html) + 1 : len;
            }
            continue;
        }

        /* end tag */
        if (len > i + 1 && html[i+1] == '/') {
            const char *end = memchr(html + i, '>', len - i);
            size_t close = end ? (size_t)(end - html) + 1 : len;
            if (len > i + 7 && ci_prefix(html + i + 2, "title", 5)) in_title = 0;
            if (xi > 0 && out->text[xi-1] != ' ') { out->text[xi++] = ' '; out->text[xi] = '\0'; }
            i = close;
            continue;
        }

        /* raw-text elements: skip the whole body */
        {
            const char *close_tag = NULL;
            if (raw_element(html + i, len - i, &close_tag)) {
                char needle[32];
                snprintf(needle, sizeof needle, "</%s", close_tag);
                const char *end = mem_find(html + i, len - i, needle, strlen(needle));
                if (!end) { i = len; continue; }
                const char *gt = memchr(end, '>', (size_t)((html + len) - end));
                i = gt ? (size_t)(gt - html) + 1 : len;
                continue;
            }
        }

        /* <title> */
        if (len > i + 7 && ci_prefix(html + i + 1, "title", 5)) {
            in_title = 1;
            const char *end = memchr(html + i, '>', len - i);
            i = end ? (size_t)(end - html) + 1 : len;
            continue;
        }

        /* <a href="..."> */
        if (len > i + 3 && (html[i+1] == 'a' || html[i+1] == 'A') &&
            (isspace((unsigned char)html[i+2]) || html[i+2] == '>')) {
            const char *gt = memchr(html + i, '>', len - i);
            const char *href = mem_find(html + i, ((gt ? (size_t)(gt - html) : len) - i), "href", 4);
            if (href && out->n_links < WUBU_HTML_MAX_LINKS) {
                const char *q = memchr(href, '"', (size_t)((gt ? (size_t)(gt - html) : len) - (size_t)(href - html)));
                if (q) {
                    const char *q2 = memchr(q + 1, '"', (size_t)((html + len) - (q + 1)));
                    if (q2) {
                        size_t n = (size_t)(q2 - q - 1);
                        if (n < sizeof out->links[0]) {
                            memcpy(out->links[out->n_links], q + 1, n);
                            out->links[out->n_links][n] = '\0';
                            out->n_links++;
                        }
                    }
                }
            }
            if (gt) { i = (size_t)(gt - html) + 1; continue; }
        }

        /* any other tag: skip it, but keep block boundaries as spaces */
        {
            const char *gt = memchr(html + i, '>', len - i);
            if (xi > 0 && out->text[xi-1] != ' ') { out->text[xi++] = ' '; out->text[xi] = '\0'; }
            i = gt ? (size_t)(gt - html) + 1 : len;
        }
    }
    /* trim */
    while (xi > 0 && out->text[xi-1] == ' ') out->text[--xi] = '\0';
    while (ti > 0 && out->title[ti-1] == ' ') out->title[--ti] = '\0';
    return 0;
}
