#ifndef DEADLOCK_H
#define DEADLOCK_H

#include "config.h"

/*
 * deadlock.h - Kilitlenme (deadlock) tespit modülü
 *
 * Yöntem: Bekleme Grafiği (Wait-for Graph) + DFS ile döngü arama.
 * Ayrı bir monitor thread belirli aralıklarla grafiği kurar ve döngü arar.
 * Kilitlenme bulunursa log_deadlock() ile loga ve terminale bildirir.
 *
 * Thread ve kaynak adları, diğer modüllerle aynı biçimde (string) kullanılır:
 * thread_id -> "P1", "C3" ; kaynak/tampon adı -> "A", "B".
 */

/* Semafor beklemesinin türü (buffer.c içindeki sem_wait çağrıları için) */
typedef enum {
    BEKLEME_TAMPON_DOLU,   /* üretici: boş yer bekliyor (bos_yer semaforu)  */
    BEKLEME_TAMPON_BOS     /* tüketici: veri bekliyor   (dolu_yer semaforu) */
} TamponBeklemeTuru;

/* Monitor thread'i başlatır. Topoloji bilgisi (kim hangi tamponu okur/yazar) cfg'den alınır.
   Başarılıysa 0, hata varsa -1 döner (config_oku ve buffer_baslat ile aynı kural).
   Tüm deneylerde çağrılır; kilitlenme yoksa monitor sessizce çalışmaya devam eder. */
int  deadlock_baslat(const Config *cfg, int kontrol_araligi_ms);

/* Monitor thread'i durdurur ve kaynakları serbest bırakır */
void deadlock_durdur(void);

/* --- Kancalar: synchronization.c içindeki guvenli_mutex_* sarmalayıcılarından çağrılır --- */
void deadlock_bekleme_basladi(const char *thread_id, const char *kaynak_adi);  /* lock'tan ÖNCE   */
void deadlock_kilit_alindi(const char *thread_id, const char *kaynak_adi);     /* lock'tan SONRA  */
void deadlock_kilit_birakildi(const char *thread_id, const char *kaynak_adi);  /* unlock'tan SONRA */

/* --- Kancalar: buffer.c içinde sem_wait'ten önce/sonra çağrılır --- */
void deadlock_tampon_bekleme_basladi(const char *thread_id, const char *tampon_adi,
                                     TamponBeklemeTuru tur);
void deadlock_tampon_bekleme_bitti(const char *thread_id);

/* Kilitlenme tespit edildi mi? (main.c bu bayrağa bakıp programı sonlandırabilir) */
int  deadlock_tespit_edildi(void);

/* Toplam tespit edilen kilitlenme sayısı (performans raporundaki "kilitlenme sıklığı") */
int  deadlock_sayisi(void);

#endif
