/* pthread_timedjoin_np (GNU uzantısı), nanosleep ve clock_gettime için */
#define _GNU_SOURCE

#include <pthread.h>
#include <stdio.h>
#include <time.h>

#include "buffer.h"
#include "config.h"
#include "consumer.h"
#include "deadlock.h"
#include "logging.h"
#include "producer.h"

/* Kilitlenme modülünün bekleme grafiğini kontrol etme aralığı (ms) */
#define DEADLOCK_KONTROL_ARALIGI_MS 100

/* Ana döngünün süre ve kilitlenme kontrolü yapma aralığı (ms) */
#define ANA_DONGU_ARALIGI_MS 100

/* Süre dolduktan sonra thread'lerin bitmesi için beklenecek en uzun süre (sn) */
#define THREAD_BITIS_BEKLEME_SN 2

/* Programın nasıl çalıştırılacağını ekrana yazar */
static void kullanim_yazdir(const char *program_adi) {
    fprintf(stderr, "Kullanim: %s <config_dosyasi>\n", program_adi);
    fprintf(stderr, "Ornek:    %s config/experiment1.conf\n", program_adi);
}

/* Verilen milisaniye kadar bekler */
static void milisaniye_bekle(int milisaniye) {
    struct timespec sure;
    sure.tv_sec = milisaniye / 1000;
    sure.tv_nsec = (milisaniye % 1000) * 1000000L;
    nanosleep(&sure, NULL);
}

/* Thread türünü ekrana yazdırılacak metne çevirir */
static const char *thread_tur_adi(ThreadTuru tur) {
    switch (tur) {
        case THREAD_URETICI:  return "Uretici";
        case THREAD_TUKETICI: return "Tuketici";
        case THREAD_ISLEYICI: return "Isleyici";
    }
    return "Bilinmiyor";
}

/* Tampon adına göre tamponu bulur; ad boşsa ya da tampon yoksa NULL döner */
static BoundedBuffer *tampon_bul(BoundedBuffer tamponlar[], const Config *cfg, const char *ad) {
    if (ad[0] == '\0') {
        return NULL;
    }
    int indeks = config_tampon_indeks(cfg, ad);
    if (indeks < 0) {
        return NULL;
    }
    return &tamponlar[indeks];
}

/* Her thread'in ve tüm sistemin performans sonuçlarını ekrana yazar */
static void sonuclari_yazdir(const ThreadBilgi bilgiler[], int thread_sayisi,
                             double gecen_sure_sn, int bitmeyen_thread_sayisi) {
    long toplam_uretim = 0;
    long toplam_isleme = 0;
    long toplam_tuketim = 0;
    long toplam_islem = 0;
    double toplam_bekleme_ms = 0.0;
    long toplam_bloke_sayisi = 0;
    double toplam_bloke_ms = 0.0;

    printf("\n================ PERFORMANS SONUCLARI ================\n");
    printf("Calisma suresi: %.2f sn\n\n", gecen_sure_sn);
    printf("%-8s %-9s %8s %12s %18s %8s %16s\n",
           "Thread", "Tur", "Islem", "Verim(/sn)", "Ortalama Bekleme", "Bloke", "Bloke Suresi");

    for (int i = 0; i < thread_sayisi; i++) {
        const ThreadIstatistik *istatistik = &bilgiler[i].istatistik;

        /* Verim: saniyede yapılan işlem sayısı */
        double verim = (gecen_sure_sn > 0.0) ? istatistik->islem_sayisi / gecen_sure_sn : 0.0;

        /* Ortalama bekleme: bir tampon işleminin ortalama süresi */
        double ortalama_bekleme = (istatistik->islem_sayisi > 0)
            ? istatistik->toplam_bekleme_ms / istatistik->islem_sayisi : 0.0;

        printf("%-8s %-9s %8ld %12.2f %15.4f ms %8ld %13.2f ms\n",
               bilgiler[i].ayar->id, thread_tur_adi(bilgiler[i].ayar->tur),
               istatistik->islem_sayisi, verim, ortalama_bekleme,
               istatistik->bloke_sayisi, istatistik->toplam_bloke_ms);

        /* İşleyici veriyi bir tampondan diğerine aktardığı için ayrı sayılır;
           tüketime eklenirse aynı veri iki kez sayılmış olur */
        if (bilgiler[i].ayar->tur == THREAD_URETICI) {
            toplam_uretim += istatistik->islem_sayisi;
        } else if (bilgiler[i].ayar->tur == THREAD_ISLEYICI) {
            toplam_isleme += istatistik->islem_sayisi;
        } else {
            toplam_tuketim += istatistik->islem_sayisi;
        }

        toplam_islem += istatistik->islem_sayisi;
        toplam_bekleme_ms += istatistik->toplam_bekleme_ms;
        toplam_bloke_sayisi += istatistik->bloke_sayisi;
        toplam_bloke_ms += istatistik->toplam_bloke_ms;
    }

    int kilitlenme_sayisi = deadlock_sayisi();

    printf("\n--- Sistem Geneli ---\n");
    printf("Toplam uretim            : %ld\n", toplam_uretim);
    printf("Toplam isleme (aktarma)  : %ld\n", toplam_isleme);
    printf("Toplam tuketim           : %ld\n", toplam_tuketim);
    printf("Sistem verimi            : %.2f tuketim/sn\n",
           (gecen_sure_sn > 0.0) ? toplam_tuketim / gecen_sure_sn : 0.0);
    printf("Ortalama bekleme suresi  : %.4f ms\n",
           (toplam_islem > 0) ? toplam_bekleme_ms / toplam_islem : 0.0);
    printf("Bloke olma               : %ld islem, toplam %.2f ms\n",
           toplam_bloke_sayisi, toplam_bloke_ms);
    printf("Tespit edilen kilitlenme : %d\n", kilitlenme_sayisi);
    printf("Kilitlenme sikligi       : %.2f / dakika\n",
           (gecen_sure_sn > 0.0) ? kilitlenme_sayisi / (gecen_sure_sn / 60.0) : 0.0);

    if (bitmeyen_thread_sayisi > 0) {
        printf("Uyari: %d thread sure dolduktan sonra bloke kaldi.\n", bitmeyen_thread_sayisi);
    }
    printf("======================================================\n");
}

