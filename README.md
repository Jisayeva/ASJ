# Çok İş Parçacıklı Üretici-Tüketici ve Kilitlenme Tespit Sistemi

**Grup:** ASJ — İşletim Sistemleri Dersi Projesi (2026-2027 Güz)

C ve POSIX iş parçacıkları (pthread) ile geliştirilmiş, sınırlı tamponlu üretici-tüketici simülasyonu ve çalışma anında kilitlenme (deadlock) tespit sistemi.

## Özellikler

- **Sınırlı tampon:** Dairesel dizi; bir mutex ve iki semafor ile korunur.
- **Yapılandırılabilir topoloji:** Tamponlar, süre, iş parçacığı bağlantıları ve aralıkları `.conf` dosyasından okunur.
- **Zaman damgalı loglama:** Üretim, tüketim, kilit bekleme/alma/bırakma ve kilitlenme uyarıları `[SA:DK:SN]` biçiminde yazılır.
- **Kilitlenme tespiti:** Ayrı bir izleyici iş parçacığı; bekleme grafiği, ilerleyebilirlik analizi ve DFS ile döngü arama.
- **Performans raporu:** İşlem sayısı, verim, ortalama bekleme, bloke olma sayısı/süresi ve kilitlenme sıklığı.

## Klasör Yapısı

```
ASJ/
├── Makefile
├── README.md
├── config/                  # experiment1.conf ... experiment5.conf
├── docs/
│   └── Teknik Rapor.pdf
├── src/
│   ├── main.c               # Giriş, iş parçacığı yönetimi, sonuç raporu
│   ├── config.c/.h          # Yapılandırma ayrıştırıcısı
│   ├── buffer.c/.h          # Sınırlı tampon
│   ├── synchronization.c/.h # Kilit sarmalayıcıları
│   ├── logging.c/.h         # İş parçacığı güvenli loglama
│   ├── producer.c/.h        # Üretici ve ortak istatistikler
│   ├── consumer.c/.h        # Tüketici ve işleyici
│   └── deadlock.c/.h        # Kilitlenme tespiti
└── tests/
    └── test_config.c        # Yapılandırma ayrıştırıcısı testi
```

`bin/`, `build/` ve `logs/` klasörleri derleme veya çalıştırma sırasında oluşur.

## Derleme

Gereksinimler: Linux veya WSL, `gcc`, `make`.

```bash
make clean && make
```

Çalıştırılabilir dosya: `bin/isletim_proje`

## Çalıştırma

```bash
make run1     # run1 ... run5; çıktı logs/deneyN_cikti.txt dosyasına da kaydedilir
./bin/isletim_proje config/experiment1.conf   # doğrudan çalıştırma
make test_config                              # yapılandırma dosyalarını doğrular
```

Performans özetini görmek için:

```bash
sed -n '/PERFORMANS SONUCLARI/,$p' logs/deney1_cikti.txt
```

## Yapılandırma Dosyası Biçimi

| Satır | Anlamı |
|---|---|
| `A[6]` | Kapasitesi 6 olan A tamponu |
| `t:60` | Çalışma süresi (saniye) |
| `P1>A` | Üretici P1, A tamponuna yazar |
| `A>C1` | Tüketici C1, A tamponundan okur |
| `A>C1>B` | İşleyici C1, A'dan okuyup B'ye yazar |
| `P1:10` | P1'in işlem aralığı (ms) |
| `deadlock_modu:1` | İsteğe bağlı; yapay kilitlenme (varsayılan 0) |

`//` sonrası yorumdur. En az 3 iş parçacığı tanımlanmalıdır.

## Deneyler

| Deney | Senaryo | Üretici | Tüketici / İşleyici | Tampon |
|---|---|---|---|---|
| 1 | Düşük yük | 2 (10 ms) | 2 tüketici (10 ms) | A[6] |
| 2 | Yüksek yük | 10 (10 ms) | 10 tüketici (10 ms) | A[20] |
| 3 | Kilitlenme | 4 (10 ms) | 4 işleyici, 1 tüketici (10 ms) | A[5], B[5] |
| 4 | Darboğaz | 4 (50 ms) | 10 tüketici (10 ms) | A[5] |
| 5 | Döngüsel bağımlılık | 2 (100 ms) | 2 işleyici A>B, 6 işleyici B>A, 2 tüketici (10 ms) | A[5], B[5] |

Deneyler 60 saniyelik yapılandırılmıştır. Deney 3, kilitlenme tespit edilince erken sonlanır. Sonuçlar `docs/Teknik Rapor.pdf` dosyasındadır.

## Ekip ve Görev Dağılımı

Ekip: Asude Elif Karaağaç (B251210351), Seyida Babayeva (B241210573), Zhala Isayeva (B241210563)

| Üye | Sorumluluk | Dosyalar |
|---|---|---|
|Seyida Babayeva| İş parçacığı ve ana kontrol | `producer.c/.h`, `consumer.c/.h`, `main.c` |
| Asude Elif Karaağaç | Tampon, senkronizasyon, loglama | `buffer.c/.h`, `synchronization.c/.h`, `logging.c/.h` |
| Zhala Isayeva | Yapılandırma, kilitlenme tespiti, derleme | `config.c/.h`, `deadlock.c/.h`, `Makefile` |
