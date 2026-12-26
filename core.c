#ifdef _WIN32
#define _WIN32_WINNT 0x0501
#define WINVER 0x0501
#include <winsock2.h>
#include <windows.h>
#include <conio.h>
#include <io.h>
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#include "bearssl.h"
#include "roots.h"
#else
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <ctype.h>
#include <stdarg.h>
#include <string.h>
#include <emmintrin.h>
#include <zlib.h>
#define MAX 786432
#define LEN(a) (sizeof(a) / sizeof(*(a)))
#define eq(a, b) (!strcasecmp(a, b))
#define starts(a, b) (!strncasecmp(a, b, strlen(b)))
static char book[700000], doc[MAX + 2], notes[16384],
    label[1024] = "Library / Sherlock Holmes", links[10][1024], response[MAX + 2], scratch[MAX + 2];
static int nlink, dirty, view, chatmode, webok;
#ifdef _WIN32
static HANDLE screen, old;
#endif
static void say(int color, const char *fmt, ...);
static void paint(void);
static void busy(const char *s);
static char *find(const char *s, const char *sub) {
    for (; *s; s++)
        if (starts(s, sub))
            return (char *)s;
    return NULL;
}
static void copy(char *a, const char *b, int n) {
    int l = strlen(b);
    if (l >= n)
        l = n - 1;
    memmove(a, b, l);
    a[l] = 0;
}
#include "tiny.h"
static void clean(char *s) {
    int j = 0, last = 1;
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        int c = *p;
        if (c >= 128) {
            if (c == 226 && p[1] == 128 && p[2]) {
                c = p[2] == 153 ? 39 : p[2] >= 156 ? 34 : 45;
                p += 2;
            } else
                continue;
        }
        if (c < 33 || c == 127) {
            if (!last)
                s[j++] = ' ';
            last = 1;
        } else {
            s[j++] = c;
            last = 0;
        }
    }
    if (j && s[j - 1] == ' ')
        j--;
    s[j] = 0;
}
static void strip(char *s) {
    char *d = s, *base = s;
    while (*s) {
        if (*s == '<') {
            char *e = strchr(s, '>');
            if (!e)
                break;
            const char *skip = starts(s, "<script")  ? "</script>"
                               : starts(s, "<style") ? "</style>"
                               : starts(s, "<svg")   ? "</svg>"
                                                     : NULL;
            if (skip) {
                s = find(e, skip);
                if (!s)
                    break;
                s += strlen(skip);
            } else
                s = e + 1;
            *d++ = ' ';
            continue;
        }
        const char *ent[] = {"&amp;", "&quot;", "&lt;", "&gt;", "&#39;", "&nbsp;", "&apos;"};
        if (*s == '&') {
            int i = 0;
            for (; i < 7; i++)
                if (starts(s, ent[i])) {
                    *d++ = "&\"<>' '"[i];
                    s += strlen(ent[i]);
                    break;
                }
            if (i < 7)
                continue;
        }
        *d++ = *s++;
    }
    *d = 0;
    clean(base);
}
static char *decode(char *p, char *d, int n) {
    int j = 0;
    while (*p && *p != '"') {
        int c = *p++ & 255;
        if (c == '\\' && *p) {
            c = *p++;
            if (strchr("nrtbf", c))
                c = ' ';
            else if (c == 'u' && strlen(p) >= 4) {
                char a[5];
                memcpy(a, p, 4);
                a[4] = 0;
                p += 4;
                c = strtol(a, 0, 16);
                if (c < 32 || c > 126)
                    c = ' ';
            }
        }
        if (j < n - 1)
            d[j++] = c;
    }
    d[j] = 0;
    return p + (*p != 0);
}
static char *field(char *p, const char *key) {
    while ((p = strstr(p, key))) {
        p += strlen(key);
        while (*p && strchr(" \r\n\t:", *p))
            p++;
        if (*p == '"')
            return p + 1;
    }
    return NULL;
}
static void encode(const char *q, char *out, int n) {
    while (*q && n > 4) {
        int c = *q++ & 255;
        if (isalnum(c) || c == '_' || c == '-' || c == '.') {
            *out++ = c;
            n--;
        } else {
            sprintf(out, "%%%02X", c);
            out += 3;
            n -= 3;
        }
    }
    *out = 0;
}
static void results(int wiki) {
    char *p = response;
    int count = 0;
    char title[512], snippet[1800], key[320], uri[1000];
    scratch[0] = 0;
    if (wiki) {
        while (count < 5 && (p = field(p, "\"key\""))) {
            p = decode(p, key, sizeof key);
            if (!(p = field(p, "\"title\"")))
                break;
            p = decode(p, title, sizeof title);
            if (!(p = field(p, "\"excerpt\"")))
                break;
            p = decode(p, snippet, sizeof snippet);
            strip(snippet);
            clean(title);
            encode(key, uri, sizeof uri);
            sprintf(links[count], "https://en.wikipedia.org/wiki/%.960s", uri);
            count++;
            sprintf(scratch + strlen(scratch), "[%d] %s. %s. ", count, title, snippet);
        }
    } else {
        while ((p = field(p, "\"text\"")) && strlen(scratch) < 50000) {
            p = decode(p, scratch + strlen(scratch), 64000);
            strcat(scratch, "\n");
        }
        p = scratch;
        while (count < 9 && (p = find(p, "URL: https://"))) {
            p += 5;
            size_t l = strcspn(p, " \t\r\n");
            if (l < 1024) {
                memcpy(links[count], p, l);
                links[count++][l] = 0;
            }
            p += l;
        }
        clean(scratch);
    }
    nlink = count;
    if (!count) {
        say(12, "No usable results. Try /wiki, /search or /load.");
        return;
    }
    webok = 1;
    strcpy(doc, scratch);
    strcpy(label, wiki ? "Wikipedia / results" : "Exa / results");
    view = 0;
    say(11, "RESULTS  /  open with /go 1 ... %d", count);
    for (int i = 0; i < count; i++)
        say(15, "%d  %s", i + 1, links[i]);
    say(7, "%.560s", doc);
}
static int parse(int len) {
    response[len] = 0;
    char *p = strstr(response, "\r\n\r\n");
    int code = 0;
    if (!p || sscanf(response, "HTTP/%*s %d", &code) != 1)
        return 0;
    *p = 0;
    p += 4;
    if (code != 200) {
        say(12, "HTTP %d  /  request stopped.", code);
        char *s = find(response, "\r\nlocation: ");
        if (s)
            say(7, "Redirect to %.*s", (int)strcspn(s + 12, "\r\n"), s + 12);
        return 0;
    }
    int zipped = find(response, "content-encoding: gzip") != NULL;
    if (find(response, "content-encoding: br"))
        return 0;
    char *end = response + len;
    int n = 0;
    if (find(response, "transfer-encoding: chunked")) {
        int final = 0;
        while (p < end) {
            char *z = strstr(p, "\r\n");
            if (!z)
                return 0;
            char *after;
            unsigned long l = strtoul(p, &after, 16);
            if (after == p || after > z)
                return 0;
            p = z + 2;
            if (!l) {
                final = 1;
                break;
            }
            if (l > MAX || end - p < (long)l + 2)
                return 0;
            memmove(response + n, p, l);
            n += l;
            p += l + 2;
        }
        if (!final)
            return 0;
    } else {
        char *s = find(response, "content-length: ");
        if (s && strtoul(s + 16, NULL, 10) != (unsigned long)(end - p))
            return 0;
        n = end - p;
        memmove(response, p, n);
    }
    if (zipped) {
        z_stream z = {0};
        z.next_in = (Bytef *)response;
        z.avail_in = n;
        z.next_out = (Bytef *)scratch;
        z.avail_out = MAX;
        if (inflateInit2(&z, 31) != Z_OK)
            return 0;
        int status = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        if (status != Z_STREAM_END)
            return 0;
        n = z.total_out;
        memcpy(response, scratch, n);
    }
    response[n] = 0;
    if (!n || memchr(response, 0, n))
        return 0;
    if (find(response, "anubis_challenge") || find(response, "anubis-challenge") ||
        find(response, "making sure you're not a bot") || find(response, "cf-chl-") ||
        find(response, "<title>Just a moment")) {
        say(14, "Access challenge. Use another result or /load a permitted copy.");
        return 0;
    }
    return 1;
}
#ifdef _WIN32
static int rd(void *s, unsigned char *b, size_t n) {
    int r = recv(*(SOCKET *)s, (char *)b, n, 0);
    return r > 0 ? r : -1;
}
static int wr(void *s, const unsigned char *b, size_t n) {
    int r = send(*(SOCKET *)s, (char *)b, n, 0);
    return r > 0 ? r : -1;
}
static int fetch(const char *url, const char *body) {
    static br_ssl_client_context sc;
    static br_x509_minimal_context xc;
    static unsigned char buf[BR_SSL_BUFSIZE_BIDI];
    br_sslio_context io;
    char host[256], req[8192];
    if (!starts(url, "https://") || strlen(url) > 3000)
        return 0;
    for (const char *s = url; *s; s++)
        if (*s <= 32 || *s >= 127 || *s == '\\')
            return 0;
    url += 8;
    int h = strcspn(url, "/");
    if (!h || h > 253)
        return 0;
    memcpy(host, url, h);
    host[h] = 0;
    for (int i = 0; i < h; i++)
        if (!isalnum(host[i]) && host[i] != '.' && host[i] != '-')
            return 0;
    struct hostent *he = gethostbyname(host);
    if (!he || he->h_length != 4) {
        say(12, "DNS lookup failed.");
        return 0;
    }
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(443);
    unsigned char *a = (unsigned char *)he->h_addr_list[0];
    if (!a || !a[0] || a[0] == 10 || a[0] == 127 || a[0] >= 224 || (a[0] == 169 && a[1] == 254) ||
        (a[0] == 172 && a[1] >= 16 && a[1] < 32) || (a[0] == 192 && (a[1] == 168 || !a[1])) ||
        (a[0] == 100 && a[1] >= 64 && a[1] < 128) || (a[0] == 198 && (a[1] == 18 || a[1] == 19)))
        return 0;
    memcpy(&addr.sin_addr, a, 4);
    SOCKET sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == INVALID_SOCKET)
        return 0;
    DWORD timeout = 10000, start = GetTickCount();
    int ok = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof timeout);
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (char *)&timeout, sizeof timeout);
    if (connect(sock, (struct sockaddr *)&addr, sizeof addr)) {
        say(12, "Connection failed.");
        goto done;
    }
    br_ssl_client_init_full(&sc, &xc, anchors, LEN(anchors));
    br_ssl_engine_set_versions(&sc.eng, BR_TLS12, BR_TLS12);
    br_ssl_engine_set_buffer(&sc.eng, buf, sizeof buf, 1);
    if (!br_ssl_client_reset(&sc, host, 0))
        goto done;
    br_sslio_init(&io, &sc.eng, rd, &sock, wr, &sock);
    snprintf(
        req, sizeof req,
        "%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: SebalaXP/2.1 (interactive CD text "
        "reader)\r\nConnection: close\r\nAccept-Encoding: gzip, identity\r\n%sContent-Length: "
        "%u\r\n\r\n%s",
        body ? "POST" : "GET", url[h] ? url + h : "/", host,
        body ? "Accept: application/json, text/event-stream\r\nContent-Type: application/json\r\n"
             : "",
        (unsigned)(body ? strlen(body) : 0), body ? body : "");
    if (br_sslio_write_all(&io, req, strlen(req)) < 0 || br_sslio_flush(&io) < 0) {
        say(12, "TLS error %d. Check clock, site and certificate.",
            br_ssl_engine_last_error(&sc.eng));
        goto done;
    }
    int len = 0;
    while (len < MAX && GetTickCount() - start < 35000) {
        int r = br_sslio_read(&io, response + len, MAX - len);
        if (r <= 0)
            break;
        len += r;
    }
    if (len < MAX && GetTickCount() - start < 35000)
        ok = parse(len);
