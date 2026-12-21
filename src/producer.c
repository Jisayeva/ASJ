/* nanosleep, clock_gettime ve rand_r fonksiyonlarını kullanabilmek için */
#define _POSIX_C_SOURCE 200809L

#include "producer.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

/* Programın çalışmaya devam edip etmediğini tutan ortak bayrak.
   Birden fazla thread aynı anda okuduğu için atomic tanımlandı (yarış durumu olmasın) */
static atomic_int calisiyor = 1;

/* Tüm thread'lere durmalarını bildirir */
void thread_durdur(void) {
    atomic_store(&calisiyor, 0);
}

/* Thread'lerin devam edip etmeyeceğini döndürür */
int thread_calisiyor_mu(void) {
    return atomic_load(&calisiyor);
}

/* Şu anki zamanı milisaniye cinsinden döndürür.
   CLOCK_MONOTONIC sistem saati değişse bile geri gitmez, süre ölçümü için uygundur */
double thread_zaman_ms(void) {
    struct timespec simdi;
    clock_gettime(CLOCK_MONOTONIC, &simdi);
    return simdi.tv_sec * 1000.0 + simdi.tv_nsec / 1000000.0;
}

/* Ölçülen bekleme süresini thread'in istatistiğine ekler */
void thread_istatistik_ekle(ThreadIstatistik *istatistik, double bekleme_ms) {
    istatistik->islem_sayisi++;
    istatistik->toplam_bekleme_ms += bekleme_ms;

    /* Eşikten uzun süren işlem, tampon dolu/boş olduğu için beklenmiş demektir */
    if (bekleme_ms > BLOKE_ESIK_MS) {
        istatistik->bloke_sayisi++;
        istatistik->toplam_bloke_ms += bekleme_ms;
    }
}

/* Üretici thread: belirli aralıklarla rastgele tamsayı üretip çıkış tamponuna ekler */
void *uretici_calis(void *parametre) {
    ThreadBilgi *bilgi = (ThreadBilgi *)parametre;

    /* rand() thread-safe olmadığı için her thread kendi tohumuyla rand_r kullanır */
    unsigned int tohum = (unsigned int)time(NULL) ^ (unsigned int)(uintptr_t)bilgi;

    /* Config'teki aralık (ms), nanosleep'in beklediği saniye + nanosaniye biçimine çevrilir */
    struct timespec aralik;
    aralik.tv_sec = bilgi->ayar->aralik_ms / 1000;
    aralik.tv_nsec = (bilgi->ayar->aralik_ms % 1000) * 1000000L;

    while (thread_calisiyor_mu()) {
        /* Üretim aralığı kadar bekle (ör. P1:2 ise 2 ms) */
        nanosleep(&aralik, NULL);

        /* Beklerken süre dolmuş olabilir, tekrar kontrol et */
        if (!thread_calisiyor_mu()) {
            break;
        }

        /* 1-1000 arası pozitif tamsayı üret; tamponun -1 (kapalı) dönüşüyle karışmaz */
        int deger = rand_r(&tohum) % 1000 + 1;

        /* Tampon doluysa buffer_ekle içinde beklenir; bu süreyi ölçüyoruz */
        double baslangic = thread_zaman_ms();
        int sonuc = buffer_ekle(bilgi->cikti, deger, bilgi->ayar->id);
        double bitis = thread_zaman_ms();

        /* Tampon kapatıldıysa (süre doldu) veri eklenmemiştir, döngüden çık */
        if (sonuc != 0) {
            break;
        }

        thread_istatistik_ekle(&bilgi->istatistik, bitis - baslangic);
    }

    return NULL;
}