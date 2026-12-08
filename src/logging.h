#ifndef LOGGING_H
#define LOGGING_H

/* Loglama alt sistemini (log mutex ve dosya çıktısını) başlatır */
void log_baslat(const char *dosya_yolu);

/* Üretici ve tüketici olaylarını loglar */
void log_uretim(const char *thread_id, const char *tampon_adi, int deger);
void log_tuketim(const char *thread_id, const char *tampon_adi, int deger);

/* Senkronizasyon (kilit alma/bırakma/bekleme) olaylarını loglar */
void log_kilit_olayi(const char *thread_id, const char *kaynak_adi, const char *durum);

/* Kilitlenme (deadlock) tespit edildiğinde uyarı logu basar */
void log_deadlock(const char *mesaj);

/* Loglama kaynaklarını serbest bırakır */
void log_kapat(void);

#endif