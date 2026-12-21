/*
 * deadlock.c - Kilitlenme (deadlock) tespit modülü
 *
 * NASIL ÇALIŞIR
 * 1) Kancalar (deadlock_bekleme_basladi, deadlock_kilit_alindi ... ) bir DURUM TABLOSU tutar:
 *      - Her thread: AKTIF, MUTEX_BEKLIYOR (hangi kilidi?) veya TAMPON_BEKLIYOR (hangi tampon, dolu mu boş mu?)
 *      - Her tampon kilidi (mutex): şu an sahibi hangi thread (yoksa -1)
 * 2) Ayrı bir izleme (monitor) thread'i her kontrol aralığında tabloya bakar ve
 *    "İLERLEYEBİLİRLİK ANALİZİ" yapar (graf indirgeme):
 *      - AKTIF thread ilerleyebilir.
 *      - Bir kilidi bekleyen thread, kilidin sahibi ilerleyebiliyorsa (bırakacaksa) ilerleyebilir.
 *      - Dolu tamponda yer bekleyen üretici, o tamponu okuyan thread'lerden en az biri
 *        ilerleyebiliyorsa ilerleyebilir; boş tamponda veri bekleyen tüketici de aynı şekilde,
 *        o tampona yazan thread'lerden biri ilerleyebiliyorsa ilerleyebilir.
 *      Bu kurallar değişmeyene kadar tekrarlanır; sonunda ilerleyemeyen thread'ler kilitlenmiştir.
 * 3) Yanlış alarmı önlemek için aynı bekleme durumları art arda İKİ taramada da görülmelidir
 *    (kısa süreli normal beklemeler kilitlenme sayılmaz).
 * 4) Kilitlenme bulunursa "bekleme grafiği" (wait-for graph) üzerinde DFS ile döngüsel bekleme
 *    (circular wait) aranır; döngü, bloke thread'ler ve kaynak çekişmesi log_deadlock() ile yazılır.
 *
 * Thread ve kaynak adları config'teki adlarla aynıdır ("P1", "C3", "A", "B").
 * Config'te olmayan bir thread (ör. main) kancaları çağırırsa sessizce yok sayılır.
 */

#define _POSIX_C_SOURCE 200809L

#include "deadlock.h"
#include "logging.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#if defined(__GNUC__)
#define BICIM_KONTROLU(a, b) __attribute__((format(printf, a, b)))
#else
#define BICIM_KONTROLU(a, b)
#endif

#define VARSAYILAN_ARALIK_MS  500   /* Geçersiz aralık verilirse kullanılır */
#define MAX_RAPOR_SATIRI      48    /* Bir kilitlenme raporunun en fazla satır sayısı */
#define RAPOR_SATIR_UZUNLUK   256
#define MAX_RAPOR_THREAD      20    /* Raporda ayrıntısı yazılacak en fazla bloke thread */

/* Bir thread'in anlık durumu */
typedef enum {
    DURUM_AKTIF,             /* Çalışıyor veya bekliyorsa bile takip edilmeyen bir yerde */
    DURUM_MUTEX_BEKLIYOR,    /* Bir tampon kilidini (mutex) bekliyor */
    DURUM_TAMPON_BEKLIYOR    /* Tamponun dolu/boş olmasını (semafor) bekliyor */
} ThreadDurumu;

typedef struct {
    ThreadDurumu      durum;
    int               hedef;          /* Beklenen tamponun/kilidin indeksi */
    TamponBeklemeTuru tampon_turu;    /* DURUM_TAMPON_BEKLIYOR iken: dolu mu boş mu */
    unsigned long long bekleme_no;    /* Her durum değişiminde artar (kalıcılık kontrolü için) */
} ThreadKaydi;

/* --- Modül durumu: g_kilit ile korunur (g_tespit ve g_sayi atomiktir) --- */
static pthread_mutex_t g_kilit = PTHREAD_MUTEX_INITIALIZER;   /* Modülün KENDİ kilidi, izlenmez */
static pthread_cond_t  g_uyan;
static pthread_t       g_izleyici;
static int             g_baslatildi = 0;
static int             g_calisiyor = 0;
static int             g_aralik_ms = VARSAYILAN_ARALIK_MS;
static struct timespec g_baslangic;

