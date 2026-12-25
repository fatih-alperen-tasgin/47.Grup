# 47.Grup — İşletim Sistemleri Dönem Projesi

C11 ve POSIX `pthread` kullanılarak geliştirilen, `.cfg` dosyalarından yapılandırılabilir çoklu iş parçacıklı **Üretici–Tüketici**, **sınırlı tampon**, **Bekleme Grafiği ile kilitlenme (deadlock) tespiti** ve **`CLOCK_MONOTONIC` tabanlı performans ölçüm/CSV raporlama** sistemidir.

## Dizin Yapısı

```text
47.Grup/
├── Makefile          # Derleme ve deney hedefleri
├── src/              # main.c, producer.c, consumer.c, deadlock.c
├── common/           # utils.h, utils.c (tampon, .cfg ayrıştırıcı, log, CSV, atomikler)
├── configs/          # 5 deney yapılandırma dosyası (.cfg)
├── logs/             # Terminal kanıt çıktıları (.txt) ve üretilen .log/.csv dosyaları
├── docs/             # Teknik rapor (REPORT.pdf, 6–10 sayfa, kodsuz)
├── MIMARI.md         # Mimari tasarım özeti
├── KARARLAR.md       # Teknik kararlar ve gerekçeleri
└── DURUM.md          # Proje ve teslim durumu
```

## Derleme ve Çalıştırma

Linux (GCC + POSIX `pthread`) ortamında:

```bash
make                              # Derle (uretici_tuketici.out)
make DEBUG=1                      # Hata ayıklama sembolleriyle derle
./uretici_tuketici.out configs/deney1_dusuk_yuk.cfg
make deney1                       # Tekil deney (deney1..deney5, her biri 60 sn)
make deneyler                     # 5 deneyin tamamını sırayla çalıştır
make clean                        # Nesne ve çalıştırılabilir dosyaları sil
```

## Deney Sonuçları (60 sn, `main` — `a189f15`)

| Deney | Üretim / Tüketim (öğe/sn) | Kilit Çekişme | Ort. Bekleme (ms) | Toplam Bloke (ms) | Kilitlenme | Bloke İş Parç. |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `deney1_dusuk_yuk` | 191.63 / 191.63 | 567 | 1.1243 | 950.023 | 0 | 0 |
| `deney2_yuksek_yuk` | 972.16 / 972.06 | 5706 | 1.2863 | 8579.699 | 0 | 0 |
| `deney3_kilitlenme` | 0.07 / 0.03 | 9 | 60028.6101 | 540257.491 | 1 | 9 |
| `deney4_darbogaz` | 78.75 / 78.75 | 295 | 111.0493 | 552136.923 | 0 | 10 |
| `deney5_dongusel_bagimlilik` | 0.35 / 0.35 | 11 | 18937.5011 | 719625.041 | 1 | 12 |

Her koşum sonunda `logs/` klasörüne ham olay logu (`.log`), deney özet CSV (`.csv`), tampon detay CSV (`*_tamponlar.csv`) ve birleşik özet CSV (`tum_deneyler_ozet.csv`) yazılır.

## Ekip ve Teslim Durumu

- **1. Üye (Fatih Alperen Taşgın):** Çekirdek C modülleri, `CLOCK_MONOTONIC` senkronizasyon, `metrik_kilidi` / `<stdatomic.h>` iyileştirmeleri ve 5 deney doğrulaması.
- **2. Üye:** CSV grafik üretimi ve deney karşılaştırma analizi.
- **3. Üye:** Rapor (`docs/REPORT.pdf`, 6–10 sayfa, kodsuz), GitHub erişim ve SABİS teslim kontrolü.
