/* nanosleep fonksiyonunu kullanabilmek için */
#define _POSIX_C_SOURCE 200809L

#include "consumer.h"
#include <time.h>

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

    while (thread_calisiyor_mu()) {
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