static Config      g_cfg;                       /* Config'in kopyası (topoloji bilgisi) */
static ThreadKaydi g_th[CFG_MAX_THREAD];
static int         g_sahip[CFG_MAX_TAMPON];     /* Tampon kilidinin sahibi, yoksa -1 */
static int         g_okur[CFG_MAX_THREAD];      /* Thread'in okuduğu tampon indeksi, yoksa -1 */
static int         g_yazar[CFG_MAX_THREAD];     /* Thread'in yazdığı tampon indeksi, yoksa -1 */

/* Kalıcılık kontrolü için önceki taramanın sonucu */
static int                g_onceki_aday[CFG_MAX_THREAD];
static unsigned long long g_onceki_no[CFG_MAX_THREAD];
static int                g_rapor_edildi = 0;   /* Aynı kilitlenme tekrar tekrar raporlanmasın */

/* Rapor satırları: yalnızca izleme thread'i yazar ve okur */
static char g_rapor[MAX_RAPOR_SATIRI][RAPOR_SATIR_UZUNLUK];
static int  g_rapor_adet = 0;

static atomic_int g_tespit = 0;
static atomic_int g_sayi = 0;

/* ------------------------------------------------------------------ */
/* Yardımcı fonksiyonlar                                               */
/* ------------------------------------------------------------------ */

static void satir_ekle(const char *bicim, ...) BICIM_KONTROLU(1, 2);
static void metne_ekle(char *hedef, size_t boyut, const char *bicim, ...) BICIM_KONTROLU(3, 4);

/* Rapora yeni bir satır ekler */
static void satir_ekle(const char *bicim, ...) {
    va_list arg;

    if (g_rapor_adet >= MAX_RAPOR_SATIRI) {
        return;
    }
    va_start(arg, bicim);
    vsnprintf(g_rapor[g_rapor_adet++], RAPOR_SATIR_UZUNLUK, bicim, arg);
    va_end(arg);
}

/* Var olan metnin sonuna biçimlendirilmiş metin ekler (taşma olmaz) */
static void metne_ekle(char *hedef, size_t boyut, const char *bicim, ...) {
    va_list arg;
    size_t kullanilan = strlen(hedef);

    if (kullanilan + 1 >= boyut) {
        return;
    }
    va_start(arg, bicim);
    vsnprintf(hedef + kullanilan, boyut - kullanilan, bicim, arg);
    va_end(arg);
}

