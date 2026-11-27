/* wubu_url.h -- URLs, parsed once, resolved properly.
 *
 * A page's links are relative; a browser that cannot resolve "../x?y=1" against
 * "https://host/a/b/" is not a browser. This is the whole of that: parse an
 * absolute URL, resolve a reference against it, and percent-encode/decode.
 */
#ifndef WUBU_URL_H
#define WUBU_URL_H

#include <stddef.h>

typedef struct {
    char scheme[16];
    char host[128];
    int  port;             /* 80/443 filled in when the URL omits it */
    char path[1024];       /* always starts with '/' */
    char query[512];       /* without the '?' */
} WubuUrl;

/* Parse "scheme://host[:port][/path][?query]". 0 ok, -1 malformed. */
int wubu_url_parse(const char *in, WubuUrl *out);

/* Resolve a possibly-relative reference against a base. 0 ok, -1 malformed. */
int wubu_url_resolve(const WubuUrl *base, const char *href, WubuUrl *out);

/* %xx -> byte. Returns the decoded length, or -1 on a bad escape. */
int wubu_url_decode(const char *in, char *out, size_t n);

/* Byte -> %xx for anything outside the unreserved set. Returns length or -1. */
int wubu_url_encode(const char *in, char *out, size_t n);

/* "https://host:port/path?query" -- the form a request line needs. */
int wubu_url_tostring(const WubuUrl *u, char *out, size_t n);

#endif