done:
    closesocket(sock);
    return ok;
}
#else
static int fetch(const char *u, const char *b) {
    FILE *f = fopen("fixture", "rb");
    if (!f)
        return 0;
    int n = fread(response, 1, MAX, f);
    fclose(f);
    return parse(n);
}
#endif
static void web(int mode, const char *q) {
    webok = 0;
    char url[3100], post[1800], esc[1200];
    if (!*q)
        return;
    if (mode == 1) {
        strcpy(url, "https://en.wikipedia.org/w/rest.php/v1/search/page?limit=5&q=");
        encode(q, url + strlen(url), 1500);
    } else if (mode == 2) {
        int j = 0;
        for (; *q && j < 1196; q++) {
            if (*q == '"' || *q == '\\')
                esc[j++] = '\\';
            esc[j++] = *q;
        }
        esc[j] = 0;
        strcpy(url, "https://mcp.exa.ai/mcp");
        snprintf(post, sizeof post,
                 "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/"
                 "call\",\"params\":{\"name\":\"web_search_exa\",\"arguments\":{\"query\":\"%s\","
                 "\"numResults\":5,\"contextMaxCharacters\":9000}}}",
                 esc);
    } else
        copy(url, q, sizeof url);
    busy("HTTPS  /  connecting ...");
    if (!fetch(url, mode == 2 ? post : NULL)) {
        say(14, "Page unavailable. Try another source or /load.");
        return;
    }
    if (mode) {
        results(mode == 1);
        return;
    }
    strip(response);
    if (!*response) {
        say(14, "No readable text.");
        return;
    }
    strcpy(doc, response);
    copy(label, url, sizeof label);
    view = 0;
    say(11, "%s", label);
    say(7, "%.650s", doc);
    view = strlen(doc) > 650 ? 650 : strlen(doc);
}
static char *source(void) { return *doc ? doc : book; }
static char terms[24][40];
static int nt, overflow;
static int word(char **pp, char *w) {
    char *p = *pp;
    int n = 0;
    while (*p && !isalnum((unsigned char)*p))
        p++;
    while (isalnum((unsigned char)*p)) {
        if (n < 39)
            w[n++] = tolower(*p);
        p++;
    }
    *pp = p;
    w[n] = 0;
    return n;
}
static void tokenize(char *q) {
    overflow = nt = 0;
    char w[40], b[48];
    while (word(&q, w)) {
        if (nt == 24 || strlen(w) >= 39) {
            overflow = 1;
            break;
        }
        snprintf(b, sizeof b, " %s ", w);
        if (strstr(" a i s the this that what is was when where can could my your who why and an "
                   "are it how do does did have had has for of in on to me tell about please you "
                   "from with ",
                   b))
            continue;
        int i = 0;
        while (i < nt && !eq(w, terms[i]))
            i++;
        if (i == nt)
            strcpy(terms[nt++], w);
    }
}
typedef struct {
    char *s;
    int len;
    float score;
} Hit;
static int topicRelation(const char *line) {
    const char *split = find(line, " of ");
    if (!split || !*doc || !find(label, " | Simple Wikipedia"))
        return 0;
    split += 4;
    int n = strcspn(split, "?!.");
    return n > 1 && n < 500 && n < (int)strlen(label) && label[n] == ' ' && label[n + 1] == '|' &&
           !strncasecmp(label, split, n);
}
static int ranktext(char *text, int memory, int summary, int limit) {
    Hit hits[4] = {0};
    int df[24] = {0}, total = 0;
    char w[40];
    char *p = text;
    while (word(&p, w)) {
        total++;
        for (int i = 0; i < nt; i++)
            if (eq(w, terms[i]))
                df[i]++;
    }
    if (!summary && (!nt || (limit == 1 && overflow)))
        return 0;
    p = text;
    int index = 0;
    while (*p) {
        while (*p && isspace((unsigned char)*p))
            p++;
        if (!*p)
            break;
        char *start = p;
        while (*p && *p != '\n' && p - start < 510) {
            char c = *p++;
            if (!memory && strchr(".!?", c) && (*p == ' ' || *p == '"') && p - start > 45) {
                if (*p == '"')
                    p++;
                break;
            }
        }
        int len = p - start;
        char tmp[514];
        memcpy(tmp, start, len);
        tmp[len] = 0;
        char *t = tmp;
        unsigned mask = 0;
        float score = 0;
        int matched = 0;
        while (word(&t, w))
            for (int i = 0; i < nt; i++)
                if (eq(w, terms[i]) && !(mask & (1u << i))) {
                    mask |= 1u << i;
                    score += logf(1.0f + (float)total / (df[i] + 1));
                    matched++;
                }
        if (summary)
            score = len > 35 ? (1 + score) / (1 + .05f * index) : 0;
        else
            score *= matched / (1 + len * .001f);
        if (!summary && limit == 1 && (matched != nt || (nt == 1 && !memory && df[0] > 100)))
            score = 0;
        if (memory && matched < nt)
            score = 0;
        index++;
        for (int i = 0; i < limit; i++)
            if (score > hits[i].score) {
                for (int j = limit - 1; j > i; j--)
                    hits[j] = hits[j - 1];
                hits[i] = (Hit){start, len, score};
                break;
            }
    }
    if (!hits[0].s)
        return 0;
    if (!memory && text == doc && eq(label, "Exa / results")) {
        int match = -1;
        for (int j = 0; j < nlink; j++) {
            char *x = strstr(doc, links[j]);
            if (x && x <= hits[0].s)
                match = j;
        }
        if (match >= 0)
            say(11, "Result %d   %s", match + 1, links[match]);
    }
    say(11, limit == 1 ? "EXCERPT  /  %s" : "RANKED TEXT  /  %s", memory ? "MEMORY" : label);
    for (int i = 0; i < limit && hits[i].s; i++)
        say(15, "[byte %ld] %.*s", (long)(hits[i].s - text), hits[i].len, hits[i].s);
    if (!memory)
        view = hits[0].s - text + hits[0].len;
    return 1;
}
static char livefile[300] = "MIND.SAV", prevfile[300] = "OLD.SAV", nextfile[300] = "NEXT.SAV";
static int storage = 1;
static void initstorage(void) {
#ifdef _WIN32
    char dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("APPDATA", dir, sizeof dir);
    if (!n || n > MAX_PATH - 30) {
        storage = 0;
        return;
    }
    strcat(dir, "\\Sebala");
    if (!CreateDirectoryA(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        storage = 0;
        return;
    }
    sprintf(livefile, "%s\\MIND.SAV", dir);
    sprintf(prevfile, "%s\\OLD.SAV", dir);
    sprintf(nextfile, "%s\\NEXT.SAV", dir);
#endif
}
static int save(void) {
    if (!storage && dirty)
        return 0;
    if (!dirty)
        return 1;
    FILE *f = fopen(nextfile, "wb");
    if (!f)
        return 0;
    size_t n = strlen(notes);
    int ok = fwrite(notes, 1, n, f) == n;
    if (fflush(f))
        ok = 0;
#ifdef _WIN32
    if (_commit(_fileno(f)))
        ok = 0;
#endif
    if (fclose(f) || !ok)
        return 0;
    remove(prevfile);
    if (!access(livefile, 0) && rename(livefile, prevfile))
        return 0;
    if (rename(nextfile, livefile)) {
        rename(prevfile, livefile);
        return 0;
    }
    dirty = 0;
    return 1;
}
static void remember(char *q) {
    if (!*q || strlen(notes) + strlen(q) + 2 >= sizeof notes) {
        say(14, "Empty note or memory full.");
        return;
    }
    strcat(notes, q);
    strcat(notes, "\n");
    dirty = 1;
    say(10, save() ? "Stored in your local Sebala notebook."
                   : "RAM only. Check disk space and write protection. /save retries.");
}
static char *expr;
static int bad;
static double calc(int level, int depth) {
    if (depth > 32) {
        bad = 1;
        return 0;
    }
    while (*expr == ' ')
        expr++;
    double a;
    if (!level) {
        if (*expr == '(') {
            expr++;
            a = calc(2, depth + 1);
            if (*expr == ')')
                expr++;
            else
                bad = 1;
        } else {
            char *z;
            a = strtod(expr, &z);
            if (z == expr)
                bad = 1;
            expr = z;
        }
        return a;
    }
    a = calc(level - 1, depth + 1);
    while (!bad) {
        while (*expr == ' ')
            expr++;
        char c = *expr;
        if (!c || !strchr(level == 1 ? "*/" : "+-", c))
            break;
        expr++;
        double b = calc(level - 1, depth + 1);
        if (c == '/' && !b)
            bad = 1;
        else
            a = c == '+' ? a + b : c == '-' ? a - b : c == '*' ? a * b : a / b;
    }
    return a;
}
#include "local.h"
#include "cd.h"
static void help(void) {
    say(11, "/mode chat   conversation     /mode read   source excerpts (default)");
    say(7, "/study PROMPT   /model study   /sources NAME   /visit ID (online)");
    say(7, "/local TOPIC   offline encyclopedia   /pick 1   /free   release memory");
    say(7, "/load PATH    local text or HTML, up to 768 KiB     /book   /shelf");
    say(7, "/find WORDS   matching passages   /more   continue   /summary   key lines");
    say(11, "/ask PROMPT    /chat PROMPT    /new   forget turn   /model 135 or 360");
    say(7, "/write SEED  Tales 15M   /raw SEED  Nano    /temp 0.72   /model nano");
    say(7, "/calc (3+5)*4     /note TEXT     /notes     /save");
    say(11, "/research QUERY   search Exa and rank excerpts    /read WORDS   local");
    say(7, "/search QUERY   Exa    /wiki QUERY   Wikipedia    /go 1   open result");
    say(7, "/open https://...    public text & HTML only    /bench  /quit");
}
static void shelf(char *q) {
    const char *names[] = {"ALICE.GZ", "TIME.GZ", "MARS.GZ"};
    const char *titles[] = {"Alice's Adventures in Wonderland", "The Time Machine",
                            "The War of the Worlds"};
    int i = atoi(q);
    if (i < 1 || i > 3)
        i = 0;
    i--;
    if (i < 0 || i > 2) {
        say(11, "/book  Holmes     /shelf 1  Alice     /shelf 2  Time Machine     /shelf 3  War of "
                "the Worlds");
        return;
    }
    gzFile f = gzopen(names[i], "rb");
    if (!f) {
        say(14, "Extra books are available on the HD edition.");
        return;
    }
    int n = gzread(f, response, MAX);
    int ok = gzeof(f);
    if (gzclose(f) != Z_OK || !ok || n <= 0) {
        say(12, "Cannot read this volume.");
        return;
    }
    response[n] = 0;
    strcpy(doc, response);
    strcpy(label, titles[i]);
    view = 0;
    say(11, "%s  /  ask, /write or /more", label);
}
static void bench(void) {
#ifdef _WIN32
    MEMORYSTATUSEX m = {0};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m))
        say(11, "System RAM   %u MiB total   %u MiB free", (unsigned)(m.ullTotalPhys >> 20),
            (unsigned)(m.ullAvailPhys >> 20));
