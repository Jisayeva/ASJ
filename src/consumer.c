/* nanosleep fonksiyonunu kullanabilmek için */
#define _POSIX_C_SOURCE 200809L

#include "consumer.h"
#include "synchronization.h"
#include <time.h>

/* Deney 3'te iki kilit alınırken araya konan bekleme süresi (ms) */
#define KILITLENME_BEKLEME_MS 5

/* Deney 3: girdi ve çıkış tamponlarının kilitlerini sırayla alıp bırakır.
   Ters yönde çalışan işleyiciler (ör. A>C1>B ve B>C3>A) kilitleri zıt sırada
   aldığı için kilitlenme oluşur */
static void kilitleri_sirayla_al_birak(ThreadBilgi *bilgi) {
    struct timespec bekleme;
    bekleme.tv_sec = 0;
    bekleme.tv_nsec = KILITLENME_BEKLEME_MS * 1000000L;

    guvenli_mutex_kilitle(&bilgi->girdi->kilit, bilgi->ayar->id, bilgi->girdi->ad);

    /* Karşı yöndeki thread'in de kendi ilk kilidini alabilmesi için kısa bekleme */
    nanosleep(&bekleme, NULL);

    guvenli_mutex_kilitle(&bilgi->cikti->kilit, bilgi->ayar->id, bilgi->cikti->ad);

    /* Kilitler ters sırada bırakılır; buffer_* fonksiyonları aynı kilitleri
       tekrar alacağı için kilitler bırakılmadan çağrılırlarsa thread kendini kilitler */
    guvenli_mutex_coz(&bilgi->cikti->kilit, bilgi->ayar->id, bilgi->cikti->ad);
    guvenli_mutex_coz(&bilgi->girdi->kilit, bilgi->ayar->id, bilgi->girdi->ad);
}

/* Tüketici/işleyici thread: girdi tamponundan veri alır, işler;
   işleyiciyse veriyi çıkış tamponuna ekler */
void *tuketici_calis(void *parametre) {
    ThreadBilgi *bilgi = (ThreadBilgi *)parametre;

    /* Config'teki aralık (ms), nanosleep'in beklediği saniye + nanosaniye biçimine çevrilir */
    struct timespec aralik;
    aralik.tv_sec = bilgi->ayar->aralik_ms / 1000;
    aralik.tv_nsec = (bilgi->ayar->aralik_ms % 1000) * 1000000L;

    /* İşleyici thread hem okur hem yazar */
    int isleyici_mi = (bilgi->ayar->tur == THREAD_ISLEYICI && bilgi->cikti != NULL);

    /* Yapay kilitlenme yalnızca Deney 3'te ve iki tampon kullanan işleyicilerde yapılır */
    int kilitlenme_modu = (bilgi->deadlock_modu == 1 && isleyici_mi);

    while (thread_calisiyor_mu()) {
        /* Deney 3: buffer_cikar'dan önce iki tamponun kilidi sırayla alınıp bırakılır */
        if (kilitlenme_modu) {
            kilitleri_sirayla_al_birak(bilgi);
        }

        /* Tampon boşsa buffer_cikar içinde beklenir; bu süreyi ölçüyoruz */
        double baslangic = thread_zaman_ms();
        int deger = buffer_cikar(bilgi->girdi, bilgi->ayar->id);
        double bekleme_ms = thread_zaman_ms() - baslangic;

        /* Tampon kapatıldıysa (süre doldu) -1 döner, döngüden çık */
        if (deger < 0) {
            break;
        }

        /* Alınan veri üzerinde hesaplama yapılıyormuş gibi aralık kadar bekle */
        nanosleep(&aralik, NULL);

        /* İşleyici, işlediği veriyi çıkış tamponuna ekler (süre dolmadıysa) */
        if (isleyici_mi && thread_calisiyor_mu()) {
            baslangic = thread_zaman_ms();
            int sonuc = buffer_ekle(bilgi->cikti, deger, bilgi->ayar->id);
            bekleme_ms += thread_zaman_ms() - baslangic;

            /* Çıkış tamponu kapatıldıysa aktarma yapılamadı, döngüden çık */
            if (sonuc != 0) {
                break;
            }
        }

        /* Okuma ve (varsa) yazma beklemeleri tek bir işlem olarak kaydedilir */
        thread_istatistik_ekle(&bilgi->istatistik, bekleme_ms);
    }

    return NULL;
}