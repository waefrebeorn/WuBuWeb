/* wubu_url.c -- parse, resolve, encode. See include/wubu_url.h. */
#include "wubu_url.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>

static void lower(char *s) { for (; *s; s++) *s = (char)tolower((unsigned char)*s); }

static int default_port(const char *scheme) {
    if (strcmp(scheme, "https") == 0) return 443;
    if (strcmp(scheme, "http") == 0)  return 80;
    return 0;
}

int wubu_url_parse(const char *in, WubuUrl *out) {
    if (!in || !out) return -1;
    memset(out, 0, sizeof *out);

    const char *sep = strstr(in, "://");
    if (!sep) return -1;
    size_t sl = (size_t)(sep - in);
    if (sl == 0 || sl >= sizeof out->scheme) return -1;
    memcpy(out->scheme, in, sl);
    out->scheme[sl] = '\0';
    lower(out->scheme);

    const char *p = sep + 3;
    /* userinfo@ is allowed and dropped: it is not part of where the host is. */
    const char *at = strchr(p, '@');
    const char *auth_end = p;
    while (*auth_end && *auth_end != '/' && *auth_end != '?' && *auth_end != '#') auth_end++;
    if (at && at < auth_end) p = at + 1;

    const char *host_end = p;
    if (*p == '[') {                       /* [ipv6] */
        host_end = strchr(p, ']');
        if (!host_end) return -1;
        host_end++;
    } else {
        while (*host_end && *host_end != ':' && *host_end != '/' &&
               *host_end != '?' && *host_end != '#') host_end++;
    }
    size_t hl = (size_t)(host_end - p);
    if (hl == 0 || hl >= sizeof out->host) return -1;
    memcpy(out->host, p, hl);
    out->host[hl] = '\0';
    lower(out->host);

    out->port = default_port(out->scheme);
    if (*host_end == ':') {
        int port = 0;
        for (host_end++; isdigit((unsigned char)*host_end); host_end++)
            port = port * 10 + (*host_end - '0');
        if (port <= 0 || port > 65535) return -1;
        out->port = port;
    }

    const char *path = host_end;
    if (*path != '/') strcpy(out->path, "/");
    else {
        size_t i = 0;
        while (path[i] && path[i] != '?' && path[i] != '#' && i + 1 < sizeof out->path) {
            out->path[i] = path[i]; i++;
        }
        out->path[i] = '\0';
    }
    const char *q = strchr(path, '?');
    if (q) {
        q++;
        size_t i = 0;
        while (q[i] && q[i] != '#' && i + 1 < sizeof out->query) { out->query[i] = q[i]; i++; }
        out->query[i] = '\0';
    }
    return 0;
}

/* Collapse "." and ".." in a path, in place-ish. */
static void normalize_path(char *path, size_t cap) {
    char tmp[1024];
    size_t n = 0;
    const char *p = path;
    while (*p && n + 2 < sizeof tmp) {
        if (p[0] == '.' && p[1] == '/') { p += 2; continue; }
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == '\0')) {
            /* Drop the trailing slash, then the whole previous segment:
             * "/a/b/" + ".." must become "/a", not "/a/b". */
            while (n > 0 && tmp[n - 1] == '/') n--;
            while (n > 0 && tmp[n - 1] != '/') n--;
            while (n > 0 && tmp[n - 1] == '/') n--;
            p += 2;
            continue;
        }
        tmp[n++] = *p++;
    }
    tmp[n] = '\0';
    if (n == 0) { snprintf(path, cap, "/"); return; }
    if (tmp[0] != '/') snprintf(path, cap, "/%s", tmp);
    else snprintf(path, cap, "%s", tmp);
}

int wubu_url_resolve(const WubuUrl *base, const char *href, WubuUrl *out) {
    if (!base || !href || !out) return -1;
    if (strstr(href, "://")) return wubu_url_parse(href, out);   /* absolute */

    *out = *base;
    if (href[0] == '/' && href[1] == '/') {                      /* scheme-relative */
        char tmp[1200];
        snprintf(tmp, sizeof tmp, "%s:%s", base->scheme, href);
        return wubu_url_parse(tmp, out);
    }
    if (href[0] == '/') {                                        /* root-relative */
        const char *q = strchr(href, '?');
        size_t n = q ? (size_t)(q - href) : strlen(href);
        if (n >= sizeof out->path) return -1;
        memcpy(out->path, href, n); out->path[n] = '\0';
        out->query[0] = '\0';
        if (q) snprintf(out->query, sizeof out->query, "%s", q + 1);
        normalize_path(out->path, sizeof out->path);
        return 0;
    }
    if (href[0] == '?') {                                        /* same path */
        snprintf(out->query, sizeof out->query, "%s", href + 1);
        return 0;
    }
    if (href[0] == '#') return 0;                                /* same page */

    /* relative: drop the last segment of the base path, then append */
    char joined[1200];
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", base->path);
    char *slash = strrchr(dir, '/');
    if (slash) slash[1] = '\0'; else snprintf(dir, sizeof dir, "/");
    snprintf(joined, sizeof joined, "%s%s", dir, href);

    const char *q = strchr(joined, '?');
    size_t n = q ? (size_t)(q - joined) : strlen(joined);
    if (n >= sizeof out->path) return -1;
    memcpy(out->path, joined, n); out->path[n] = '\0';
    out->query[0] = '\0';
    if (q) snprintf(out->query, sizeof out->query, "%s", q + 1);
    normalize_path(out->path, sizeof out->path);
    return 0;
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int wubu_url_decode(const char *in, char *out, size_t n) {
    if (!in || !out || n == 0) return -1;
    size_t o = 0;
    for (const char *p = in; *p; p++) {
        int v = 0;
        if (*p == '%') {
            int hi = hexval(p[1]), lo = hi < 0 ? -1 : hexval(p[2]);
            if (hi < 0 || lo < 0) return -1;
            v = hi * 16 + lo;
            p += 2;
        } else v = (unsigned char)*p;
        if (o + 1 >= n) return -1;
        out[o++] = (char)v;
    }
    out[o] = '\0';
    return (int)o;
}

int wubu_url_encode(const char *in, char *out, size_t n) {
    static const char hex[] = "0123456789ABCDEF";
    if (!in || !out || n == 0) return -1;
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p; p++) {
        int safe = (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                   (*p >= '0' && *p <= '9') || *p == '-' || *p == '.' ||
                   *p == '_' || *p == '~';
        if (safe) { if (o + 1 >= n) return -1; out[o++] = (char)*p; }
        else {
            if (o + 3 >= n) return -1;
            out[o++] = '%'; out[o++] = hex[*p >> 4]; out[o++] = hex[*p & 0xF];
        }
    }
    out[o] = '\0';
    return (int)o;
}

int wubu_url_tostring(const WubuUrl *u, char *out, size_t n) {
    if (!u || !out) return -1;
    int dp = default_port(u->scheme);
    int r = (u->port == dp)
        ? snprintf(out, n, "%s://%s%s%s", u->scheme, u->host, u->path,
                   u->query[0] ? "?" : "")
        : snprintf(out, n, "%s://%s:%d%s%s", u->scheme, u->host, u->port, u->path,
                   u->query[0] ? "?" : "");
    if (r < 0 || (size_t)r >= n) return -1;
    if (u->query[0]) {
        size_t l = strlen(out);
        if (l + strlen(u->query) + 1 >= n) return -1;
        memcpy(out + l, u->query, strlen(u->query) + 1);
    }
    return r;
}
