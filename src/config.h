#ifndef CONFIG_H
#define CONFIG_H

/*
 * config.h - Yapılandırma dosyası ayrıştırıcısı (Configuration Parser)
 *
 * Desteklenen satır biçimleri ("//" sonrası yorumdur, boş satırlar atlanır):
 *   A[22]            -> A tamponu, kapasite 22
 *   t:60             -> çalışma süresi (saniye)
 *   P1>A             -> P1 ÜRETİCİ: A tamponuna yazar
 *   A>C1             -> C1 TÜKETİCİ: A tamponundan okur
 *   B>C3>A           -> C3 İŞLEYİCİ: B'den okur, işleyip A'ya yazar
 *   P1:2             -> P1 her 2 ms'de bir çalışır (üretim/tüketim aralığı)
 *   deadlock_modu:1  -> (isteğe bağlı) Deney 3 için yapay kilitlenme modu
 *
 * Not: Satırların sırası önemli değildir (dosya üç geçişte okunur). Bir adın tampon mu
 * thread mi olduğu, A[22] gibi tanımlı tampon adlarına bakılarak anlaşılır.
 * Thread kimliği ve tampon adı yalnızca harf, rakam ve alt çizgi içerebilir (en çok 15 karakter);
 * "t" ve "deadlock_modu" ayrılmış anahtar kelimelerdir, thread adı olamaz.
 */

/* buffer.h içindeki BoundedBuffer.ad[16] ve thread_id ile aynı boyut */
#define CFG_AD_UZUNLUK    16
#define CFG_MAX_TAMPON    8
#define CFG_MAX_THREAD    64

/* Thread türleri */
typedef enum {
    THREAD_URETICI,    /* yalnızca tampona yazar            (P1>A)    */
    THREAD_TUKETICI,   /* yalnızca tampondan okur           (A>C1)    */
    THREAD_ISLEYICI    /* bir tampondan okur, diğerine yazar (B>C3>A) */
} ThreadTuru;

/* Tek bir tamponun ayarı */
typedef struct {
    char ad[CFG_AD_UZUNLUK];       /* Tampon adı (ör. "A")  */
    int  kapasite;                 /* Tampon boyutu         */
} TamponAyar;

/* Tek bir thread'in ayarı */
typedef struct {
    char       id[CFG_AD_UZUNLUK];             /* Thread kimliği (ör. "P1", "C3") */
    ThreadTuru tur;                            /* Üretici / tüketici / işleyici   */
    char       girdi_tampon[CFG_AD_UZUNLUK];   /* Okunan tampon, yoksa ""         */
    char       cikti_tampon[CFG_AD_UZUNLUK];   /* Yazılan tampon, yoksa ""        */
    int        aralik_ms;                      /* Çalışma aralığı (milisaniye)    */
} ThreadAyar;

/* Yapılandırma dosyasının tamamı */
typedef struct {
    int        sure_sn;                        /* Çalışma süresi (saniye)         */
    int        deadlock_modu;                  /* 1 ise yapay kilitlenme modu     */
    int        tampon_sayisi;
    TamponAyar tamponlar[CFG_MAX_TAMPON];
    int        thread_sayisi;
    ThreadAyar threadler[CFG_MAX_THREAD];
} Config;

/*
 * Dosyayı okuyup cfg yapısını doldurur.
 * Başarılıysa 0, hata varsa -1 döner; hata mesajı (satır numarasıyla) stderr'e yazılır.
 * Doğrulamalar: bilinmeyen tampon, aralığı eksik thread, en az 3 thread şartı.
 */
int config_oku(const char *dosya_yolu, Config *cfg);

/* Okunan yapılandırmayı ekrana yazdırır (test ve log amaçlı) */
void config_yazdir(const Config *cfg);

/* Tampon adına göre cfg->tamponlar içindeki indeksi döndürür, yoksa -1 */
int config_tampon_indeks(const Config *cfg, const char *ad);

#endif
