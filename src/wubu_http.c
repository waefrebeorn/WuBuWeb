/* wubu_http.c -- HTTP/1.1 message bytes. See include/wubu_http.h. */
#include "wubu_http.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

static const char *find_head_end(const char *raw, size_t len, size_t *body_off) {
    for (size_t i = 0; i + 3 < len; i++) {
        if (raw[i] == '\r' && raw[i+1] == '\n' && raw[i+2] == '\r' && raw[i+3] == '\n') {
            if (body_off) *body_off = i + 4;
            return raw + i;
        }
    }
    return NULL;
}

int wubu_http_parse_head(const char *raw, size_t len, WubuHttpHead *out) {
    if (!raw || !out) return -1;
    memset(out, 0, sizeof *out);
    out->content_length = -1;

    size_t body_off = 0;
    if (!find_head_end(raw, len, &body_off)) return -1;   /* incomplete head */

    /* status line: "HTTP/1.1 200 OK" */
    const char *eol = memchr(raw, '\n', len);
    if (!eol) return -1;
    if (strncmp(raw, "HTTP/", 5) != 0) return -1;
    const char *sp = strchr(raw, ' ');
    if (!sp || sp > eol) return -1;
    out->status = atoi(sp + 1);
    if (out->status < 100 || out->status > 599) return -1;
    const char *r = strchr(sp + 1, ' ');
    if (r) {
        r++;
        size_t n = (size_t)(eol - r);
        while (n && (r[n-1] == '\r' || r[n-1] == ' ')) n--;
        if (n >= sizeof out->reason) n = sizeof out->reason - 1;
        memcpy(out->reason, r, n);
        out->reason[n] = '\0';
    }

    /* headers */
    const char *p = eol + 1;
    while (p < raw + body_off - 2) {
        const char *le = memchr(p, '\n', (size_t)((raw + body_off) - p));
        if (!le || le == p || (le == p + 1 && *p == '\r')) break;
        const char *colon = memchr(p, ':', (size_t)(le - p));
        if (colon) {
            char name[64];
            size_t nl = (size_t)(colon - p);
            if (nl < sizeof name) {
                memcpy(name, p, nl); name[nl] = '\0';
                const char *v = colon + 1;
                while (v < le && (*v == ' ' || *v == '\t')) v++;
                size_t vl = (size_t)(le - v);
                while (vl && (v[vl-1] == '\r' || v[vl-1] == '\n' || v[vl-1] == ' ')) vl--;

                if (ci_eq(name, "content-type")) {
                    size_t k = 0;
                    while (k < vl && v[k] != ';' && k + 1 < sizeof out->content_type)
                        { out->content_type[k] = v[k]; k++; }
                    out->content_type[k] = '\0';
                } else if (ci_eq(name, "content-length")) {
                    out->content_length = strtol(v, NULL, 10);
                } else if (ci_eq(name, "transfer-encoding")) {
                    if (vl >= 7 && ci_eq("chunked", "chunked") && strncmp(v, "chunked", 7) == 0) out->chunked = 1;
                } else if (ci_eq(name, "location")) {
                    size_t k = vl < sizeof out->location - 1 ? vl : sizeof out->location - 1;
                    memcpy(out->location, v, k); out->location[k] = '\0';
                } else if (ci_eq(name, "cache-control")) {
                    if (strstr(v, "no-store")) out->no_store = 1;
                }
            }
        }
        p = le + 1;
    }
    return 0;
}

int wubu_http_header(const char *raw, size_t len, const char *name, char *out, size_t n) {
    if (!raw || !name || !out || n == 0) return -1;
    out[0] = '\0';
    size_t body_off = 0;
    if (!find_head_end(raw, len, &body_off)) return -1;
    const char *p = raw;
    const char *end = raw + body_off;
    while (p < end) {
        const char *le = memchr(p, '\n', (size_t)(end - p));
        if (!le) break;
        const char *colon = memchr(p, ':', (size_t)(le - p));
        if (colon) {
            size_t nl = (size_t)(colon - p);
            char hname[64];
            if (nl < sizeof hname) {
                memcpy(hname, p, nl); hname[nl] = '\0';
                if (ci_eq(hname, name)) {
                    const char *v = colon + 1;
                    while (v < le && (*v == ' ' || *v == '\t')) v++;
                    size_t vl = (size_t)(le - v);
                    while (vl && (v[vl-1] == '\r' || v[vl-1] == ' ')) vl--;
                    if (vl >= n) return -1;
                    memcpy(out, v, vl); out[vl] = '\0';
                    return 0;
                }
            }
        }
        p = le + 1;
    }
    return -1;
}

int wubu_http_build_get(const WubuUrl *u, char *out, size_t n) {
    if (!u || !out || n == 0) return -1;
    char host[192];
    int dp = (strcmp(u->scheme, "https") == 0) ? 443 : 80;
    if (u->port == dp) snprintf(host, sizeof host, "%s", u->host);
    else snprintf(host, sizeof host, "%s:%d", u->host, u->port);
    int r = snprintf(out, n,
        "GET %s%s%s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "User-Agent: WuBuWeb/0.1\r\n"
        "Accept: text/html,text/plain,*/*\r\n"
        "Accept-Encoding: identity\r\n"
        "Connection: close\r\n\r\n",
        u->path, u->query[0] ? "?" : "", u->query, host);
    if (r < 0 || (size_t)r >= n) return -1;
    return r;
}

long wubu_http_unchunk(const char *in, size_t inlen, char *out, size_t outcap) {
    if (!in || !out) return -1;
    size_t i = 0, o = 0;
    for (;;) {
        /* size line (hex, optional ;extensions) */
        size_t line_end = i;
        while (line_end + 1 < inlen && !(in[line_end] == '\r' && in[line_end+1] == '\n')) line_end++;
        if (line_end + 1 >= inlen) return -1;
        char sizebuf[32];
        size_t sn = 0;
        for (size_t k = i; k < line_end && sn + 1 < sizeof sizebuf; k++) {
            char c = in[k];
            if (c == ';') break;
            if (isxdigit((unsigned char)c)) sizebuf[sn++] = c;
            else if (c == ' ' || c == '\t') continue;
            else return -1;
        }
        sizebuf[sn] = '\0';
        if (sn == 0) return -1;
        long size = strtol(sizebuf, NULL, 16);
        i = line_end + 2;
        if (size == 0) break;                     /* last chunk */
        if (i + (size_t)size > inlen) return -1;  /* truncated */
        if (o + (size_t)size >= outcap) return -1;/* caller's buffer too small */
        memcpy(out + o, in + i, (size_t)size);
        o += (size_t)size;
        i += (size_t)size;
        if (i + 1 < inlen && in[i] == '\r' && in[i+1] == '\n') i += 2;
        else return -1;
    }
    out[o] = '\0';
    return (long)o;
}
