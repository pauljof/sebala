static char *directoryData, **titles;
static int titleCount, choices[5], choiceCount;
static int indexload(void) {
    if (titleCount)
        return 1;
    busy("Reading the offline title index ...");
    gzFile f = gzopen("TITLES.GZ", "rb");
    if (!f)
        return 0;
    int cap = 12000000;
    directoryData = malloc(cap);
    titles = malloc(242000 * sizeof(*titles));
    int n = directoryData && titles ? gzread(f, directoryData, cap) : 0;
    int done = gzeof(f);
    if (gzclose(f) != Z_OK || !done || n <= 0)
        goto bad;
    char *p = directoryData, *end = p + n;
    while (end - p > 12 && titleCount < 242000) {
        p += 12;
        char *z = memchr(p, 0, end - p);
        if (!z)
            goto bad;
        titles[titleCount++] = p;
        p = z + 1;
    }
    if (p == end && titleCount == 241787)
        return 1;
bad:
    free(directoryData);
    free(titles);
    directoryData = NULL;
    titles = NULL;
    titleCount = 0;
    return 0;
}
static void releaseindex(void) {
    free(directoryData);
    free(titles);
    titles = NULL;
    directoryData = NULL;
    choiceCount = titleCount = 0;
}
static int titlepos(const char *s) {
    int lo = 0, hi = titleCount;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (strcasecmp(titles[m], s) < 0)
            lo = m + 1;
        else
            hi = m;
    }
    return lo;
}
static int article(int idx, char *question) {
    unsigned int hdr[3];
    memcpy(hdr, titles[idx] - 12, 12);
    FILE *f = fopen("ARTICLES.DAT", "rb");
    if (!f)
        return 0;
    int ok =
        hdr[1] <= MAX && !fseek(f, hdr[0], SEEK_SET) && fread(response, 1, hdr[1], f) == hdr[1];
    fclose(f);
    uLongf len = MAX;
    if (!ok ||
        uncompress((unsigned char *)scratch, &len, (unsigned char *)response, hdr[1]) != Z_OK)
        return 0;
    scratch[len] = 0;
    strcpy(doc, scratch);
    snprintf(label, sizeof label,
             "%.155s | Simple Wikipedia 2023-11 | https://simple.wikipedia.org/?curid=%u",
             titles[idx], hdr[2]);
    view = 0;
    if (question)
        say(11, "RELATED ARTICLE  /  opening context");
    say(11, "%s", label);
    say(15, "%.850s", doc);
    view = len < 850 ? len : 850;
    return 1;
}
static int offline(char *q, int automatic) {
    char s[520];
    copy(s, q, sizeof s);
    int n = strlen(s);
    while (n && strchr(" ?!.", s[n - 1]))
        s[--n] = 0;
    const char *prefixes[] = {"what is the ",   "what is ",  "who is ", "who was ",
                              "tell me about ", "where is ", "define "};
    char *p = s;
    for (int i = 0; i < 7; i++)
        if (starts(p, prefixes[i])) {
            p += strlen(prefixes[i]);
            break;
        }
    if (!*p || !indexload()) {
        if (!automatic)
            say(14, "Use /local TOPIC and keep the CD inserted.");
        return 0;
    }
    int i = titlepos(p);
    if (i < titleCount && eq(p, titles[i]))
        return article(i, NULL);
    if (automatic) {
        char *k = find(p, " of ");
        if (k && k[4]) {
            i = titlepos(k + 4);
            if (i < titleCount && eq(k + 4, titles[i]))
                return article(i, s);
        }
        return 0;
    }
    choiceCount = 0;
    for (; i < titleCount && starts(titles[i], p) && choiceCount < 5; i++)
        choices[choiceCount++] = i;
    if (!choiceCount)
        for (i = 0; i < titleCount && choiceCount < 5; i++)
            if (find(titles[i], p))
                choices[choiceCount++] = i;
    if (!choiceCount) {
        say(14, "No title match. Try a shorter topic.");
        return 0;
    }
    say(11, "OFFLINE  /  open with /pick 1 to %d", choiceCount);
    for (int j = 0; j < choiceCount; j++)
        say(15, "%d   %s", j + 1, titles[choices[j]]);
    return 1;
}
