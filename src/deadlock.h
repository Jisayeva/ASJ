#ifndef DEADLOCK_H
#define DEADLOCK_H

#include "config.h"

/*
* deadlock.h - kilitlenme tespit modülü
* yöntem - bekleme grafiği (Wait-for Graph) + DFS ile döngü arama.
* ayrı bir monitor thread belirli aralıklarla grafiği kurar ve döngü arar.
* kilitlenme bulunursa log_deadlock() ile loga ve terminale bildirilir.
*
* Thread ve kaynak adları, diğer modüllerle aynı biçimde (string) kullanılır:
* thread_id -> "P1", "C3" ; tampon adı -> "A", "B".
*/


// Semafor beklemesinin türü (buffer.c içindeki sem_wait çağrıları için)
typedef enum {
    BEKLEME_TAMPON_DOLU,  // üretici: boş yer bekliyor (bos_yer semaforu)
    BEKLEME_TAMPON_BOS  // tüketici: veri bekliyor (dolu_yer semaforu)
} TamponBeklemeTuru;

// Monitor thread'i başlatır. Topoloji bilgisi (kim hangi tamponu okur/ yazar) cfg'den alınır.
int deadlock_baslat(const Config *cfg, int kontrol_araligi_ms);

// Monitor thread'i durdurur ve kaynakları serbest bırakır
void deadlock_durdur(void);

// Kancalar: synchronization.c içindeki guvenli_mutex_* sarmalayıcılarından çağrılır
void deadlock_bekleme_basladi(const char *thread_id, const char *kaynak_adi); // lock'tan Önce
void deadlock_kilit_alindi(const char *thread_id, const char *kaynak_adi); // lock'tan Sonra
void deadlock_kilit_birakildi(const char *thread_id, const char *kaynak_adi); // unlock'tan Sonra

// Kancalar: buffer.c içinde sem_wait'ten önce/sonra çağrılır
void deadlock_tampon_bekleme_basladi(const char *thread_id, const char *tampon_adi, TamponBeklemeTuru tur);
void deadlock_tampon_bekleme_bitti(const char *thread_id);

// Kilitlenme durumunun tespit edilip edilmediğini döndürür.
// main.c bu bayrağa bakıp programı sonlandırabilir
int deadlock_tespit_edildi(void);

// Toplam tespit edilen kilitlenme sayısı
int deadlock_sayisi(void);

#endif