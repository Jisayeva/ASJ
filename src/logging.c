#define _POSIX_C_SOURCE 200809L
#include "logging.h"
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>

/* Log çıktılarının birbirine karışmasını önleyen özel kilit */
static pthread_mutex_t log_kilidi = PTHREAD_MUTEX_INITIALIZER;
static FILE *log_dosyasi = NULL;

/* O anki zamanı HH:MM:SS biçiminde metne çeviren yardımcı fonksiyon */
static void zaman_damgasi_al(char *tampon, size_t boyut) {
    time_t simdi = time(NULL);
    struct tm zaman_bilgisi;
    if (localtime_r(&simdi, &zaman_bilgisi) != NULL) {
        strftime(tampon, boyut, "%H:%M:%S", &zaman_bilgisi);
    } else {
        snprintf(tampon, boyut, "00:00:00");
    }
}

/* Loglama alt sistemini başlatır; dosya yolu verilirse dosyayı açar */
void log_baslat(const char *dosya_yolu) {
    pthread_mutex_lock(&log_kilidi);
    if (dosya_yolu != NULL) {
        log_dosyasi = fopen(dosya_yolu, "w");
        if (log_dosyasi == NULL) {
            perror("Log dosyasi acilamadi");
        }
    }
    pthread_mutex_unlock(&log_kilidi);
}

/* Üreticinin tampona veri eklemesini loglar */
void log_uretim(const char *thread_id, const char *tampon_adi, int deger) {
    char zaman[16];

    pthread_mutex_lock(&log_kilidi);
    zaman_damgasi_al(zaman, sizeof(zaman));
    printf("[%s] [URETIM] Is parcacigi %s -> %s tamponuna %d degerini ekledi.\n",
           zaman, thread_id, tampon_adi, deger);
    if (log_dosyasi != NULL) {
        fprintf(log_dosyasi, "[%s] [URETIM] Is parcacigi %s -> %s tamponuna %d degerini ekledi.\n",
                zaman, thread_id, tampon_adi, deger);
        fflush(log_dosyasi);
    }
    pthread_mutex_unlock(&log_kilidi);
}

/* Tüketicinin tampondan veri almasını loglar */
void log_tuketim(const char *thread_id, const char *tampon_adi, int deger) {
    char zaman[16];

    pthread_mutex_lock(&log_kilidi);
    zaman_damgasi_al(zaman, sizeof(zaman));
    printf("[%s] [TUKETIM] Is parcacigi %s <- %s tamponundan %d degerini tuketti.\n",
           zaman, thread_id, tampon_adi, deger);
    if (log_dosyasi != NULL) {
        fprintf(log_dosyasi, "[%s] [TUKETIM] Is parcacigi %s <- %s tamponundan %d degerini tuketti.\n",
                zaman, thread_id, tampon_adi, deger);
        fflush(log_dosyasi);
    }
    pthread_mutex_unlock(&log_kilidi);
}

/* Kilit alma, bekleme ve bırakma olaylarını loglar */
void log_kilit_olayi(const char *thread_id, const char *kaynak_adi, const char *durum) {
    char zaman[16];

    pthread_mutex_lock(&log_kilidi);
    zaman_damgasi_al(zaman, sizeof(zaman));
    printf("[%s] [SENKRONIZASYON] Is parcacigi %s, %s kilidini %s.\n",
           zaman, thread_id, kaynak_adi, durum);
    if (log_dosyasi != NULL) {
        fprintf(log_dosyasi, "[%s] [SENKRONIZASYON] Is parcacigi %s, %s kilidini %s.\n",
                zaman, thread_id, kaynak_adi, durum);
        fflush(log_dosyasi);
    }
    pthread_mutex_unlock(&log_kilidi);
}

/* Kilitlenme (Deadlock) tespit edildiğinde uyarı basar */
void log_deadlock(const char *mesaj) {
    char zaman[16];

    pthread_mutex_lock(&log_kilidi);
    zaman_damgasi_al(zaman, sizeof(zaman));
    printf("[%s] [DEADLOCK UYARISI] %s\n", zaman, mesaj);
    if (log_dosyasi != NULL) {
        fprintf(log_dosyasi, "[%s] [DEADLOCK UYARISI] %s\n", zaman, mesaj);
        fflush(log_dosyasi);
    }
    pthread_mutex_unlock(&log_kilidi);
}

/* Açık olan log dosyasını ve kaynakları kapatır */
void log_kapat(void) {
    pthread_mutex_lock(&log_kilidi);
    if (log_dosyasi != NULL) {
        fclose(log_dosyasi);
        log_dosyasi = NULL;
    }
    pthread_mutex_unlock(&log_kilidi);
}
