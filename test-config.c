/*
 * test_config.c - Yapılandırma ayrıştırıcısının bağımsız testi
 * Kullanım: ./bin/test_config dosya1.conf [dosya2.conf ...]
 * Her dosyayı okuyup ayrıştırılan yapıyı ekrana yazar; hata varsa 1 ile çıkar.
 */
#include "config.h"
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Kullanim: %s dosya1.conf [dosya2.conf ...]\n", argv[0]);
        return 2;
    }

    int hatali = 0;
    for (int i = 1; i < argc; i++) {
        Config cfg;
        printf("=== %s ===\n", argv[i]);
        if (config_oku(argv[i], &cfg) != 0) {
            printf("-> BASARISIZ\n\n");
            hatali++;
            continue;
        }
        config_yazdir(&cfg);
        printf("-> BASARILI\n\n");
    }
    return hatali ? 1 : 0;
}
