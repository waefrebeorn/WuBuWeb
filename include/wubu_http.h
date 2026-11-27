/* wubu_http.h -- HTTP/1.1 messages, as bytes.
 *
 * The supplicant lesson applied to the web: parse the protocol, do not shell out
 * to curl. Everything here is a pure function over a buffer, so the wire shape is
 * testable with canned bytes and no network.
 */
#ifndef WUBU_HTTP_H
#define WUBU_HTTP_H

#include <stddef.h>
#include "wubu_url.h"

typedef struct {
    int  status;
    char reason[64];
    char content_type[96];
    char location[512];
    long content_length;      /* -1 when absent */
    int  chunked;
    int  no_store;
} WubuHttpHead;

/* Parse a response head ("HTTP/1.1 200 OK\r\n...\r\n\r\n"). 0 ok, -1 malformed. */
int wubu_http_parse_head(const char *raw, size_t len, WubuHttpHead *out);

/* Case-insensitive header lookup inside a head. Returns 0 when found. */
int wubu_http_header(const char *raw, size_t len, const char *name, char *out, size_t n);

/* Build a GET request for a URL into out. Returns the length, or -1. */
int wubu_http_build_get(const WubuUrl *u, char *out, size_t n);

/* Decode a chunked body. Returns decoded length, or -1 on a malformed stream. */
long wubu_http_unchunk(const char *in, size_t inlen, char *out, size_t outcap);

#endif
