/*
 * config.c - Yapılandırma dosyası ayrıştırıcısı (Configuration Parser)
 *
 * Dosya üç geçişte okunur, bu yüzden satırların sırası önemli değildir:
 *   1. geçiş: tampon tanımları        (A[22])
 *   2. geçiş: bağlantılar             (P1>A, A>C1, B>C3>A)  -> tamponların bilinmesi gerekir
 *   3. geçiş: "anahtar:değer" satırları (t:60, deadlock_modu:1, P1:2) -> thread'lerin bilinmesi gerekir
 * Üç geçişten sonra genel doğrulama yapılır (süre, en az 3 thread, her thread'in aralığı vb.).
 */

#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SATIR_UZUNLUK 256      /* Dosyadaki bir satırın en fazla uzunluğu */
#define MAX_DEGER     1000000  /* Sayısal değerler için makul üst sınır */

/* Dosya adı ve satır numarasıyla hata mesajı yazar; her zaman -1 döndürür.
   satir <= 0 ise (genel doğrulama hataları) satır numarası yazılmaz. */
static int hata_yaz(const char *dosya, int satir, const char *bicim, ...) {
    va_list arg;

    if (satir > 0) {
        fprintf(stderr, "Yapilandirma hatasi (%s, satir %d): ", dosya, satir);
    } else {
        fprintf(stderr, "Yapilandirma hatasi (%s): ", dosya);
    }
    va_start(arg, bicim);
    vfprintf(stderr, bicim, arg);
    va_end(arg);
    fprintf(stderr, "\n");
    return -1;
}

/* Metnin başındaki ve sonundaki boşlukları (\r ve \n dahil) siler, yeni başlangıcı döndürür */
static char *kirp(char *metin) {
    while (isspace((unsigned char)*metin)) {
        metin++;
    }
    char *son = metin + strlen(metin);
    while (son > metin && isspace((unsigned char)son[-1])) {
        son--;
    }
    *son = '\0';
    return metin;
}

/* Ad geçerli mi? (1-15 karakter; yalnızca harf, rakam ve alt çizgi) */
static int ad_gecerli_mi(const char *ad) {
    size_t uzunluk = strlen(ad);

    if (uzunluk == 0 || uzunluk >= CFG_AD_UZUNLUK) {
        return 0;
    }
    for (size_t i = 0; i < uzunluk; i++) {
        if (!isalnum((unsigned char)ad[i]) && ad[i] != '_') {
            return 0;
        }
    }
    return 1;
}

/* Adı sabit boyutlu diziye güvenle kopyalar */
static void ad_kopyala(char *hedef, const char *kaynak) {
    snprintf(hedef, CFG_AD_UZUNLUK, "%s", kaynak);
}

/* Metni pozitif/sıfır tamsayıya çevirir; geçersizse -1 döner */
static int tamsayi_oku(const char *metin, int *sonuc) {
    char *son = NULL;

    if (*metin == '\0') {
        return -1;
    }
    errno = 0;
    long deger = strtol(metin, &son, 10);
    if (errno != 0 || *son != '\0' || deger < 0 || deger > MAX_DEGER) {
        return -1;
    }
    *sonuc = (int)deger;
    return 0;
}

