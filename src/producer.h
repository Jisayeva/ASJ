#ifndef PRODUCER_H
#define PRODUCER_H

#include "buffer.h"
#include "config.h"

/*
 * producer.h - üretici iş parçacığı modülü
 *
 * Üretici thread belirli aralıklarla tamsayı üretip çıkış tamponuna ekler.
 * Thread'lerin ortak kullandığı yapılar (ThreadBilgi, ThreadIstatistik) ve
 * thread_ önekli ortak fonksiyonlar da burada tanımlanır;
 * consumer.h bu dosyayı include ederek aynılarını kullanır.
 */

/* Bir tampon işlemi bu süreden (ms) uzun sürerse thread bloke olmuş sayılır */
#define BLOKE_ESIK_MS 1.0

/* Her thread'in kendi performans ölçümleri (yalnızca kendisi yazar, kilit gerekmez) */
typedef struct {
    long islem_sayisi;        /* Başarılı üretim/tüketim sayısı (verim için) */
    double toplam_bekleme_ms; /* Tampon işlemlerinde geçen toplam süre */
    long bloke_sayisi;        /* Eşikten uzun süren işlem sayısı */
    double toplam_bloke_ms;   /* Bloke olunan işlemlerde geçen toplam süre */
} ThreadIstatistik;

/* main.c'nin pthread_create ile her thread'e verdiği bilgi paketi */
typedef struct {
    const ThreadAyar *ayar;      /* Config'ten gelen ayar (id, tür, aralık) */
    BoundedBuffer *girdi;        /* Okunan tampon, üreticide NULL */
    BoundedBuffer *cikti;        /* Yazılan tampon, tüketicide NULL */
    int deadlock_modu;           /* 1 ise Deney 3 için işleyici kilitleri sırayla alır */
    ThreadIstatistik istatistik; /* Thread'in ölçümleri, thread bitince main okur */
} ThreadBilgi;

/* Şu anki zamanı milisaniye cinsinden döndürür (süre ölçümü için) */
double thread_zaman_ms(void);

/* Ölçülen bekleme süresini thread'in istatistiğine ekler */
void thread_istatistik_ekle(ThreadIstatistik *istatistik, double bekleme_ms);

/* Çalışma süresi dolunca main.c çağırır; tüm thread'lere durmalarını bildirir */
void thread_durdur(void);

/* Thread'lerin döngüye devam edip etmeyeceğini döndürür (1: devam, 0: dur) */
int thread_calisiyor_mu(void);

/* Üretici thread fonksiyonu, parametre bir ThreadBilgi* olmalıdır */
void *uretici_calis(void *parametre);

#endif