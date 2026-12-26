#include "study.h"
typedef struct {
    float s;
    unsigned char w[16];
} Block;
typedef struct {
    Block *q, *k, *v, *o, *u, *d, *g;
    float *a, *b;
} Layer;
typedef struct {
    int dim, mid, kv, nl, nh, voc, hs;
    Block *emb;
    Layer l[32];
    float *norm, *cache;
    unsigned char *raw;
    char *text[49152];
    float score[49152];
    int map[131072];
} Net;
static Net net;
static int model = 0;
static const char *models[] = {"Nano Q8", "Tales 15M Q4", "Smol 135M Q4", "Smol 360M Q4"};
static float pred[49152], cs[256][32], sn[256][32];
static unsigned hashstr(const char *p) {
    unsigned a = 5381;
    for (; *p; p++)
        a = a * 33 + (unsigned char)*p;
    return a & 131071;
}
static int tok(const char *p) {
    unsigned h = hashstr(p);
    while (net.map[h]) {
        int i = net.map[h] - 1;
        if (!strcmp(p, net.text[i]))
            return i;
        h = (h + 1) & 131071;
    }
    return -1;
}
static int mapped, common;
static int prior[768];
static char chatprev[600];
static unsigned char *reserveWeights(int bytes, int low) {
#ifdef _WIN32
    if (low) {
        char tmp[MAX_PATH], file[MAX_PATH];
        DWORD n = GetTempPathA(MAX_PATH, tmp);
        if (!n || n > MAX_PATH - 16 || !GetTempFileNameA(tmp, "SBL", 0, file))
            return NULL;
        HANDLE h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            DeleteFileA(file);
            return NULL;
        }
        HANDLE map = CreateFileMappingA(h, NULL, PAGE_READWRITE, 0, bytes, NULL);
        CloseHandle(h);
        if (!map)
            return NULL;
        unsigned char *r = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, bytes);
        CloseHandle(map);
        mapped = r != NULL;
        return r;
    }
