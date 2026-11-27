# WuBuWeb

The `~WuBu~` web layer — **C11, no dependencies beyond libc.**

WuBuOS had no browser in any repository it owns. This is the start of one, built
the way the rest of the ecosystem is built: parse the protocol yourself, prove it
with canned bytes, never shell out to `curl`.

## What works today (38 tests, `make test`)

| Module | What it does |
|---|---|
| `wubu_url` | parse `scheme://host[:port][/path][?query]`, resolve relative references (`../d`, `?q`, `//host`), collapse `.`/`..`, percent-encode/decode, render back to a string |
| `wubu_http` | parse a response head (status, reason, `Content-Type` minus parameters, `Content-Length`, `Transfer-Encoding: chunked`, `Location`, `Cache-Control: no-store`), case-insensitive header lookup, build a `GET`, decode a chunked body |
| `wubu_html` | tokenize HTML into a title, collapsed entity-decoded visible text, and the list of `href`s a user could click; `<script>`/`<style>`/comments never leak into the text |

Every one of these is a pure function over a buffer, so the wire shape is tested
with canned bytes and no network.

## What is deliberately not here yet

- **Transport.** No sockets, no TLS. The message layer is finished and tested;
  the next step is a `fetch()` over TCP with a TLS seam, so `https` arrives with a
  real certificate story instead of `-k`.
- **Layout and painting.** Extraction produces what a page *says*, not where it
  sits. A text-first page view can be built on this; boxes and CSS cannot.
- **JavaScript.** Out of scope until the reading path is honest.

## Design rules (the rest of `~WuBu~` follows these too)

1. One concern per file. `wubu_url.c` does not know what HTTP is.
2. No `_GNU_SOURCE`, no `memmem`, no `strncasecmp` — POSIX feature macros only, so
   the same file compiles in the OS. (The first build of `wubu_html.c` segfaulted
   precisely because an implicitly-declared `memmem` returned `int`.)
3. A refusal is a value, not a crash: every parse returns `-1` on malformed input,
   and malformed input is in the tests.
4. Text is not markup: a `<script>` body must never reach the reading surface.

## Build

```sh
make test     # builds and runs the 38 checks
```

## Provenance

Written from the specifications — RFC 9110/9112 for HTTP message syntax, the URL
and HTML tokenizer behaviour as described by their respective standards — with the
message-parsing primitives shaped by the API server written for
[slermes](https://github.com/waefrebeorn/slermes) (our own code, reimplemented for
the client side). No third-party source is copied. Claude and Cursor have not
contributed (see `PROVENANCE.md` in WuBuFederation).