int main(int argc, char *argv[]) {
    /* make runN çıktıyı tee'ye aktarırken printf tamponlanır; kilitlenmede erken
       çıkışta son loglar kaybolmasın diye her satır hemen yazdırılır */
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Config dosyası ilk argüman olarak verilmeli (Makefile: make run1 ... run5) */
    if (argc < 2) {
        kullanim_yazdir(argv[0]);
        return 1;
    }

    /* Büyük yapılar stack'i doldurmasın diye static tanımlandı (sıfırla başlarlar) */
    static Config cfg;
    static BoundedBuffer tamponlar[CFG_MAX_TAMPON];
    static ThreadBilgi bilgiler[CFG_MAX_THREAD];
    static pthread_t threadler[CFG_MAX_THREAD];

    if (config_oku(argv[1], &cfg) != 0) {
        fprintf(stderr, "Hata: %s yapilandirma dosyasi okunamadi.\n", argv[1]);
        return 1;
    }

    /* Loglar terminale yazılır; make runN terminal çıktısını logs/ altına kaydeder */
    log_baslat(NULL);
    config_yazdir(&cfg);

    /* 1) Tamponları oluştur (cfg.tamponlar ile aynı sırada, indeksler eşleşsin) */
    int olusan_tampon = 0;
    for (int i = 0; i < cfg.tampon_sayisi; i++) {
        if (buffer_baslat(&tamponlar[i], cfg.tamponlar[i].ad, cfg.tamponlar[i].kapasite) != 0) {
            fprintf(stderr, "Hata: %s tamponu olusturulamadi.\n", cfg.tamponlar[i].ad);
            for (int j = 0; j < olusan_tampon; j++) {
                buffer_temizle(&tamponlar[j]);
            }
            log_kapat();
            return 1;
        }
        olusan_tampon++;
    }

    /* 2) Kilitlenme takibini thread'lerden önce başlat, ilk andan itibaren izlesin */
    int deadlock_basladi = (deadlock_baslat(&cfg, DEADLOCK_KONTROL_ARALIGI_MS) == 0);
    if (!deadlock_basladi) {
        fprintf(stderr, "Uyari: kilitlenme tespit modulu baslatilamadi.\n");
    }

    /* 3) Config'teki her thread için bilgi paketini hazırla ve thread'i başlat */
    int olusan_thread = 0;
    for (int i = 0; i < cfg.thread_sayisi; i++) {
        ThreadBilgi *bilgi = &bilgiler[i];
        bilgi->ayar = &cfg.threadler[i];
        bilgi->girdi = tampon_bul(tamponlar, &cfg, cfg.threadler[i].girdi_tampon);
        bilgi->cikti = tampon_bul(tamponlar, &cfg, cfg.threadler[i].cikti_tampon);
        bilgi->deadlock_modu = cfg.deadlock_modu;

        /* Üretici yazacağı, tüketici ve işleyici okuyacağı tampona ihtiyaç duyar */
        int uretici_mi = (bilgi->ayar->tur == THREAD_URETICI);
        if ((uretici_mi && bilgi->cikti == NULL) || (!uretici_mi && bilgi->girdi == NULL)) {
            fprintf(stderr, "Hata: %s thread'i icin tampon bulunamadi.\n", bilgi->ayar->id);
            break;
        }

        void *(*thread_fonksiyonu)(void *) = uretici_mi ? uretici_calis : tuketici_calis;

        if (pthread_create(&threadler[i], NULL, thread_fonksiyonu, bilgi) != 0) {
            fprintf(stderr, "Hata: %s thread'i olusturulamadi.\n", bilgi->ayar->id);
            break;
        }
        olusan_thread++;
    }
    int baslatma_basarili = (olusan_thread == cfg.thread_sayisi);

    /* 4) Çalışma süresi boyunca bekle; kilitlenme tespit edilirse erken bitir */
    double baslangic_ms = thread_zaman_ms();
    double calisma_suresi_ms = cfg.sure_sn * 1000.0;
    int kilitlenme_oldu = 0;

    if (baslatma_basarili) {
        while (thread_zaman_ms() - baslangic_ms < calisma_suresi_ms) {
            milisaniye_bekle(ANA_DONGU_ARALIGI_MS);

            if (deadlock_basladi && deadlock_tespit_edildi()) {
                printf("\nKilitlenme tespit edildi, program erken sonlandiriliyor.\n");
                kilitlenme_oldu = 1;
                break;
            }
        }
    }
    double gecen_sure_sn = (thread_zaman_ms() - baslangic_ms) / 1000.0;

    /* 5) Kapanış sırası: thread'leri durdur -> tamponları kapat ->
          kilitlenme takibini durdur -> thread'lerin bitmesini bekle */
    thread_durdur();

    /* buffer_kapat tamponun kilidini alır; kilitlenmede bu kilitler thread'lerde
       kaldığı için main de takılırdı. Bu durumda tamponlar kapatılmaz,
       takılı thread'leri aşağıdaki süre sınırlı bekleme yakalar */
    if (!kilitlenme_oldu && cfg.deadlock_modu == 0) {
        for (int i = 0; i < olusan_tampon; i++) {
            buffer_kapat(&tamponlar[i]);
        }
    }

    /* Kapanışta bekleyen thread'ler yanlışlıkla kilitlenme sayılmasın diye
       takip, thread'ler beklenmeden önce durdurulur */
    if (deadlock_basladi) {
        deadlock_durdur();
    }

    /* Kilitlenmede mutex bekleyen thread'ler uyanamaz; program asılı kalmasın
       diye pthread_join yerine süre sınırlı bekleme kullanılır */
    struct timespec son_bekleme_zamani;
    clock_gettime(CLOCK_REALTIME, &son_bekleme_zamani);
    son_bekleme_zamani.tv_sec += THREAD_BITIS_BEKLEME_SN;

    int bitmeyen_thread = 0;
    for (int i = 0; i < olusan_thread; i++) {
        if (pthread_timedjoin_np(threadler[i], NULL, &son_bekleme_zamani) != 0) {
            printf("Uyari: %s thread'i bloke kaldi, bitmesi beklenmiyor.\n", bilgiler[i].ayar->id);
            bitmeyen_thread++;
        }
    }

    /* 6) Performans sonuçlarını yazdır */
    sonuclari_yazdir(bilgiler, olusan_thread, gecen_sure_sn, bitmeyen_thread);

    /* 7) Kaynakları serbest bırak. Bloke kalan thread varken semaforları yok etmek
       tanımsız davranıştır; bu durumda tamponlar temizlenmez, bellek program bitince geri alınır */
    if (bitmeyen_thread == 0) {
        for (int i = 0; i < olusan_tampon; i++) {
            buffer_temizle(&tamponlar[i]);
        }
    }

    log_kapat();
    return baslatma_basarili ? 0 : 1;
}