#define main console_main
#include "core.c"
#undef main
int main(void) {
    if (!selectnet(2, 1) || !readStudy())
        return 2;
    char row[1000];
    double loss[2] = {0};
    int total = 0;
    while (fgets(row, sizeof row, stdin)) {
        int a[512];
        row[strcspn(row, "\n")] = 0;
        int len = bpe(row, a, 500);
        if (len < 2)
            continue;
        if (len > 38)
            len = 38;
        double local[2] = {0};
        for (int s = 0; s < 2; s++) {
            study = s;
            for (int j = 0; j < len - 1; j++) {
                infer(a[j], j, 1);
                float m = pred[0];
                for (int i = 1; i < net.voc; i++)
                    if (pred[i] > m)
                        m = pred[i];
                double z = 0;
                for (int i = 0; i < net.voc; i++)
                    z += exp(pred[i] - m);
                local[s] += log(z) + m - pred[a[j + 1]];
            }
            loss[s] += local[s];
        }
        total += len - 1;
        printf("%.4s %d %.5f %.5f\n", row, len - 1, local[0] / (len - 1), local[1] / (len - 1));
        fflush(stdout);
    }
    printf("TOTAL %d %.6f %.6f\n", total, loss[0] / total, loss[1] / total);
    unload();
}