/* Thread kimliğine göre indeks (g_kilit tutulurken çağrılır), yoksa -1 */
static int thread_bul(const char *id) {
    if (id == NULL) {
        return -1;
    }
    for (int i = 0; i < g_cfg.thread_sayisi; i++) {
        if (strcmp(g_cfg.threadler[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

/* Tampon adına göre indeks (g_kilit tutulurken çağrılır), yoksa -1 */
static int tampon_bul(const char *ad) {
    if (ad == NULL) {
        return -1;
    }
    return config_tampon_indeks(&g_cfg, ad);
}

/* Program başından beri geçen süre (saniye) */
static double gecen_sn(void) {
    struct timespec simdi;
    clock_gettime(CLOCK_MONOTONIC, &simdi);
    return (double)(simdi.tv_sec - g_baslangic.tv_sec) +
           (double)(simdi.tv_nsec - g_baslangic.tv_nsec) / 1e9;
}

/* ------------------------------------------------------------------ */
/* Bekleme grafiği ve ilerleyebilirlik analizi                         */
/* ------------------------------------------------------------------ */

/* u thread'inin beklediği şeyi serbest bırakabilecek (kurtarabilecek) thread'leri out[] içine yazar.
   Bekleme grafiğinde u'dan çıkan kenarlar bunlardır: u -> out[k] */
static int kurtaricilar(int u, int out[]) {
    int adet = 0;
    const ThreadKaydi *k = &g_th[u];

    if (k->durum == DURUM_MUTEX_BEKLIYOR) {
        if (g_sahip[k->hedef] >= 0) {
            out[adet++] = g_sahip[k->hedef];          /* Kilidin sahibi (u'nun kendisi de olabilir) */
        }
    } else if (k->durum == DURUM_TAMPON_BEKLIYOR) {
        for (int j = 0; j < g_cfg.thread_sayisi; j++) {
            if (j == u) {
                continue;
            }
            /* Dolu tamponda yer bekleyen: tamponu OKUYANLAR kurtarır.
               Boş tamponda veri bekleyen: tampona YAZANLAR kurtarır. */
            int iliskili = (k->tampon_turu == BEKLEME_TAMPON_DOLU) ? (g_okur[j] == k->hedef)
                                                                  : (g_yazar[j] == k->hedef);
            if (iliskili) {
                out[adet++] = j;
            }
        }
    }
    return adet;
}

/* İlerleyemeyen (kilitlenmiş) thread'leri bulur: aday[i] = 1 ise i. thread ilerleyemez.
   İlerleyemeyen thread sayısını döndürür. */
static int adaylari_bul(int aday[]) {
    int ilerler[CFG_MAX_THREAD];
    int degisti;
    int sayi = 0;

    for (int i = 0; i < g_cfg.thread_sayisi; i++) {
        ilerler[i] = (g_th[i].durum == DURUM_AKTIF);
    }

    /* Bir thread'in beklediği şey serbest kalabiliyorsa o da ilerleyebilir; değişim kalmayana kadar tekrarla */
    do {
        degisti = 0;
        for (int i = 0; i < g_cfg.thread_sayisi; i++) {
            if (ilerler[i]) {
                continue;
            }
            int kurtulur = 0;
            if (g_th[i].durum == DURUM_MUTEX_BEKLIYOR && g_sahip[g_th[i].hedef] < 0) {
                kurtulur = 1;                          /* Kilit aslında boş, geçici bir durum */
            } else {
                int komsu[CFG_MAX_THREAD];
                int n = kurtaricilar(i, komsu);
                for (int k = 0; k < n && !kurtulur; k++) {
                    kurtulur = ilerler[komsu[k]];
                }
            }
            if (kurtulur) {
                ilerler[i] = 1;
                degisti = 1;
            }
        }
    } while (degisti);

    for (int i = 0; i < g_cfg.thread_sayisi; i++) {
        aday[i] = !ilerler[i];
        sayi += aday[i];
    }
    return sayi;
}

/* u thread'inin beklediği şeyi kısa metinle anlatır (ör. "B kilidi", "A tamponu dolu") */
static void bekleme_etiketi(int u, char *hedef, size_t boyut) {
    const ThreadKaydi *k = &g_th[u];
    const char *ad = g_cfg.tamponlar[k->hedef].ad;

    if (k->durum == DURUM_MUTEX_BEKLIYOR) {
        snprintf(hedef, boyut, "%s kilidi", ad);
    } else {
        snprintf(hedef, boyut, "%s tamponu %s", ad, k->tampon_turu == BEKLEME_TAMPON_DOLU ? "dolu" : "bos");
    }
}

/* Derinlik öncelikli arama (DFS): bekleme grafiğinde, yalnızca kilitlenmiş thread'ler arasında döngü arar.
   Döngü bulursa dongu[] içine yazar, uzunluğunu *dongu_uzunluk'a koyar ve 1 döndürür.
   renk: 0 = ziyaret edilmedi, 1 = yığında (işleniyor), 2 = bitti */
static int dfs(int u, const int aday[], int renk[], int yigin[], int *ust, int dongu[], int *dongu_uzunluk) {
    int komsu[CFG_MAX_THREAD];

    renk[u] = 1;
    yigin[(*ust)++] = u;

    int n = kurtaricilar(u, komsu);
    for (int k = 0; k < n; k++) {
        int v = komsu[k];
        if (!aday[v]) {
            continue;
        }
        if (renk[v] == 1) {                    /* Yığındaki bir düğüme geri dönüldü: döngü bulundu */
            int basla = 0;
            while (yigin[basla] != v) {
                basla++;
            }
            *dongu_uzunluk = 0;
            for (int i = basla; i < *ust; i++) {
                dongu[(*dongu_uzunluk)++] = yigin[i];
            }
            return 1;
        }
        if (renk[v] == 0 && dfs(v, aday, renk, yigin, ust, dongu, dongu_uzunluk)) {
            return 1;
        }
    }
    renk[u] = 2;
    (*ust)--;
    return 0;
}

/* Bir bloke thread'in durumunu tek satırda özetler: tuttuğu kilitler ve beklediği şey */
static void thread_ozeti(int i, char *hedef, size_t boyut) {
    int tutuyor = 0;

    hedef[0] = '\0';
    metne_ekle(hedef, boyut, "  %s: ", g_cfg.threadler[i].id);
    for (int r = 0; r < g_cfg.tampon_sayisi; r++) {
        if (g_sahip[r] == i) {
            metne_ekle(hedef, boyut, "%s%s", tutuyor ? "," : "", g_cfg.tamponlar[r].ad);
            tutuyor++;
        }
    }
    if (tutuyor) {
        metne_ekle(hedef, boyut, " kilidini tutuyor; ");
    }

    const ThreadKaydi *k = &g_th[i];
    const char *tampon_adi = g_cfg.tamponlar[k->hedef].ad;
    if (k->durum == DURUM_MUTEX_BEKLIYOR) {
        int sahip = g_sahip[k->hedef];
        metne_ekle(hedef, boyut, "%s kilidini bekliyor", tampon_adi);
        if (sahip >= 0) {
            metne_ekle(hedef, boyut, " (sahibi: %s%s)", g_cfg.threadler[sahip].id,
                       sahip == i ? ", kendi kendini kilitledi" : "");
        }
    } else if (k->tampon_turu == BEKLEME_TAMPON_DOLU) {
        metne_ekle(hedef, boyut, "%s tamponunda bos yer bekliyor (tampon dolu)", tampon_adi);
    } else {
        metne_ekle(hedef, boyut, "%s tamponunda veri bekliyor (tampon bos)", tampon_adi);
    }
}

/* Kilitlenme raporunu g_rapor içine hazırlar: döngüsel bekleme, bloke thread'ler, kaynak çekişmesi */
static void rapor_olustur(const int aday[], int adet) {
    char satir[RAPOR_SATIR_UZUNLUK];
    int renk[CFG_MAX_THREAD] = {0};
    int yigin[CFG_MAX_THREAD];
    int dongu[CFG_MAX_THREAD];
    int ust = 0;
    int dongu_uzunluk = 0;

    g_rapor_adet = 0;
    satir_ekle("KILITLENME TESPIT EDILDI: %d thread bloke (program baslangicindan %.2f sn sonra)", adet,
               gecen_sn());

    /* 1) Döngüsel bekleme (circular wait): DFS ile bul */
    for (int i = 0; i < g_cfg.thread_sayisi && dongu_uzunluk == 0; i++) {
        if (aday[i] && renk[i] == 0) {
            dfs(i, aday, renk, yigin, &ust, dongu, &dongu_uzunluk);
        }
    }
    if (dongu_uzunluk > 0) {
        char etiket[48];
        satir[0] = '\0';
        metne_ekle(satir, sizeof(satir), "Dongusel bekleme (circular wait): ");
        for (int k = 0; k < dongu_uzunluk; k++) {
            bekleme_etiketi(dongu[k], etiket, sizeof(etiket));
            metne_ekle(satir, sizeof(satir), "%s --(%s)--> ", g_cfg.threadler[dongu[k]].id, etiket);
        }
        metne_ekle(satir, sizeof(satir), "%s", g_cfg.threadler[dongu[0]].id);
        satir_ekle("%s", satir);
    } else {
        satir_ekle("Dongusel bekleme bulunamadi: beklenen tampon icin kurtarabilecek thread yok");
    }

    /* 2) Bloke olmuş thread'ler */
    satir_ekle("Bloke olmus thread'ler:");
    int yazilan = 0;
    for (int i = 0; i < g_cfg.thread_sayisi && yazilan < MAX_RAPOR_THREAD; i++) {
        if (aday[i]) {
            thread_ozeti(i, satir, sizeof(satir));
            satir_ekle("%s", satir);
            yazilan++;
        }
    }
    if (adet > yazilan) {
        satir_ekle("  ... ve %d thread daha", adet - yazilan);
    }

    /* 3) Kaynak çekişmesi (resource contention): sahibi olan ve bekleyeni olan kilitler */
    for (int r = 0; r < g_cfg.tampon_sayisi; r++) {
        int bekleyen = 0;
        satir[0] = '\0';
        for (int i = 0; i < g_cfg.thread_sayisi; i++) {
            if (g_th[i].durum == DURUM_MUTEX_BEKLIYOR && g_th[i].hedef == r) {
                if (bekleyen < 6) {
                    metne_ekle(satir, sizeof(satir), "%s%s", bekleyen ? ", " : "", g_cfg.threadler[i].id);
                } else if (bekleyen == 6) {
                    metne_ekle(satir, sizeof(satir), ", ...");
                }
                bekleyen++;
            }
        }
        if (bekleyen > 0 && g_sahip[r] >= 0) {
            satir_ekle("Kaynak cekismesi: %s kilidi -> sahibi %s, bekleyen %d thread (%s)", g_cfg.tamponlar[r].ad,
                       g_cfg.threadler[g_sahip[r]].id, bekleyen, satir);
        }
    }
}

/* Bir tarama yapar (g_kilit tutulurken çağrılır). Yeni bir kilitlenme kesinleştiyse rapor hazırlar ve 1 döndürür. */
static int tarama_yap(void) {
    int aday[CFG_MAX_THREAD];
    int adet = adaylari_bul(aday);

    /* Kalıcılık: aday thread'ler önceki taramada da aynı bekleme döneminde aday olmalı */
    int kalici = (adet > 0);
    for (int i = 0; i < g_cfg.thread_sayisi; i++) {
        if (aday[i] && (!g_onceki_aday[i] || g_onceki_no[i] != g_th[i].bekleme_no)) {
            kalici = 0;
        }
    }
    for (int i = 0; i < g_cfg.thread_sayisi; i++) {
        g_onceki_aday[i] = aday[i];
        g_onceki_no[i] = g_th[i].bekleme_no;
    }

    if (adet == 0) {
        g_rapor_edildi = 0;           /* Kilitlenme çözüldü; yenisi tekrar raporlanabilir */
        return 0;
    }
    if (!kalici || g_rapor_edildi) {
        return 0;
    }
    g_rapor_edildi = 1;
    rapor_olustur(aday, adet);
    return 1;
}

/* ------------------------------------------------------------------ */
/* İzleme (monitor) thread'i                                           */
/* ------------------------------------------------------------------ */

static void sonraki_zaman(struct timespec *hedef, int ms) {
    clock_gettime(CLOCK_MONOTONIC, hedef);
    hedef->tv_sec += ms / 1000;
    hedef->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (hedef->tv_nsec >= 1000000000L) {
        hedef->tv_sec++;
        hedef->tv_nsec -= 1000000000L;
    }
}

static void *izleme_dongusu(void *parametre) {
    (void)parametre;

    pthread_mutex_lock(&g_kilit);
    while (g_calisiyor) {
        struct timespec sonraki;
        int sonuc = 0;

        sonraki_zaman(&sonraki, g_aralik_ms);
        while (g_calisiyor && sonuc != ETIMEDOUT) {
            sonuc = pthread_cond_timedwait(&g_uyan, &g_kilit, &sonraki);
        }
        if (!g_calisiyor) {
            break;
        }

        if (tarama_yap()) {
            /* Logu kilit tutmadan yaz; bayrak ancak loglar yazıldıktan SONRA kalkar,
               böylece main.c bayrağı görüp çıkış yapsa bile rapor eksik kalmaz */
            pthread_mutex_unlock(&g_kilit);
            for (int i = 0; i < g_rapor_adet; i++) {
                log_deadlock(g_rapor[i]);
            }
            atomic_fetch_add(&g_sayi, 1);
            atomic_store(&g_tespit, 1);
            pthread_mutex_lock(&g_kilit);
        }
    }
    pthread_mutex_unlock(&g_kilit);
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Dış arayüz (deadlock.h)                                             */
/* ------------------------------------------------------------------ */

int deadlock_baslat(const Config *cfg, int kontrol_araligi_ms) {
    pthread_condattr_t ayar;

    if (cfg == NULL || cfg->thread_sayisi <= 0 || cfg->tampon_sayisi <= 0) {
        return -1;
    }

    pthread_mutex_lock(&g_kilit);
    if (g_baslatildi) {
        pthread_mutex_unlock(&g_kilit);
        return -1;
    }

    g_cfg = *cfg;
    g_aralik_ms = (kontrol_araligi_ms > 0) ? kontrol_araligi_ms : VARSAYILAN_ARALIK_MS;
    memset(g_th, 0, sizeof(g_th));
    memset(g_onceki_aday, 0, sizeof(g_onceki_aday));
    memset(g_onceki_no, 0, sizeof(g_onceki_no));
    g_rapor_edildi = 0;
    g_rapor_adet = 0;
    for (int r = 0; r < CFG_MAX_TAMPON; r++) {
        g_sahip[r] = -1;
    }
    /* Topoloji: hangi thread hangi tamponu okuyor / yazıyor */
    for (int i = 0; i < g_cfg.thread_sayisi; i++) {
        const ThreadAyar *t = &g_cfg.threadler[i];
        g_okur[i] = (t->girdi_tampon[0] != '\0') ? config_tampon_indeks(&g_cfg, t->girdi_tampon) : -1;
        g_yazar[i] = (t->cikti_tampon[0] != '\0') ? config_tampon_indeks(&g_cfg, t->cikti_tampon) : -1;
    }
    atomic_store(&g_tespit, 0);
    atomic_store(&g_sayi, 0);
    clock_gettime(CLOCK_MONOTONIC, &g_baslangic);

    /* Zaman aşımı sistem saatinden etkilenmesin diye bekleme CLOCK_MONOTONIC ile yapılır */
    pthread_condattr_init(&ayar);
    pthread_condattr_setclock(&ayar, CLOCK_MONOTONIC);
    pthread_cond_init(&g_uyan, &ayar);
    pthread_condattr_destroy(&ayar);

    g_calisiyor = 1;
    g_baslatildi = 1;
    if (pthread_create(&g_izleyici, NULL, izleme_dongusu, NULL) != 0) {
        g_calisiyor = 0;
        g_baslatildi = 0;
        pthread_cond_destroy(&g_uyan);
        pthread_mutex_unlock(&g_kilit);
        return -1;
    }
    pthread_mutex_unlock(&g_kilit);
    return 0;
}

void deadlock_durdur(void) {
    pthread_mutex_lock(&g_kilit);
    if (!g_baslatildi) {
        pthread_mutex_unlock(&g_kilit);
        return;
    }
    g_calisiyor = 0;                 /* Kancalar da bu andan sonra hiçbir şey yapmaz */
    pthread_cond_signal(&g_uyan);
    pthread_mutex_unlock(&g_kilit);

    pthread_join(g_izleyici, NULL);

    pthread_mutex_lock(&g_kilit);
    pthread_cond_destroy(&g_uyan);
    g_baslatildi = 0;
    pthread_mutex_unlock(&g_kilit);
}

/* --- Kancalar: hepsi durum tablosunu günceller --- */

void deadlock_bekleme_basladi(const char *thread_id, const char *kaynak_adi) {
    pthread_mutex_lock(&g_kilit);
    if (g_calisiyor) {
        int t = thread_bul(thread_id);
        int r = tampon_bul(kaynak_adi);
        if (t >= 0 && r >= 0) {
            g_th[t].durum = DURUM_MUTEX_BEKLIYOR;
            g_th[t].hedef = r;
            g_th[t].bekleme_no++;
        }
    }
    pthread_mutex_unlock(&g_kilit);
}

void deadlock_kilit_alindi(const char *thread_id, const char *kaynak_adi) {
    pthread_mutex_lock(&g_kilit);
    if (g_calisiyor) {
        int t = thread_bul(thread_id);
        int r = tampon_bul(kaynak_adi);
        if (t >= 0 && r >= 0) {
            g_sahip[r] = t;
            g_th[t].durum = DURUM_AKTIF;
            g_th[t].bekleme_no++;
        }
    }
    pthread_mutex_unlock(&g_kilit);
}

void deadlock_kilit_birakildi(const char *thread_id, const char *kaynak_adi) {
    pthread_mutex_lock(&g_kilit);
    if (g_calisiyor) {
        int t = thread_bul(thread_id);
        int r = tampon_bul(kaynak_adi);
        /* Kilit unlock'tan sonra başka thread'e geçmiş olabilir; yalnızca hâlâ bu thread'e
           kayıtlıysa sahipliği kaldır */
        if (t >= 0 && r >= 0 && g_sahip[r] == t) {
            g_sahip[r] = -1;
        }
    }
    pthread_mutex_unlock(&g_kilit);
}

void deadlock_tampon_bekleme_basladi(const char *thread_id, const char *tampon_adi, TamponBeklemeTuru tur) {
    pthread_mutex_lock(&g_kilit);
    if (g_calisiyor) {
        int t = thread_bul(thread_id);
        int r = tampon_bul(tampon_adi);
        if (t >= 0 && r >= 0) {
            g_th[t].durum = DURUM_TAMPON_BEKLIYOR;
            g_th[t].hedef = r;
            g_th[t].tampon_turu = tur;
            g_th[t].bekleme_no++;
        }
    }
    pthread_mutex_unlock(&g_kilit);
}

void deadlock_tampon_bekleme_bitti(const char *thread_id) {
    pthread_mutex_lock(&g_kilit);
    if (g_calisiyor) {
        int t = thread_bul(thread_id);
        if (t >= 0) {
            g_th[t].durum = DURUM_AKTIF;
            g_th[t].bekleme_no++;
        }
    }
    pthread_mutex_unlock(&g_kilit);
}

int deadlock_tespit_edildi(void) {
    return atomic_load(&g_tespit);
}

int deadlock_sayisi(void) {
    return atomic_load(&g_sayi);
}