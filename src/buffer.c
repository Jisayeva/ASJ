#include "buffer.h"
#include "synchronization.h"
#include "logging.h"
#include "deadlock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Sınırlı tamponu başlatır, bellek ayırır ve semafor/mutex yapılarını kurar */
int buffer_baslat(BoundedBuffer *buf, const char *ad, int kapasite) {
    if (buf == NULL || kapasite <= 0) {
        return -1;
    }

    strncpy(buf->ad, ad, sizeof(buf->ad) - 1);
    buf->ad[sizeof(buf->ad) - 1] = '\0';

    buf->veri = (int *)malloc(sizeof(int) * kapasite);
    if (buf->veri == NULL) {
        perror("Tampon icin bellek ayrilamadi");
        return -1;
    }

    buf->kapasite = kapasite;
    buf->bas = 0;
    buf->son = 0;
    buf->eleman_sayisi = 0;
    buf->kapali = false;

    /* Mutex ve semaforların başlatılması */
    pthread_mutex_init(&buf->kilit, NULL);
    sem_init(&buf->bos_yer, 0, kapasite); /* Başlangıçta tüm yerler boş */
    sem_init(&buf->dolu_yer, 0, 0);       /* Başlangıçta hiç öğe yok */

    return 0;
}

/* Tampona yeni veri ekler; tampon doluysa bekler, kapalıysa -1 döner */
int buffer_ekle(BoundedBuffer *buf, int deger, const char *thread_id) {
    if (buf == NULL) return -1;

    /* Tampon zaten kapatıldıysa hiç beklemeden çık */
    pthread_mutex_lock(&buf->kilit);
    bool kapali_mi = buf->kapali;
    pthread_mutex_unlock(&buf->kilit);
    if (kapali_mi) {
        return -1;
    }

    /* Boş yer yoksa üretici burada bloke olur ve bekler */
    deadlock_tampon_bekleme_basladi(thread_id, buf->ad, BEKLEME_TAMPON_DOLU);
    sem_wait(&buf->bos_yer);
    deadlock_tampon_bekleme_bitti(thread_id);


    /* Kritik bölgeye giriş: tampon dizisini koru */
    guvenli_mutex_kilitle(&buf->kilit, thread_id, buf->ad);

    /* Uyanınca tamponun kapanıp kapanmadığını tekrar kontrol et */
    if (buf->kapali) {
        guvenli_mutex_coz(&buf->kilit, thread_id, buf->ad);
        /* Bekleyen diğer üreticilerin de uyanması için sinyali ilet */
        sem_post(&buf->bos_yer);
        return -1;
    }

    buf->veri[buf->son] = deger;
    buf->son = (buf->son + 1) % buf->kapasite;
    buf->eleman_sayisi++;

    log_uretim(thread_id, buf->ad, deger);

    /* Kritik bölgeden çıkış */
    guvenli_mutex_coz(&buf->kilit, thread_id, buf->ad);

    /* Tüketicilere tamponda yeni veri olduğunu bildir */
    sem_post(&buf->dolu_yer);
    return 0;
}

/* Tampondan veri çıkarır; tampon boşsa bekler, kapalıysa -1 döner */
int buffer_cikar(BoundedBuffer *buf, const char *thread_id) {
    if (buf == NULL) return -1;

    /* Tampon zaten kapatıldıysa hiç beklemeden çık */
    pthread_mutex_lock(&buf->kilit);
    bool kapali_mi = buf->kapali;
    pthread_mutex_unlock(&buf->kilit);
    if (kapali_mi) {
        return -1;
    }

    /* Tamponda veri yoksa tüketici burada bloke olur ve bekler */
    deadlock_tampon_bekleme_basladi(thread_id, buf->ad, BEKLEME_TAMPON_BOS);
    sem_wait(&buf->dolu_yer);
    deadlock_tampon_bekleme_bitti(thread_id);


    /* Kritik bölgeye giriş: tampon dizisini koru */
    guvenli_mutex_kilitle(&buf->kilit, thread_id, buf->ad);

    /* Uyanınca tamponun kapanıp kapanmadığını tekrar kontrol et */
    if (buf->kapali) {
        guvenli_mutex_coz(&buf->kilit, thread_id, buf->ad);
        /* Bekleyen diğer tüketicilerin de uyanması için sinyali ilet */
        sem_post(&buf->dolu_yer);
        return -1;
    }

    int alinan_deger = buf->veri[buf->bas];
    buf->veri[buf->bas] = 0; /* Tüketilen veriyi tampondan temizle */
    buf->bas = (buf->bas + 1) % buf->kapasite;
    buf->eleman_sayisi--;

    log_tuketim(thread_id, buf->ad, alinan_deger);

    /* Kritik bölgeden çıkış */
    guvenli_mutex_coz(&buf->kilit, thread_id, buf->ad);

    /* Üreticilere tamponda boş yer açıldığını bildir */
    sem_post(&buf->bos_yer);

    return alinan_deger;
}

/* Tamponun tamamen dolu olup olmadığını döndürür */
bool buffer_dolu_mu(BoundedBuffer *buf) {
    if (buf == NULL) return false;
    pthread_mutex_lock(&buf->kilit);
    bool durum = (buf->eleman_sayisi == buf->kapasite);
    pthread_mutex_unlock(&buf->kilit);
    return durum;
}

/* Tamponun tamamen boş olup olmadığını döndürür */
bool buffer_bos_mu(BoundedBuffer *buf) {
    if (buf == NULL) return true;
    pthread_mutex_lock(&buf->kilit);
    bool durum = (buf->eleman_sayisi == 0);
    pthread_mutex_unlock(&buf->kilit);
    return durum;
}

/* Tampon belleğini ve senkronizasyon kaynaklarını serbest bırakır */
void buffer_temizle(BoundedBuffer *buf) {
    if (buf == NULL) return;

    free(buf->veri);
    buf->veri = NULL;
    pthread_mutex_destroy(&buf->kilit);
    sem_destroy(&buf->bos_yer);
    sem_destroy(&buf->dolu_yer);
}

/* Tamponu kapatır ve semaforlarda bekleyen iş parçacıklarını uyandırır */
void buffer_kapat(BoundedBuffer *buf) {
    if (buf == NULL) return;

    pthread_mutex_lock(&buf->kilit);
    buf->kapali = true;
    pthread_mutex_unlock(&buf->kilit);

    /* Uyanan thread'ler zincirleme olarak diğer bekleyenleri de uyandırır */
    sem_post(&buf->bos_yer);
    sem_post(&buf->dolu_yer);
}