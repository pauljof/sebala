static int study, studyLoaded;
static float lowA[16][576], lowB[576][16];
static int readStudy(void) {
    if (studyLoaded)
        return 1;
    FILE *f = fopen("STUDY.BIN", "rb");
    if (!f)
        return 0;
    char magic[4];
    int ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "SBL1", 4) &&
             fread(lowA, 1, sizeof lowA, f) == sizeof lowA &&
             fread(lowB, 1, sizeof lowB, f) == sizeof lowB && fgetc(f) == EOF;
    fclose(f);
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 576; j++)
            if (!(fabsf(lowA[i][j]) < 4 && fabsf(lowB[j][i]) < 4))
                ok = 0;
    return studyLoaded = ok;
}
static void adjustStudy(float *x) {
    float h[16];
    for (int i = 0; i < 16; i++) {
        float s = 0;
        for (int j = 0; j < 576; j++)
            s += lowA[i][j] * x[j];
        h[i] = tanhf(s);
    }
    for (int i = 0; i < 576; i++) {
        float s = 0;
        for (int j = 0; j < 16; j++)
            s += lowB[i][j] * h[j];
        x[i] += s;
    }
}
static void bibliography(char *q, int visit) {
    FILE *f = fopen("PAGES.TXT", "r");
    if (!f) {
        say(14, "PAGES.TXT unavailable.");
        return;
    }
    char row[1024];
    int k = 0, seen = 0;
    while (fgets(row, sizeof row, f)) {
        row[strcspn(row, "\r\n")] = 0;
        char *url = strchr(row, '\t');
        if (!url)
            continue;
        *url++ = 0;
        k++;
        if (visit) {
            if (k != atoi(q))
                continue;
            if (starts(url, "https://en.wikisource.org/wiki/") ||
                starts(url, "https://en.wikiquote.org/wiki/") ||
                starts(url, "https://www.infrawiki.us/wiki/") ||
                starts(url, "https://simple.wikipedia.org/wiki/")) {
                fclose(f);
                web(0, url);
                return;
            }
        } else if (!*q || find(row, q)) {
            if (!seen)
                say(11, "CORPUS INDEX  /  /visit ID opens a live page");
            say(15, "%d   %s", k, row);
            seen++;
        }
    }
    fclose(f);
    if (!seen)
        say(14, "No match. Use /sources or /sources Marx.");
}
