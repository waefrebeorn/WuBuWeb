/* Tests: URL, HTTP message bytes, HTML extraction. No network, no files. */
#include "wubu_url.h"
#include "wubu_http.h"
#include "wubu_html.h"
#include <stdio.h>
#include <string.h>

static int g_pass, g_fail;
#define CHECK(c, m) do { if (c) { printf("  [PASS] %s\n", m); g_pass++; } \
                         else { printf("  [FAIL] %s (%s:%d)\n", m, __FILE__, __LINE__); g_fail++; } } while (0)

static void test_url(void) {
    WubuUrl u, r;
    printf("\n[url]\n");
    CHECK(wubu_url_parse("https://example.com/a/b?x=1", &u) == 0, "absolute URL parses");
    CHECK(!strcmp(u.scheme, "https") && !strcmp(u.host, "example.com"), "scheme and host");
    CHECK(u.port == 443, "https default port");
    CHECK(!strcmp(u.path, "/a/b") && !strcmp(u.query, "x=1"), "path and query split");
    CHECK(wubu_url_parse("http://h:8080", &u) == 0 && u.port == 8080 && !strcmp(u.path, "/"),
          "explicit port and default path");
    CHECK(wubu_url_parse("http://user:pw@h/p", &u) == 0 && !strcmp(u.host, "h"),
          "userinfo is dropped from the host");
    CHECK(wubu_url_parse("no-scheme", &u) != 0, "a URL without a scheme is refused");

    wubu_url_parse("https://h/a/b/c?q=1", &u);
    CHECK(wubu_url_resolve(&u, "../d?z=2", &r) == 0 &&
          !strcmp(r.path, "/a/d") && !strcmp(r.query, "z=2"), "relative ../d resolves");
    CHECK(wubu_url_resolve(&u, "/root", &r) == 0 && !strcmp(r.path, "/root"), "root-relative");
    CHECK(wubu_url_resolve(&u, "?n=9", &r) == 0 && !strcmp(r.path, "/a/b/c") &&
          !strcmp(r.query, "n=9"), "query-only keeps the path");
    CHECK(wubu_url_resolve(&u, "https://other/x", &r) == 0 && !strcmp(r.host, "other"),
          "absolute href wins");
    CHECK(wubu_url_resolve(&u, "./x/../y", &r) == 0 && !strcmp(r.path, "/a/b/y"),
          "dot segments collapse");

    char buf[128];
    CHECK(wubu_url_decode("a%20b%2Fc", buf, sizeof buf) == 5 && !strcmp(buf, "a b/c"),
          "percent-decode");
    CHECK(wubu_url_decode("bad%2", buf, sizeof buf) < 0, "a truncated escape is an error");
    CHECK(wubu_url_encode("a b/c", buf, sizeof buf) == 9 && !strcmp(buf, "a%20b%2Fc"),
          "percent-encode the unreserved set only");
    wubu_url_parse("https://h/p?q=1", &u);
    CHECK(wubu_url_tostring(&u, buf, sizeof buf) > 0 && !strcmp(buf, "https://h/p?q=1"),
          "round-trip to string");
}

static void test_http(void) {
    printf("\n[http]\n");
    const char *head =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Content-Length: 42\r\n"
        "X-Test: one\r\n\r\n";
    WubuHttpHead h;
    CHECK(wubu_http_parse_head(head, strlen(head), &h) == 0, "response head parses");
    CHECK(h.status == 200 && !strcmp(h.reason, "OK"), "status and reason");
    CHECK(!strcmp(h.content_type, "text/html"), "content-type without parameters");
    CHECK(h.content_length == 42, "content-length");
    CHECK(wubu_http_parse_head("garbage\r\n\r\n", 11, &h) != 0, "a non-HTTP head is refused");
    CHECK(wubu_http_parse_head(head, 10, &h) != 0, "an incomplete head is refused");

    const char *ch =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n";
    CHECK(wubu_http_parse_head(ch, strlen(ch), &h) == 0 && h.chunked, "chunked flag");

    char v[64];
    CHECK(wubu_http_header(head, strlen(head), "x-test", v, sizeof v) == 0 && !strcmp(v, "one"),
          "header lookup is case-insensitive");

    WubuUrl u;
    wubu_url_parse("https://h/p?q=1", &u);
    char req[512];
    int n = wubu_http_build_get(&u, req, sizeof req);
    CHECK(n > 0 && !strncmp(req, "GET /p?q=1 HTTP/1.1\r\n", 21), "request line");
    CHECK(strstr(req, "Host: h\r\n") != NULL, "Host header without the default port");
    CHECK(strstr(req, "Connection: close") != NULL, "connection closes: no keep-alive state");

    char body[256];
    const char *stream = "5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n";
    long bl = wubu_http_unchunk(stream, strlen(stream), body, sizeof body);
    CHECK(bl == 11 && !strcmp(body, "hello world"), "chunked body decodes");
    CHECK(wubu_http_unchunk("5\r\nhel", 7, body, sizeof body) < 0, "a truncated chunk is an error");
}

static void test_html(void) {
    printf("\n[html]\n");
    const char *doc =
        "<!doctype html><html><head><title>Hi &amp; bye</title>"
        "<style>body{color:red}</style><script>var x = 1 < 2;</script></head>"
        "<body><p>Hello <b>world</b>&nbsp;!</p>"
        "<a href=\"/one\">One</a> <a href=\"two?x=1\">Two</a>"
        "<!-- a comment --></body></html>";
    WubuPage p;
    CHECK(wubu_html_extract(doc, strlen(doc), &p) == 0, "document extracts");
    CHECK(!strcmp(p.title, "Hi & bye"), "title is entity-decoded");
    CHECK(strstr(p.text, "Hello world") != NULL, "visible text kept");
    CHECK(strstr(p.text, "color:red") == NULL, "style body is NOT text");
    CHECK(strstr(p.text, "var x") == NULL, "script body is NOT text");
    CHECK(strstr(p.text, "a comment") == NULL, "comments are dropped");
    CHECK(p.n_links == 2 && !strcmp(p.links[0], "/one") && !strcmp(p.links[1], "two?x=1"),
          "both hrefs collected verbatim (resolution is the caller's job)");

    char buf[64];
    CHECK(wubu_html_entity_decode("&lt;x&gt; &#65;&#x42;", buf, sizeof buf) > 0 &&
          !strcmp(buf, "<x> AB"), "named and numeric entities");
    CHECK(wubu_html_extract("<p>unclosed", 10, &p) == 0, "truncated markup does not fail");
}

int main(void) {
    printf("=== WuBuWeb test ===\n");
    test_url();
    test_http();
    test_html();
    printf("\n=== %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