#endif
    if (model) {
        netbench();
        return;
    }
    busy("SSE2  /  timing 4 x 128 tokens ...");
    int id = 1;
    clock_t begin = clock();
    for (int j = 0; j < 4; j++) {
        id = 1;
        for (int p = 0; p < 128; p++) {
            step(id, p, 1);
            id = greedy();
        }
    }
    double sec = (clock() - begin) / (double)CLOCKS_PER_SEC;
    say(11, "Sebala  /  260,032 parameters   Q8   SSE2");
    if (sec > 0)
        say(15, "%.1f tokens/s   512 greedy steps   final token %d", 512 / sec, id);
    else
        say(7, "Timer resolution insufficient.");
    say(7, "Four 128-token runs. Disk access excluded.");
}
static int run(char *line) {
    clean(line);
    if (!*line)
        return 1;
    char cmd[520];
    copy(cmd, line, sizeof cmd);
    char *q = strchr(cmd, ' ');
    if (q)
        *q++ = 0;
    else
        q = cmd + strlen(cmd);
    if (eq(cmd, "/quit") || eq(cmd, "/exit")) {
        if (save())
            return 0;
        say(12, "Unsaved notes. /save to retry or /discard to quit.");
    } else if (eq(cmd, "/discard"))
        return 0;
    else if (eq(cmd, "/help") || eq(cmd, "?"))
        help();
    else if (eq(cmd, "/bench"))
        bench();
    else if (eq(cmd, "/model"))
        modelsCmd(q);
    else if (eq(cmd, "/study")) {
        if (!readStudy())
            say(12, "STUDY.BIN missing or invalid.");
        else if (selectnet(2, 0)) {
            int oldstudy = study;
            study = 1;
            generate(q, 1);
            study = oldstudy;
        }
    } else if (eq(cmd, "/sources") || eq(cmd, "/visit"))
        bibliography(q, eq(cmd, "/visit"));
    else if (eq(cmd, "/local"))
        offline(q, 0);
    else if (eq(cmd, "/pick")) {
        int j = atoi(q);
        if (j < 1 || j > choiceCount || !article(choices[j - 1], NULL))
            say(14, "Use /local TOPIC first.");
    } else if (eq(cmd, "/free")) {
        unload();
        releaseindex();
        say(10, "Large models and index released. Nano is ready.");
    } else if (eq(cmd, "/new")) {
        chatprev[0] = 0;
        common = 0;
        say(10, "Previous turn cleared.");
    } else if (eq(cmd, "/mode")) {
        if (eq(q, "chat"))
            chatmode = 1;
        if (eq(q, "read"))
            chatmode = 0;
        say(11, chatmode ? "CHAT  /  generated answers can be wrong."
                         : "READ  /  source excerpts only.");
    } else if (eq(cmd, "/ask") || eq(cmd, "/chat"))
        generate(q, eq(cmd, "/chat") ? 2 : 1);
    else if (eq(cmd, "/research")) {
        web(2, q);
        if (webok) {
            tokenize(q);
            if (!ranktext(doc, 0, 0, 1))
                say(14, "No exact keyword match. Check numbered sources.");
        }
    } else if (eq(cmd, "/read")) {
        if (topicRelation(q)) {
            say(11, "ARTICLE CONTEXT  /  %s", label);
            say(15, "%.850s", doc);
            view = 850;
            return 1;
        }
        tokenize(q);
        if (!ranktext(source(), 0, 0, 1))
            say(14, "Insufficient evidence in active text.");
    } else if (eq(cmd, "/save"))
        say(10, save() ? "Memory synced." : "Write failed.");
    else if (eq(cmd, "/note") || eq(cmd, "remember"))
        remember(q);
    else if (starts(line, "my name is ") || starts(line, "my favourite ") ||
             starts(line, "my favorite "))
        remember(line);
    else if (eq(cmd, "/notes")) {
        char *pos = notes;
        int j = 0;
        while (*pos) {
            char *e = strchr(pos, '\n');
            if (!e)
                e = pos + strlen(pos);
            say(7, "%d  %.*s", ++j, (int)(e - pos), pos);
            pos = e + (*e != 0);
        }
        if (!j)
            say(8, "No stored notes.");
    } else if (eq(cmd, "/temp")) {
        float v = atof(q);
        if (v >= .2 && v <= 1.4)
            temp = v;
        say(11, "Temperature %.2f", temp);
    } else if (eq(cmd, "/write") || eq(cmd, "write") || eq(cmd, "/raw")) {
        if (eq(cmd, "/raw")) {
            busy("Nano ...");
            compose(q, 1);
        } else
            generate(q, 0);
    } else if (eq(cmd, "/wiki") || eq(cmd, "/search") || eq(cmd, "/open")) {
        if (!*q)
            say(14, "Supply a query or URL.");
        else
            web(eq(cmd, "/wiki") ? 1 : eq(cmd, "/search") ? 2 : 0, q);
    } else if (eq(cmd, "/go")) {
        int i = atoi(q);
        if (i > 0 && i <= nlink)
            web(0, links[i - 1]);
        else
            say(14, "Choose a numbered search result.");
    } else if (eq(cmd, "/shelf"))
        shelf(q);
    else if (eq(cmd, "/book")) {
        *doc = 0;
        view = 0;
        strcpy(label, "Library / Sherlock Holmes");
        say(11, "%s", label);
    } else if (eq(cmd, "/load")) {
        if (!strncmp(q, "\\\\", 2) || !strncmp(q, "//", 2)) {
            say(14, "Use a local file.");
            return 1;
        }
        FILE *f = fopen(q, "rb");
        if (!f) {
            say(12, "Cannot read file. Use /load C:\\NOTES.TXT");
            return 1;
        }
        int n = fread(response, 1, MAX + 1, f);
        int err = ferror(f);
        fclose(f);
        response[n] = 0;
        if (err || !n || n > MAX || memchr(response, 0, n)) {
            say(12, "Expected text up to 768 KiB.");
            return 1;
        }
        if (find(q, ".htm"))
            strip(response);
        else
            clean(response);
        if (!*response) {
            say(12, "Empty text.");
            return 1;
        }
        strcpy(doc, response);
        copy(label, q, sizeof label);
        view = 0;
        say(11, "Loaded %d bytes. Ask a question or use /more.", n);
    } else if (eq(cmd, "/more")) {
        char *s = source();
        int n = strlen(s);
        if (view >= n) {
            say(8, "End. /more starts again.");
            view = 0;
        } else {
            say(15, "%.700s", s + view);
            view += 700;
        }
    } else if (eq(cmd, "/summary")) {
        char tmp[1200];
        copy(tmp, source(), sizeof tmp);
        tokenize(tmp);
        if (!ranktext(source(), 0, 1, 3)) {
            say(11, "EXCERPT  /  %s", label);
            say(7, "%.400s", source());
        }
    } else if (eq(cmd, "/calc") || (*line && strspn(line, "0123456789.+-*/ ()") == strlen(line))) {
        expr = eq(cmd, "/calc") ? q : line;
        bad = 0;
        double v = calc(2, 0);
        if (bad || *expr || !isfinite(v))
            say(12, "Check expression or division by zero.");
        else
            say(10, "= %.12g", v);
    } else if (eq(line, "hello") || eq(line, "hi") || eq(line, "hey") || eq(line, "who are you?"))
        say(11, "I'm Sebala. I can write short fiction, recall notes and find passages. F1 opens "
                "my tools.");
    else if (*cmd == '/' && !eq(cmd, "/find"))
        say(14, "Unknown command. F1 opens help.");
    else if (chatmode && *cmd != '/')
        generate(line, 2);
    else {
        tokenize(eq(cmd, "/find") ? q : line);
        if (!eq(cmd, "/find") && ranktext(notes, 1, 0, 1))
            return 1;
        if (!eq(cmd, "/find") && topicRelation(line)) {
            say(11, "ARTICLE CONTEXT  /  %s", label);
            say(15, "%.850s", doc);
            view = 850;
            return 1;
        }
        if (!eq(cmd, "/find") && !*doc && offline(line, 1))
            return 1;
        if (!ranktext(source(), 0, 0, eq(cmd, "/find") ? 3 : 1) &&
            (eq(cmd, "/find") || !*doc || !offline(line, 1)))
            say(14, "Insufficient evidence. Try /find WORDS or /wiki TOPIC.");
    }
    return 1;
}
static int plain = 1;
static char lines[512][75], input[512], status[80];
static int colors[512], count, back, pos;
static void say(int c, const char *fmt, ...) {
    char s[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    if (plain)
        puts(s);
    char *p = s;
    do {
        int k = strlen(p);
        if (k > 73) {
            k = 73;
            while (k > 0 && p[k] != ' ')
                k--;
            if (!k)
                k = 73;
        }
        int i = count++ % 512;
        memcpy(lines[i], p, k);
        lines[i][k] = 0;
        colors[i] = c;
        p += k;
        while (*p == ' ')
            p++;
    } while (*p);
    back = 0;
}
static void busy(const char *s) {
    copy(status, s, sizeof status);
    paint();
}
#ifdef _WIN32
static CHAR_INFO cells[25][80];
static void cell(int x, int y, int c, int ch) {
    cells[y][x].Char.UnicodeChar = ch;
    cells[y][x].Attributes = c;
}
static void put(int x, int y, int c, const char *s) {
    while (*s && x < 80)
        cell(x++, y, c, *s++ & 255);
}
static void frame(int t, int b, int c) {
    for (int x = 2; x < 78; x++) {
        cell(x, t, c, 0x2500);
        cell(x, b, c, 0x2500);
    }
    for (int y = t + 1; y < b; y++) {
        cell(1, y, c, 0x2502);
        cell(78, y, c, 0x2502);
    }
    cell(1, t, c, 0x250c);
    cell(78, t, c, 0x2510);
    cell(1, b, c, 0x2514);
    cell(78, b, c, 0x2518);
}
static void paint(void) {
    if (!screen)
        return;
    for (int y = 0; y < 25; y++)
        for (int x = 0; x < 80; x++)
            cell(x, y, y < 3 || y == 24 ? 0x17 : 7, ' ');
    put(3, 0, 0x1e, "/\\   /\\");
    put(3, 1, 0x1e, "| o.o |");
    put(3, 2, 0x1e, " \\_Y_/ ");
    put(12, 1, 0x1f, "S E B A L A");
    put(26, 1, 0x1b, "CD  /  XP");
    put(41, 1, 0x17, study ? "Study 135M" : models[model]);
    char s[120];
    snprintf(s, sizeof s, " %u B %s ", (unsigned)strlen(notes), dirty ? "RAM" : "SAVED");
    put(77 - strlen(s), 1, dirty ? 0x4f : 0x30, s);
    frame(4, 19, 8);
    snprintf(s, sizeof s, " %.55s ", label);
    put(4, 4, 11, s);
    put(65, 4, back ? 14 : 10, back ? " HISTORY " : chatmode ? " CHAT " : " READ ");
    int start = count - back - 14;
    if (start < 0)
        start = 0;
    for (int i = start; i < count - back && i < start + 14; i++) {
        int y = 5 + i - start;
        put(4, y, colors[i % 512], lines[i % 512]);
        if (colors[i % 512] == 14)
            cell(2, y, 14, 0x258c);
    }
    if (count > 14)
        cell(78, 18 - 13 * back / ((count > 512 ? 512 : count) - 14), 11, 0x2588);
    frame(20, 22, 11);
    put(4, 20, 11, " INPUT ");
    put(3, 21, 11, ">");
    int shift = pos > 69 ? pos - 69 : 0;
    if (status[0])
        put(5, 21, 14, status);
    else {
        snprintf(s, sizeof s, "%.71s", input + shift);
        put(5, 21, 15, s);
        cells[21][5 + pos - shift].Attributes = 0xb0;
    }
    put(2, 24, 0x1f,
        " F1 Help    F2 Write    F3 Search    F4 Notes    PgUp/Dn Scroll    F10 Quit ");
    SMALL_RECT r = {0, 0, 79, 24};
    WriteConsoleOutputW(screen, *cells, (COORD){80, 25}, (COORD){0, 0}, &r);
}
static void tui(void) {
    old = GetStdHandle(STD_OUTPUT_HANDLE);
    screen =
        CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  NULL, CONSOLE_TEXTMODE_BUFFER, NULL);
    if (screen == INVALID_HANDLE_VALUE) {
        screen = NULL;
        return;
    }
    SMALL_RECT r = {0, 0, 79, 24};
    SetConsoleScreenBufferSize(screen, (COORD){80, 25});
    SetConsoleWindowInfo(screen, TRUE, &r);
    SetConsoleScreenBufferSize(screen, (COORD){80, 25});
    CONSOLE_CURSOR_INFO ci = {20, FALSE};
    SetConsoleCursorInfo(screen, &ci);
    if (!SetConsoleActiveScreenBuffer(screen)) {
        CloseHandle(screen);
        screen = NULL;
    }
}
static void interact(void) {
    static char history[32][512];
    int h = 0, idx = 0;
    say(11, "SEBALA   /   CD 2.1   /   STUDY EDITION");
    say(7, "READ quotes the open text. /mode chat enables local conversation.");
    say(7, " ");
    say(15, "  ASK      /ask Explain how a floppy drive works.");
    say(15, "  STUDY    /study What is the capital of Ireland?   /sources Mill");
    say(15, "  LOCAL    /local Ireland   or   /local Central processing unit");
    say(15, "  SEARCH   /research Pentium 4   or   /wiki Pentium 4");
    say(7, " ");
    say(8, "/model 360 for quality   /model 135 for speed   F1 for all tools");
    while (1) {
        paint();
        int k = _getch(), n = strlen(input);
        if (!k || k == 224) {
            k = _getch();
            if (k == 59) {
                help();
                continue;
            }
            if (k == 60 || k == 61) {
                strcpy(input, k == 60 ? "/write " : "/search ");
                pos = strlen(input);
                continue;
            }
            if (k == 62) {
                char cmd[] = "/notes";
                run(cmd);
                continue;
            }
            if (k == 68) {
                char cmd[] = "/quit";
                if (!run(cmd))
                    break;
                continue;
            }
            if (k == 73 || k == 81) {
                int max = (count > 512 ? 512 : count) - 14;
                back += k == 73 ? 12 : -12;
                if (back > max)
                    back = max;
                if (back < 0)
                    back = 0;
                continue;
            }
            if (k == 72 || k == 80) {
                idx += k == 72 ? -1 : 1;
                if (idx < h - 32)
                    idx = h - 32;
                if (idx < 0)
                    idx = 0;
                if (idx > h)
                    idx = h;
                strcpy(input, idx == h ? "" : history[idx % 32]);
                pos = strlen(input);
            }
            if (k == 75 && pos)
                pos--;
            if (k == 77 && pos < n)
                pos++;
            if (k == 71)
                pos = 0;
            if (k == 79)
                pos = n;
            if (k == 83 && pos < n)
                memmove(input + pos, input + pos + 1, n - pos);
            continue;
        }
        if (k == 27) {
            pos = back = 0;
            input[0] = 0;
        } else if (k == 8 && pos) {
            memmove(input + pos - 1, input + pos, n - pos + 1);
            pos--;
        } else if (k == 13 && n) {
            strcpy(history[h++ % 32], input);
            idx = h;
            say(14, "> %s", input);
            if (!run(input))
                break;
            input[0] = status[0] = pos = 0;
        } else if (k >= 32 && k <= 126 && n < 510) {
            memmove(input + pos + 1, input + pos, n - pos + 1);
            input[pos++] = k;
        }
    }
    SetConsoleActiveScreenBuffer(old);
    CloseHandle(screen);
}
#else
static void paint(void) {}
#endif
int main(int argc, char **argv) {
#ifdef _WIN32
    char path[MAX_PATH] = {0};
    DWORD z = GetModuleFileNameA(NULL, path, sizeof path);
    if (!z || z >= MAX_PATH || !strrchr(path, '\\'))
        return 2;
    strrchr(path, '\\')[1] = 0;
    if (!SetCurrentDirectoryA(path))
        return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS);
    WSADATA ws;
    WSAStartup(MAKEWORD(2, 2), &ws);
#endif
    puts("SEBALA  /  Loading MIND.PZ ...");
    fflush(stdout);
    if (!load()) {
        puts("Cannot load MIND.PZ. Check the disk. Press Enter.");
        getchar();
        return 1;
    }
    initstorage();
    FILE *f = storage ? fopen(livefile, "rb") : NULL;
    if (storage && !f)
        f = fopen(prevfile, "rb");
    if (f) {
        size_t n = fread(notes, 1, sizeof notes - 1, f);
        notes[n] = 0;
        fclose(f);
    }
    srand((unsigned)time(NULL));
    if (argc > 1 && eq(argv[1], "--test")) {
        int a[512];
        int n = encodeprompt("Once upon a time", a);
        for (int i = 0; i < n; i++)
            step(a[i], i, 1);
        printf("Q8 %d %d %.5f\n", n, greedy(), logits[300]);
        return 0;
    }
#ifdef _WIN32
    if (argc == 1)
        tui();
    if (screen) {
        plain = 0;
        interact();
        releaseindex();
        unload();
        WSACleanup();
        return 0;
    }
#endif
    while (fgets(input, sizeof input, stdin)) {
        if (!run(input))
            break;
        fflush(stdout);
    }
    releaseindex();
    unload();
    return 0;
}
