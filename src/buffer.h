#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>

/* Paylaşılan sınırlı tampon (Bounded Buffer) veri yapısı */
typedef struct {
    char ad[16];             /* Tampon adı (ör. "A", "B") */
    int *veri;               /* Tamsayı öğelerin tutulduğu dinamik dizi */
    int kapasite;            /* Maksimum tampon boyutu */
    int bas;                 /* Okuma (tüketim) indeksi */
    int son;                 /* Yazma (üretim) indeksi */
    int eleman_sayisi;       /* Tampondaki mevcut öğe sayısı */
    bool kapali;
    pthread_mutex_t kilit;   /* Tampon kritik bölge kilidi */
    sem_t bos_yer;           /* Boş slot sayısını tutan semafor */
    sem_t dolu_yer;          /* Dolu slot sayısını tutan semafor */
} BoundedBuffer;

/* Tamponu başlatır ve bellek ayırır */
int buffer_baslat(BoundedBuffer *buf, const char *ad, int kapasite);

/* Tampon doluysa bekler, yer açıldığında veriyi ekler (başarı: 0, kapalı/hata: -1) */
int buffer_ekle(BoundedBuffer *buf, int deger, const char *thread_id);

/* Tampon boşsa bekler, veri geldiğinde çıkarıp döndürür (kapalı/hata: -1) */
int buffer_cikar(BoundedBuffer *buf, const char *thread_id);

/* Tamponu kapatır ve semaforlarda bekleyen iş parçacıklarını uyandırır */
void buffer_kapat(BoundedBuffer *buf);

/* Tamponun dolu veya boş olma durumunu kontrol eder */
bool buffer_dolu_mu(BoundedBuffer *buf);
bool buffer_bos_mu(BoundedBuffer *buf);

/* Ayrılan belleği ve senkronizasyon araçlarını temizler */
void buffer_temizle(BoundedBuffer *buf);

#endif