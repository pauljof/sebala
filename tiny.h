#define AL __attribute__((aligned(16)))
#define HOT __attribute__((optimize("O3")))
typedef struct {
    short w[320 * 176];
    float s[860];
} Matrix;
static Matrix table, Q, K, V, O, U, D, G;
static float an[5][64], fn[5][64], last[64], keys[5][512][32], values[5][512][32], logits[512],
    rot[512][8], temp = .72f;
static char piece[512][10];
static float priority[512];
static int readmat(gzFile f, Matrix *a, int r, int d) {
    signed char b[176];
    int stride = (d + 15) & ~15;
    if (gzread(f, a->s, r * 4) != r * 4)
        return 0;
    for (int i = 0; i < r; i++) {
        if (!(a->s[i] > 0 && a->s[i] < 100) || gzread(f, b, d) != d)
            return 0;
        for (int j = 0; j < d; j++)
            a->w[i * stride + j] = b[j];
    }
    return 1;
}
static int load(void) {
    gzFile f = gzopen("MIND.PZ", "rb");
    if (!f)
        return 0;
    char magic[4];
    if (gzread(f, magic, 4) != 4 || memcmp(magic, "SB01", 4) || !readmat(f, &table, 512, 64) ||
        gzread(f, an, sizeof an) != sizeof an || !readmat(f, &Q, 320, 64) ||
        !readmat(f, &K, 160, 64) || !readmat(f, &V, 160, 64) || !readmat(f, &O, 320, 64) ||
        gzread(f, fn, sizeof fn) != sizeof fn || !readmat(f, &U, 860, 64) ||
        !readmat(f, &D, 320, 172) || !readmat(f, &G, 860, 64) || gzread(f, last, 256) != 256)
        return 0;
    int n;
    if (gzread(f, &n, 4) != 4 || n != 7)
        return 0;
    for (int i = 0; i < 512; i++) {
        if (gzread(f, priority + i, 4) != 4 || gzread(f, &n, 4) != 4 || n < 1 || n > 8 ||
            gzread(f, piece[i], n) != n)
            return 0;
    }
    for (int p = 0; p < 512; p++)
        for (int j = 0; j < 4; j++) {
            double a = p * pow(.1, j);
            rot[p][2 * j] = cos(a);
            rot[p][2 * j + 1] = sin(a);
        }
    n = gzread(f, book, sizeof(book) - 1);
    return n > 10000 && gzeof(f) && gzclose(f) == Z_OK;
}
static inline void normalize(float *out, const float *x, const float *w) {
    float ss = 0;
    for (int i = 0; i < 64; i++)
        ss += x[i] * x[i];
    float f = 1 / sqrtf(ss / 64 + .00001f);
    for (int i = 0; i < 64; i++)
        out[i] = x[i] * f * w[i];
}
static HOT void mm(float *y, const Matrix *m, int l, int rows, const float *x, int d) {
    short a[176] AL;
    float peak = 1e-12f;
    for (int i = 0; i < d; i++)
        if (fabsf(x[i]) > peak)
            peak = fabsf(x[i]);
    __m128 mul = _mm_set1_ps(30000 / peak);
    int stride = (d + 15) & ~15;
    for (int i = 0; i < d; i += 4) {
        __m128i z = _mm_cvtps_epi32(_mm_mul_ps(_mm_loadu_ps(x + i), mul));
        _mm_storel_epi64((__m128i *)(a + i), _mm_packs_epi32(z, z));
    }
    for (int i = d; i < stride; i++)
        a[i] = 0;
    const short *w = m->w + l * rows * stride;
    const float *s = m->s + l * rows;
    for (int i = 0; i < rows; i++, w += stride) {
        __m128i b = _mm_setzero_si128(), c = b;
        for (int j = 0; j < stride; j += 16) {
            b = _mm_add_epi32(b, _mm_madd_epi16(_mm_loadu_si128((const __m128i *)(w + j)),
                                                _mm_load_si128((const __m128i *)(a + j))));
            c = _mm_add_epi32(c, _mm_madd_epi16(_mm_loadu_si128((const __m128i *)(w + j + 8)),
                                                _mm_load_si128((const __m128i *)(a + j + 8))));
        }
        b = _mm_add_epi32(b, c);
        b = _mm_add_epi32(b, _mm_srli_si128(b, 8));
        b = _mm_add_epi32(b, _mm_srli_si128(b, 4));
        y[i] = _mm_cvtsi128_si32(b) * (peak / 30000) * s[i];
    }
}
static inline __m128 fast_exp(__m128 x) {
    x = _mm_min_ps(_mm_set1_ps(80), _mm_max_ps(x, _mm_set1_ps(-80)));
    __m128i n = _mm_cvtps_epi32(_mm_mul_ps(x, _mm_set1_ps(1.44269504f)));
    __m128 f = _mm_cvtepi32_ps(n);
    x = _mm_sub_ps(_mm_sub_ps(x, _mm_mul_ps(f, _mm_set1_ps(.693359375f))),
                   _mm_mul_ps(f, _mm_set1_ps(-.00021219444f)));
    __m128 t = _mm_set1_ps(1.f / 720);
#define POLY(c) t = _mm_add_ps(_mm_mul_ps(t, x), _mm_set1_ps(c))
    POLY(1.f / 120);
    POLY(1.f / 24);
    POLY(1.f / 6);
    POLY(.5f);
    POLY(1);
    POLY(1);
#undef POLY
    return _mm_mul_ps(t,
                      _mm_castsi128_ps(_mm_slli_epi32(_mm_add_epi32(n, _mm_set1_epi32(127)), 23)));
}
static HOT void step(int id, int p, int output) {
    float x[64], z[64], q[64], v[64], h[172], g[172], scores[512];
    for (int i = 0; i < 64; i++)
        x[i] = table.w[id * 64 + i] * table.s[id];
    for (int l = 0; l < 5; l++) {
        normalize(z, x, an[l]);
        mm(q, &Q, l, 64, z, 64);
        mm(keys[l][p], &K, l, 32, z, 64);
        mm(values[l][p], &V, l, 32, z, 64);
        for (int i = 0; i < 96; i += 2) {
            float *t = i < 64 ? q + i : keys[l][p] + (i - 64);
            float a = t[0], b = t[1], c = rot[p][i % 8], s = rot[p][i % 8 + 1];
            t[0] = a * c - b * s;
            t[1] = a * s + b * c;
        }
        for (int j = 0; j < 8; j++) {
            float peak = -1e30f, sum = 0;
            int off = (j / 2) * 8;
            __m128 q0 = _mm_loadu_ps(q + j * 8), q1 = _mm_loadu_ps(q + j * 8 + 4);
            for (int t = 0; t <= p; t++) {
                float *k = keys[l][t] + off;
                __m128 r = _mm_add_ps(_mm_mul_ps(q0, _mm_loadu_ps(k)),
                                      _mm_mul_ps(q1, _mm_loadu_ps(k + 4)));
                r = _mm_add_ps(r, _mm_movehl_ps(r, r));
                float a = _mm_cvtss_f32(_mm_add_ss(r, _mm_shuffle_ps(r, r, 1))) * .35355339f;
                scores[t] = a;
                if (a > peak)
                    peak = a;
            }
            __m128 a = _mm_setzero_ps(), b = a;
            int t0 = 0;
            for (; t0 + 3 <= p; t0 += 4)
                _mm_storeu_ps(scores + t0,
                              fast_exp(_mm_sub_ps(_mm_loadu_ps(scores + t0), _mm_set1_ps(peak))));
            for (; t0 <= p; t0++)
                scores[t0] = expf(scores[t0] - peak);
            for (int t = 0; t <= p; t++) {
                float w = scores[t];
                sum += w;
                float *r = values[l][t] + off;
                a = _mm_add_ps(a, _mm_mul_ps(_mm_set1_ps(w), _mm_loadu_ps(r)));
                b = _mm_add_ps(b, _mm_mul_ps(_mm_set1_ps(w), _mm_loadu_ps(r + 4)));
            }
            _mm_storeu_ps(v + 8 * j, _mm_mul_ps(a, _mm_set1_ps(1 / sum)));
            _mm_storeu_ps(v + 8 * j + 4, _mm_mul_ps(b, _mm_set1_ps(1 / sum)));
        }
        mm(z, &O, l, 64, v, 64);
        for (int i = 0; i < 64; i++)
            x[i] += z[i];
        normalize(z, x, fn[l]);
        mm(h, &U, l, 172, z, 64);
        mm(g, &G, l, 172, z, 64);
        for (int i = 0; i < 172; i += 4) {
            __m128 u = _mm_loadu_ps(h + i), e = fast_exp(_mm_sub_ps(_mm_setzero_ps(), u));
            _mm_storeu_ps(h + i, _mm_div_ps(_mm_mul_ps(u, _mm_loadu_ps(g + i)),
                                            _mm_add_ps(_mm_set1_ps(1), e)));
        }
        mm(z, &D, l, 64, h, 172);
        for (int i = 0; i < 64; i++)
            x[i] += z[i];
    }
    if (output) {
        normalize(z, x, last);
        mm(logits, &table, 0, 512, z, 64);
    }
}
static int lookup[1024];
static int tokenid(const char *s) {
    unsigned h = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        h = h * 131 + *p;
    h &= 1023;
    while (lookup[h] && strcmp(piece[lookup[h]], s))
        h = (h + 1) & 1023;
    return lookup[h] ? lookup[h] : -1;
}
static int pairid(int x, int y) {
    char both[24];
    strcpy(both, piece[x]);
    strcat(both, piece[y]);
    return tokenid(both);
}
static int encodeprompt(const char *s, int *a) {
    static int ready;
    if (!ready) {
        for (int i = 259; i < 512; i++) {
            unsigned h = 0;
            for (unsigned char *p = (unsigned char *)piece[i]; *p; p++)
                h = h * 131 + *p;
            h &= 1023;
            while (lookup[h])
                h = (h + 1) & 1023;
            lookup[h] = i;
        }
        ready = 1;
    }
    int n = 0, pairs[512];
    a[n++] = 1;
    a[n++] = tokenid(" ");
    while (*s && n < 500) {
        char c[2] = {*s++, 0};
        int id = tokenid(c);
        a[n++] = id < 0 ? 3 + (unsigned char)c[0] : id;
    }
    for (int i = 1; i < n - 1; i++)
        pairs[i] = pairid(a[i], a[i + 1]);
    for (;;) {
        float best = -1e20;
        int pos = -1;
        for (int i = 1; i < n - 1; i++)
            if (pairs[i] >= 0 && priority[pairs[i]] > best) {
                best = priority[pairs[i]];
                pos = i;
            }
        if (pos < 0)
            return n;
        a[pos] = pairs[pos];
        n--;
        memmove(a + pos + 1, a + pos + 2, (n - pos - 1) * sizeof(int));
        if (n > pos + 2)
            memmove(pairs + pos + 1, pairs + pos + 2, (n - pos - 2) * sizeof(int));
        if (pos > 1)
            pairs[pos - 1] = pairid(a[pos - 1], a[pos]);
        if (pos < n - 1)
            pairs[pos] = pairid(a[pos], a[pos + 1]);
    }
}
static int greedy(void) {
    int k = 0;
    for (int i = 1; i < 512; i++)
        if (logits[i] > logits[k])
            k = i;
    return k;
}
static int choose(int *ids, int n, int raw) {
    float top = -1e30f, prob[512] = {0};
    int best = 2;
    for (int i = 2; i < 512; i++) {
        if (i != 2 &&
            (i < 259 ||
             strspn(
                 piece[i],
                 " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,!?\"'-:;()") !=
                 strlen(piece[i])))
            continue;
        if (!raw && n > 6)
            for (int j = 3; j < n; j++)
                if (ids[j] == i && ids[j - 1] == ids[n - 1] && ids[j - 2] == ids[n - 2] &&
                    ids[j - 3] == ids[n - 3]) {
                    logits[i] -= 1.6f;
                    break;
                }
        if (logits[i] > top)
            top = logits[best = i];
    }
    float sum = 0;
    for (int i = 2; i < 512; i++)
        if ((i == 2 ||
             (i >= 259 &&
              strspn(
                  piece[i],
                  " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,!?\"'-:;()") ==
                  strlen(piece[i]))) &&
            (raw || logits[i] > top - 3.5f))
            sum += (prob[i] = expf((logits[i] - top) / temp));
    float u = sum * (rand() / (RAND_MAX + 1.0));
    for (int i = 2; i < 512; i++)
        if ((u -= prob[i]) < 0)
            return i;
    return best;
}
static void compose(const char *seed, int raw) {
    if (!*seed)
        seed = "Once upon a time";
    if (strlen(seed) > 240) {
        say(14, "Use an opening of up to 240 characters.");
        return;
    }
    int ids[512], n = encodeprompt(seed, ids), start = n;
    char out[4096];
    strcpy(out, seed);
    for (int p = 0; p < n - 1; p++)
        step(ids[p], p, 0);
    while (n < 512 && n - start < 175) {
        step(ids[n - 1], n - 1, 1);
        int id = choose(ids, n, raw);
        if (id == 2)
            break;
        ids[n++] = id;
        strcat(out, piece[id]);
        if (n - start > 95 && strchr(".!?", out[strlen(out) - 1]))
            break;
    }
    say(13, "FICTION  /  Sebala  /  invented continuation");
    say(15, "%s", out);
}
