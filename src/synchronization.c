#include "synchronization.h"
#include "logging.h"
#include <stdio.h>

/* Belirtilen mutex kilidini güvenli şekilde alır ve olayı loglar */
int guvenli_mutex_kilitle(pthread_mutex_t *mutex, const char *thread_id, const char *kaynak_adi) {
    if (mutex == NULL) {
        return -1;
    }

    /* Kilitlenme durumunda hangi thread'in nerede takıldığını görmek için bekleme logu */
    log_kilit_olayi(thread_id, kaynak_adi, "bekliyor");

    int sonuc = pthread_mutex_lock(mutex);
    if (sonuc == 0) {
        log_kilit_olayi(thread_id, kaynak_adi, "aldi");
    } else {
        fprintf(stderr, "Hata: %s kilidi alinamadi (kod: %d)\n", kaynak_adi, sonuc);
    }
    return sonuc;
}

/* Belirtilen mutex kilidini güvenli şekilde bırakır ve olayı loglar */
int guvenli_mutex_coz(pthread_mutex_t *mutex, const char *thread_id, const char *kaynak_adi) {
    if (mutex == NULL) {
        return -1;
    }

    int sonuc = pthread_mutex_unlock(mutex);
    if (sonuc == 0) {
        log_kilit_olayi(thread_id, kaynak_adi, "birakti");
    } else {
        fprintf(stderr, "Hata: %s kilidi birakilamadi (kod: %d)\n", kaynak_adi, sonuc);
    }
    return sonuc;
}