#endif
    return malloc(bytes);
}
static void unload(void) {
#ifdef _WIN32
    if (mapped)
        UnmapViewOfFile(net.raw);
    else
#endif
        free(net.raw);
    mapped = common = study = 0;
    chatprev[0] = 0;
    free(net.cache);
    memset(&net, 0, sizeof net);
    model = 0;
}
static int avail(void) {
#ifdef _WIN32
    MEMORYSTATUSEX m = {0};
    m.dwLength = sizeof m;
    if (GlobalMemoryStatusEx(&m))
        return m.ullAvailPhys >> 20;
#endif
    return 512;
}
static int initnet(int mode) {
    Net *m = &net;
    int big = mode >= 2, large = mode == 3;
    int d = m->dim = large ? 960
                     : big ? 576
                           : 288,
        h = m->mid = large ? 2560
                     : big ? 1536
                           : 768,
        k = m->kv = large ? 320
                    : big ? 192
                          : 288;
    m->nl = large ? 32 : big ? 30 : 6;
    m->nh = large ? 15 : big ? 9 : 6;
    m->voc = big ? 49152 : 32000;
    m->hs = d / m->nh;
    int bytes = 4 + (m->voc * d / 32) * 20 +
                m->nl * ((2 * d * d + 2 * d * k + 3 * d * h) / 32 * 20 + 8 * d) + 4 * d;
    gzFile f = gzopen(large ? "LARGE.S4" : big ? "SMOL.S4" : "TALES.S4", "rb");
    if (!f)
        return 0;
    m->raw = reserveWeights(bytes + 1500000, avail() < (large ? 245 : big ? 105 : 18));
    m->cache = malloc(2 * m->nl * 256 * k * sizeof(float));
    if (!m->raw || !m->cache || gzread(f, m->raw, bytes) != bytes || memcmp(m->raw, "SCD1", 4)) {
        gzclose(f);
        return 0;
    }
    unsigned char *p = m->raw + 4;
#define GETMAT(dest, r, c)                                                                         \
    dest = (Block *)p;                                                                             \
    p += ((r) * (c) / 32) * 20
    GETMAT(m->emb, m->voc, d);
    for (int i = 0; i < m->nl; i++) {
        Layer *l = &m->l[i];
        l->a = (float *)p;
        p += 4 * d;
        GETMAT(l->q, d, d);
        GETMAT(l->k, k, d);
        GETMAT(l->v, k, d);
        GETMAT(l->o, d, d);
        l->b = (float *)p;
        p += 4 * d;
        GETMAT(l->u, h, d);
        GETMAT(l->d, d, h);
        GETMAT(l->g, h, d);
    }
#undef GETMAT
    m->norm = (float *)p;
    p += 4 * d;
    for (int i = 0; i < m->voc; i++) {
        int n;
        if (gzread(f, m->score + i, 4) != 4 || gzread(f, &n, 4) != 4 || n < 1 || n > 128 ||
            p + n + 1 > m->raw + bytes + 1500000 || gzread(f, p, n) != n) {
            gzclose(f);
            return 0;
        }
        p[n] = 0;
        m->text[i] = (char *)p;
        p += n + 1;
        if (!memchr(m->text[i], 0, n)) {
            unsigned j = hashstr(m->text[i]);
            while (m->map[j])
                j = (j + 1) & 131071;
            m->map[j] = i + 1;
        }
    }
    char c;
    int ok = gzread(f, &c, 1) == 0;
    if (gzclose(f) != Z_OK || !ok)
        return 0;
    for (int i = 0; i < 256; i++)
        for (int j = 0; j < m->hs / 2; j++) {
            double a = i * pow(big ? 100000. : 10000., -2. * j / m->hs);
            cs[i][j] = cos(a);
            sn[i][j] = sin(a);
        }
    model = mode;
    return 1;
}
static int selectnet(int m, int force) {
    if (m == model)
        return 1;
    if (m > 0 && avail() < 110)
        releaseindex();
    unload();
    if (!m)
        return 1;
    if (m > 1 && avail() < (m == 3 ? 245 : 105))
        say(14, "Low RAM. Temporary disk storage can make generation slow.");
    busy(m == 3   ? "Loading 360M. Please wait ..."
         : m == 2 ? "Loading SmolLM2 from CD ..."
                  : "Loading TinyStories from CD ...");
    if (!initnet(m)) {
        unload();
        say(12, "Model read failed. Check disc. Nano remains available.");
        return 0;
    }
    return 1;
}
static inline float hsum(__m128 a) {
    a = _mm_add_ps(a, _mm_movehl_ps(a, a));
    return _mm_cvtss_f32(_mm_add_ss(a, _mm_shuffle_ps(a, a, 1)));
}
static HOT void qmul(float *out, const Block *w, const float *x, int rows, int d) {
    short a[2560] AL;
    float peak = 1e-10f;
    for (int i = 0; i < d; i++)
        if (fabsf(x[i]) > peak)
            peak = fabsf(x[i]);
    __m128 mul = _mm_set1_ps(30000 / peak);
    __m128i mask = _mm_set1_epi8(15), bias = _mm_set1_epi16(8), zero = _mm_setzero_si128();
    for (int i = 0; i < d; i += 8)
        _mm_store_si128((__m128i *)(a + i),
                        _mm_packs_epi32(_mm_cvtps_epi32(_mm_mul_ps(_mm_loadu_ps(x + i), mul)),
                                        _mm_cvtps_epi32(_mm_mul_ps(_mm_loadu_ps(x + i + 4), mul))));
    for (int i = 0; i < rows; i++) {
        __m128 sum = _mm_setzero_ps();
        for (int j = 0; j < d; j += 32, w++) {
            __m128i v = _mm_loadu_si128((const __m128i *)w->w), b = _mm_and_si128(v, mask),
                    c = _mm_and_si128(_mm_srli_epi16(v, 4), mask);
#define MAD(t, half, off)                                                                          \
    _mm_madd_epi16(_mm_sub_epi16(_mm_unpack##half##_epi8(t, zero), bias),                          \
                   _mm_load_si128((__m128i *)(a + j + off)))
            __m128i u = _mm_add_epi32(_mm_add_epi32(MAD(b, lo, 0), MAD(b, hi, 8)),
                                      _mm_add_epi32(MAD(c, lo, 16), MAD(c, hi, 24)));
#undef MAD
            sum = _mm_add_ps(sum, _mm_mul_ps(_mm_cvtepi32_ps(u), _mm_set1_ps(w->s)));
        }
        out[i] = hsum(sum) * (peak / 30000);
    }
}
static void rms(float *z, float *x, float *w, int d) {
    float v = 0;
    for (int i = 0; i < d; i++)
        v += x[i] * x[i];
    v = 1 / sqrtf(v / d + 1e-5f);
    for (int i = 0; i < d; i++)
        z[i] = v * w[i] * x[i];
}
static HOT void infer(int id, int p, int output) {
    Net *m = &net;
    int d = m->dim, k = m->kv, h = m->mid, hs = m->hs;
    float x[960], z[960], q[960], att[960], u[2560], g[2560], s[256];
    Block *e = m->emb + id * (d / 32);
    for (int i = 0; i < d; i += 32, e++)
        for (int j = 0; j < 16; j++) {
            x[i + j] = e->s * ((e->w[j] & 15) - 8);
            x[i + j + 16] = e->s * ((e->w[j] >> 4) - 8);
        }
    for (int l = 0; l < m->nl; l++) {
        Layer *t = m->l + l;
        float *keys0 = m->cache + l * 512 * k, *vals = keys0 + 256 * k;
        rms(z, x, t->a, d);
        qmul(q, t->q, z, d, d);
        qmul(keys0 + p * k, t->k, z, k, d);
        qmul(vals + p * k, t->v, z, k, d);
        for (int a = 0; a < 2; a++)
            for (int off = 0; off < (a ? k : d); off += hs)
                for (int j = 0; j < hs / 2; j++) {
                    float *r = (a ? keys0 + p * k : q) + off;
                    int f = model >= 2 ? j : j * 2, b = model >= 2 ? j + hs / 2 : f + 1;
                    float x0 = r[f], x1 = r[b];
                    r[f] = x0 * cs[p][j] - x1 * sn[p][j];
                    r[b] = x1 * cs[p][j] + x0 * sn[p][j];
                }
        for (int a = 0; a < m->nh; a++) {
            int off = (a / (d / k)) * hs;
            float peak = -1e30f, sum = 0, *y = att + a * hs;
            for (int i = 0; i <= p; i++) {
                __m128 v = _mm_setzero_ps();
                for (int j = 0; j < hs; j += 4)
                    v = _mm_add_ps(v, _mm_mul_ps(_mm_loadu_ps(q + a * hs + j),
                                                 _mm_loadu_ps(keys0 + i * k + off + j)));
                s[i] = hsum(v) / sqrtf(hs);
                if (s[i] > peak)
                    peak = s[i];
            }
            memset(y, 0, hs * sizeof(float));
            for (int i = 0; i <= p; i++) {
                float v = expf(s[i] - peak);
                sum += v;
                for (int j = 0; j < hs; j += 4)
                    _mm_storeu_ps(y + j,
                                  _mm_add_ps(_mm_loadu_ps(y + j),
                                             _mm_mul_ps(_mm_set1_ps(v),
                                                        _mm_loadu_ps(vals + i * k + off + j))));
            }
            for (int j = 0; j < hs; j++)
                y[j] /= sum;
        }
        qmul(z, t->o, att, d, d);
        for (int j = 0; j < d; j++)
            x[j] += z[j];
        rms(z, x, t->b, d);
        qmul(u, t->u, z, h, d);
        qmul(g, t->g, z, h, d);
        for (int j = 0; j < h; j += 4) {
            __m128 v = _mm_loadu_ps(u + j);
            _mm_storeu_ps(u + j, _mm_div_ps(_mm_mul_ps(v, _mm_loadu_ps(g + j)),
                                            _mm_add_ps(_mm_set1_ps(1),
                                                       fast_exp(_mm_sub_ps(_mm_setzero_ps(), v)))));
        }
        qmul(z, t->d, u, d, h);
        for (int j = 0; j < d; j++)
            x[j] += z[j];
    }
    if (output) {
        rms(z, x, m->norm, d);
        if (study && model == 2)
            adjustStudy(z);
        qmul(pred, m->emb, z, m->voc, d);
    }
}
static int bpe(const char *str, int *v, int limit) {
    int n = 0;
    for (; *str; str++) {
        if (n >= limit)
            return -1;
        char word[2] = {*str, 0};
        int id = tok(word);
        if (id < 0)
            return -1;
        v[n++] = id;
    }
    for (;;) {
        int pos = -1, id = 0;
        float best = -1e30f;
        for (int i = 1; i < n; i++) {
            char pair[260];
            strcpy(pair, net.text[v[i - 1]]);
            strcat(pair, net.text[v[i]]);
            int k = tok(pair);
            if (k > 2 && net.score[k] > best) {
                best = net.score[k];
                id = k;
                pos = i;
            }
        }
        if (pos < 0)
            return n;
        v[pos - 1] = id;
        n--;
        memmove(v + pos, v + pos + 1, (n - pos) * sizeof(int));
    }
}
static int prompt(const char *q, int *ids) {
    if (model == 1) {
        char buf[550];
        snprintf(buf, sizeof buf, " %.500s", q);
        ids[0] = 1;
        int n = bpe(buf, ids + 1, 510);
        return n < 0 ? -1 : n + 1;
    }
    const char *parts[] = {
        "system\nYou are a helpful AI assistant named SmolLM, trained by Hugging Face",
        "\n",
        "user\n",
        q,
        "\n",
        "assistant\n"};
    int n = 0;
    for (int j = 0; j < 6; j++) {
        if (j == 0 || j == 2 || j == 5)
            ids[n++] = 1;
        if (j == 1 || j == 4)
            ids[n++] = 2;
        int k = bpe(parts[j], ids + n, 750 - n);
        if (k < 0)
            return -1;
        n += k;
    }
    return n;
}
static int nextid(int *a, int n, int greedyMode) {
    float top = -1e30f;
    int id = 2;
    for (int i = 0; i < net.voc; i++) {
        if (i == 1 || (!i && model == 1) || (model >= 2 && i > 2 && i < 17))
            continue;
        if (pred[i] > top)
            top = pred[id = i];
    }
    if (greedyMode)
        return id;
    for (int j = n > 48 ? n - 48 : 0; j < n; j++) {
        int i = a[j];
        if (i > 2 && strlen(net.text[i]) > 2)
            pred[i] -= .32f;
    }
    float sum = 0;
    for (int i = 2; i < net.voc; i++) {
        if ((model >= 2 && i > 2 && i < 17) || pred[i] < top - 3.8f)
            pred[i] = 0;
        else
            sum += (pred[i] = expf((pred[i] - top) / temp));
    }
    float r = sum * (rand() / (RAND_MAX + 1.0));
    for (int i = 2; i < net.voc; i++)
        if ((r -= pred[i]) < 0)
            return i;
    return id;
}
static int interrupted(void) {
#ifdef _WIN32
    if (screen && _kbhit()) {
        int ch = _getch();
        if (ch == 27)
            return 1;
        if (!ch || ch == 224)
            _getch();
    }
#endif
    return 0;
}
static void generate(const char *q, int instr) {
    if (!*q) {
        say(14, "Supply a prompt.");
        return;
    }
    if (instr && model < 2 && !selectnet(2, 0))
        return;
    if (!instr && model != 1 && !selectnet(1, 0)) {
        compose(q, 0);
        return;
    }
    char combined[1000];
    if (instr == 2 && *chatprev) {
        snprintf(combined, sizeof combined, "%.380s\nUser: %.500s", chatprev, q);
        q = combined;
    }
    int ids[768];
    if (strlen(q) > 620) {
        say(14, "Use /new or shorten the question.");
        return;
    }
    int n = prompt(q, ids), start = n;
    if (n < 1 || n > 192) {
        say(14, "Shorten the prompt. Limit 192 tokens including formatting.");
        return;
    }
    if (instr && study)
        say(14, "STUDY  /  generated interpretation, not a quotation or citation");
    say(13, instr ? "GENERATED  /  SmolLM2  /  verify claims independently"
                  : "FICTION  /  TinyStories 15M");
    char buf[4000] = "", msg[80];
    if (!instr)
        copy(buf, q, 512);
    int same = 0;
    while (same < common && same < start - 1 && ids[same] == prior[same])
        same++;
    common = same;
    for (int i = same; i < start - 1; i++) {
        if (!(i % 4)) {
            sprintf(msg, "Reading prompt  %d / %d    Esc cancels", i + 1, start);
            busy(msg);
        }
        if (interrupted()) {
            say(8, "Stopped.");
            return;
        }
        infer(ids[i], i, 0);
        prior[i] = ids[i];
        common = i + 1;
    }
    clock_t t = clock();
    while (n < 256 && n - start < 112) {
        if (interrupted())
            break;
        if (!((n - start) % 2)) {
            snprintf(msg, sizeof msg, "%.65s", strlen(buf) > 64 ? buf + strlen(buf) - 64 : buf);
            busy(*msg ? msg : "Generating ...");
        }
        infer(ids[n - 1], n - 1, 1);
        int id = nextid(ids, n, instr);
        if (id <= 2)
            break;
        ids[n++] = id;
        const char *s = net.text[id];
        if (model == 1 && id < 259)
            s = " ";
        int j = strlen(buf);
        while (*s && j < 3900) {
            unsigned char c = *s++;
            if (c >= 32 && c <= 126)
                buf[j++] = c;
            else if (c == '\n' || c == '\t')
                buf[j++] = ' ';
        }
        buf[j] = 0;
        if (n >= start + 12 && !memcmp(ids + n - 6, ids + n - 12, 6 * sizeof(int)))
            break;
        if (!instr && n - start > 68 && j && strchr(".!?", buf[j - 1]))
            break;
    }
    if (instr == 2 && *buf) {
        const char *lastq = strstr(q, "\nUser: ");
        snprintf(chatprev, sizeof chatprev, "User: %.100s\nAssistant: %.210s",
                 lastq ? lastq + 7 : q, buf);
    }
    if (n == 256 || n - start == 112)
        say(8, "Reached output limit.");
    say(15, "%s", *buf ? buf : "No completion returned.");
    double dt = (clock() - t) / (double)CLOCKS_PER_SEC;
    if (dt > 0)
        say(8, "%d generated tokens   %.2f tokens/s   prompt excluded", n - start,
            (n - start) / dt);
}
static void modelsCmd(char *q) {
    if (eq(q, "study")) {
        if (!readStudy()) {
            say(12, "STUDY.BIN missing or invalid.");
            return;
        }
        if (!selectnet(2, 0))
            return;
        study = 1;
        chatprev[0] = 0;
        common = 0;
    } else if (eq(q, "nano"))
        selectnet(0, 0);
    else if (eq(q, "tales"))
        selectnet(1, 0);
    else if (eq(q, "smol") || eq(q, "135")) {
        selectnet(2, 0);
        study = 0;
        chatprev[0] = 0;
        common = 0;
    } else if (eq(q, "360"))
        selectnet(3, 0);
    say(11, "Active  %s  %s", study ? "Study 135M Q4" : models[model],
        mapped ? "(disk backed)" : "");
    say(7, "/model study   /model 135   /model 360   /model tales   /model nano");
    say(7, "/ask uses Smol. /write uses Tales. /raw uses Nano.");
}
static void netbench(void) {
    common = 0;
    int id = 1;
    busy("Timing current model ...");
    clock_t t = clock();
    for (int i = 0; i < 16; i++) {
        infer(id, i, 1);
        id = nextid(NULL, 0, 1);
    }
    double sec = (clock() - t) / (double)CLOCKS_PER_SEC;
    say(11, "%s   16 greedy steps   %.2f tokens/s", models[model], 16 / (sec + .000001));
}