/* Thread kimliğine göre cfg->threadler içindeki indeksi döndürür, yoksa -1 */
static int thread_indeks(const Config *cfg, const char *id) {
    for (int i = 0; i < cfg->thread_sayisi; i++) {
        if (strcmp(cfg->threadler[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

int config_tampon_indeks(const Config *cfg, const char *ad) {
    for (int i = 0; i < cfg->tampon_sayisi; i++) {
        if (strcmp(cfg->tamponlar[i].ad, ad) == 0) {
            return i;
        }
    }
    return -1;
}

/* 1. geçiş: "A[22]" biçimindeki tampon satırını işler */
static int tampon_satiri_isle(Config *cfg, const char *dosya, int no, char *satir) {
    char *ac = strchr(satir, '[');
    char *kapa = strchr(satir, ']');

    if (kapa == NULL || kapa < ac || kapa[1] != '\0') {
        return hata_yaz(dosya, no, "tampon satiri 'AD[BOYUT]' biciminde olmali: \"%s\"", satir);
    }
    *ac = '\0';
    *kapa = '\0';
    char *ad = kirp(satir);
    char *boyut_metni = kirp(ac + 1);
    int kapasite;

    if (!ad_gecerli_mi(ad)) {
        return hata_yaz(dosya, no, "gecersiz tampon adi: \"%s\"", ad);
    }
    if (tamsayi_oku(boyut_metni, &kapasite) != 0 || kapasite <= 0) {
        return hata_yaz(dosya, no, "%s tamponunun boyutu pozitif tamsayi olmali: \"%s\"", ad, boyut_metni);
    }
    if (config_tampon_indeks(cfg, ad) >= 0) {
        return hata_yaz(dosya, no, "%s tamponu iki kez tanimlanmis", ad);
    }
    if (cfg->tampon_sayisi >= CFG_MAX_TAMPON) {
        return hata_yaz(dosya, no, "en fazla %d tampon tanimlanabilir", CFG_MAX_TAMPON);
    }
    TamponAyar *tampon = &cfg->tamponlar[cfg->tampon_sayisi++];
    ad_kopyala(tampon->ad, ad);
    tampon->kapasite = kapasite;
    return 0;
}

/* 2. geçiş: "P1>A", "A>C1" ve "B>C3>A" biçimindeki bağlantı satırlarını işler.
   Bir adın tampon mu thread mi olduğu, tampon listesine bakılarak anlaşılır. */
static int baglanti_satiri_isle(Config *cfg, const char *dosya, int no, char *satir) {
    int ok_sayisi = 0;
    for (const char *c = satir; *c != '\0'; c++) {
        if (*c == '>') {
            ok_sayisi++;
        }
    }
    if (ok_sayisi < 1 || ok_sayisi > 2) {
        return hata_yaz(dosya, no, "baglanti satirinda 1 veya 2 adet '>' olmali: \"%s\"", satir);
    }

    /* Satırı '>' karakterlerinden parçalara ayır (en fazla 3 parça) */
    char *parca[3];
    int adet = 0;
    char *imlec = satir;
    for (;;) {
        parca[adet++] = imlec;
        char *ok = strchr(imlec, '>');
        if (ok == NULL) {
            break;
        }
        *ok = '\0';
        imlec = ok + 1;
    }
    for (int i = 0; i < adet; i++) {
        parca[i] = kirp(parca[i]);
        if (!ad_gecerli_mi(parca[i])) {
            return hata_yaz(dosya, no, "gecersiz ad: \"%s\"", parca[i]);
        }
    }

    ThreadAyar yeni;
    memset(&yeni, 0, sizeof(yeni));
    const char *id = NULL;

    if (adet == 2) {
        int sol_tampon = config_tampon_indeks(cfg, parca[0]) >= 0;
        int sag_tampon = config_tampon_indeks(cfg, parca[1]) >= 0;
        if (!sol_tampon && sag_tampon) {            /* P1>A : üretici */
            id = parca[0];
            yeni.tur = THREAD_URETICI;
            ad_kopyala(yeni.cikti_tampon, parca[1]);
        } else if (sol_tampon && !sag_tampon) {     /* A>C1 : tüketici */
            id = parca[1];
            yeni.tur = THREAD_TUKETICI;
            ad_kopyala(yeni.girdi_tampon, parca[0]);
        } else {
            return hata_yaz(dosya, no,
                            "satirda bir tampon ve bir thread adi olmali (tampon tanimli mi?): \"%s>%s\"",
                            parca[0], parca[1]);
        }
    } else {                                        /* B>C3>A : işleyici */
        int sol_tampon = config_tampon_indeks(cfg, parca[0]) >= 0;
        int orta_tampon = config_tampon_indeks(cfg, parca[1]) >= 0;
        int sag_tampon = config_tampon_indeks(cfg, parca[2]) >= 0;
        if (!sol_tampon || orta_tampon || !sag_tampon) {
            return hata_yaz(dosya, no,
                            "'TAMPON>THREAD>TAMPON' biciminde olmali (tamponlar tanimli mi?): \"%s>%s>%s\"",
                            parca[0], parca[1], parca[2]);
        }
        if (strcmp(parca[0], parca[2]) == 0) {
            return hata_yaz(dosya, no, "%s thread'inin girdi ve cikti tamponu ayni olamaz", parca[1]);
        }
        id = parca[1];
        yeni.tur = THREAD_ISLEYICI;
        ad_kopyala(yeni.girdi_tampon, parca[0]);
        ad_kopyala(yeni.cikti_tampon, parca[2]);
    }

    /* "t" ve "deadlock_modu" anahtar kelimedir, thread adı olamaz */
    if (strcmp(id, "t") == 0 || strcmp(id, "deadlock_modu") == 0) {
        return hata_yaz(dosya, no, "\"%s\" ayrilmis bir anahtar kelime, thread adi olamaz", id);
    }
    if (thread_indeks(cfg, id) >= 0) {
        return hata_yaz(dosya, no, "%s thread'i iki kez tanimlanmis", id);
    }
    if (cfg->thread_sayisi >= CFG_MAX_THREAD) {
        return hata_yaz(dosya, no, "en fazla %d thread tanimlanabilir", CFG_MAX_THREAD);
    }
    ad_kopyala(yeni.id, id);
    cfg->threadler[cfg->thread_sayisi++] = yeni;
    return 0;
}

/* 3. geçiş: "t:60", "deadlock_modu:1" ve "P1:2" biçimindeki satırları işler */
static int anahtar_satiri_isle(Config *cfg, const char *dosya, int no, char *satir) {
    char *iki_nokta = strchr(satir, ':');
    *iki_nokta = '\0';
    char *anahtar = kirp(satir);
    char *deger_metni = kirp(iki_nokta + 1);
    int deger;

    if (tamsayi_oku(deger_metni, &deger) != 0) {
        return hata_yaz(dosya, no, "\"%s\" icin gecerli bir sayi bekleniyordu: \"%s\"", anahtar, deger_metni);
    }

    if (strcmp(anahtar, "t") == 0) {
        if (deger <= 0) {
            return hata_yaz(dosya, no, "calisma suresi (t) pozitif olmali");
        }
        if (cfg->sure_sn > 0) {
            return hata_yaz(dosya, no, "t iki kez tanimlanmis");
        }
        cfg->sure_sn = deger;
    } else if (strcmp(anahtar, "deadlock_modu") == 0) {
        if (deger != 0 && deger != 1) {
            return hata_yaz(dosya, no, "deadlock_modu 0 veya 1 olmali");
        }
        cfg->deadlock_modu = deger;
    } else {
        int indeks = thread_indeks(cfg, anahtar);
        if (indeks < 0) {
            return hata_yaz(dosya, no, "\"%s\" icin aralik verilmis ama bu thread tanimli degil", anahtar);
        }
        if (deger <= 0) {
            return hata_yaz(dosya, no, "%s thread'inin araligi (ms) pozitif olmali", anahtar);
        }
        if (cfg->threadler[indeks].aralik_ms > 0) {
            return hata_yaz(dosya, no, "%s thread'inin araligi iki kez tanimlanmis", anahtar);
        }
        cfg->threadler[indeks].aralik_ms = deger;
    }
    return 0;
}

/* Üç geçiş bittikten sonra yapılandırmanın bütününü doğrular */
static int dogrula(const Config *cfg, const char *dosya) {
    if (cfg->sure_sn <= 0) {
        return hata_yaz(dosya, 0, "calisma suresi tanimlanmamis (ornek: t:60)");
    }
    if (cfg->tampon_sayisi < 1) {
        return hata_yaz(dosya, 0, "en az bir tampon tanimlanmali (ornek: A[10])");
    }
    if (cfg->thread_sayisi < 3) {
        return hata_yaz(dosya, 0, "en az 3 thread tanimlanmali (su an %d)", cfg->thread_sayisi);
    }
    for (int i = 0; i < cfg->thread_sayisi; i++) {
        if (cfg->threadler[i].aralik_ms <= 0) {
            return hata_yaz(dosya, 0, "%s thread'i icin aralik (ms) tanimlanmamis", cfg->threadler[i].id);
        }
    }
    /* Uyarı: hiç yazanı ya da hiç okuyanı olmayan tampon büyük olasılıkla yazım hatasıdır */
    for (int t = 0; t < cfg->tampon_sayisi; t++) {
        int yazan = 0, okuyan = 0;
        for (int i = 0; i < cfg->thread_sayisi; i++) {
            if (strcmp(cfg->threadler[i].cikti_tampon, cfg->tamponlar[t].ad) == 0) yazan++;
            if (strcmp(cfg->threadler[i].girdi_tampon, cfg->tamponlar[t].ad) == 0) okuyan++;
        }
        if (yazan == 0 || okuyan == 0) {
            fprintf(stderr, "Uyari (%s): %s tamponunun %s thread'i yok\n", dosya,
                    cfg->tamponlar[t].ad, yazan == 0 ? "yazan" : "okuyan");
        }
    }
    return 0;
}

int config_oku(const char *dosya_yolu, Config *cfg) {
    if (dosya_yolu == NULL || cfg == NULL) {
        return -1;
    }
    memset(cfg, 0, sizeof(*cfg));

    FILE *dosya = fopen(dosya_yolu, "r");
    if (dosya == NULL) {
        fprintf(stderr, "Yapilandirma dosyasi acilamadi (%s): %s\n", dosya_yolu, strerror(errno));
        return -1;
    }

    int sonuc = 0;
    for (int gecis = 1; gecis <= 3 && sonuc == 0; gecis++) {
        char ham[SATIR_UZUNLUK];
        int no = 0;

        rewind(dosya);
        while (sonuc == 0 && fgets(ham, sizeof(ham), dosya) != NULL) {
            no++;
            if (strchr(ham, '\n') == NULL && !feof(dosya)) {
                sonuc = hata_yaz(dosya_yolu, no, "satir cok uzun (en fazla %d karakter)", SATIR_UZUNLUK - 1);
                break;
            }

            /* Windows Notepad'in dosya başına eklediği UTF-8 BOM işaretini atla */
            char *baslangic = ham;
            if (no == 1 && strncmp(ham, "\xEF\xBB\xBF", 3) == 0) {
                baslangic += 3;
            }

            /* "//" sonrası yorumdur; kırpınca \r ve \n de temizlenir */
            char *yorum = strstr(baslangic, "//");
            if (yorum != NULL) {
                *yorum = '\0';
            }
            char *satir = kirp(baslangic);
            if (*satir == '\0') {
                continue;
            }

            if (strchr(satir, '[') != NULL) {
                if (gecis == 1) sonuc = tampon_satiri_isle(cfg, dosya_yolu, no, satir);
            } else if (strchr(satir, '>') != NULL) {
                if (gecis == 2) sonuc = baglanti_satiri_isle(cfg, dosya_yolu, no, satir);
            } else if (strchr(satir, ':') != NULL) {
                if (gecis == 3) sonuc = anahtar_satiri_isle(cfg, dosya_yolu, no, satir);
            } else if (gecis == 1) {
                sonuc = hata_yaz(dosya_yolu, no, "taninmayan satir: \"%s\"", satir);
            }
        }
    }
    fclose(dosya);

    if (sonuc == 0) {
        sonuc = dogrula(cfg, dosya_yolu);
    }
    if (sonuc != 0) {
        memset(cfg, 0, sizeof(*cfg));   /* Yarım kalmış yapılandırma kullanılmasın */
    }
    return sonuc;
}

void config_yazdir(const Config *cfg) {
    static const char *tur_adi[] = {"URETICI", "TUKETICI", "ISLEYICI"};

    printf("Sure: %d sn | deadlock_modu: %d\n", cfg->sure_sn, cfg->deadlock_modu);
    printf("Tamponlar (%d):", cfg->tampon_sayisi);
    for (int i = 0; i < cfg->tampon_sayisi; i++) {
        printf(" %s[%d]", cfg->tamponlar[i].ad, cfg->tamponlar[i].kapasite);
    }
    printf("\nThread'ler (%d):\n", cfg->thread_sayisi);
    for (int i = 0; i < cfg->thread_sayisi; i++) {
        const ThreadAyar *t = &cfg->threadler[i];
        printf("  %-6s %-9s girdi=%-3s cikti=%-3s aralik=%d ms\n", t->id, tur_adi[t->tur],
               t->girdi_tampon[0] ? t->girdi_tampon : "-",
               t->cikti_tampon[0] ? t->cikti_tampon : "-", t->aralik_ms);
    }
}