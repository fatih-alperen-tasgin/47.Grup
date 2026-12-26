# 47.Grup — İşletim Sistemleri Dönem Projesi

C11 ve POSIX `pthread` kullanılarak geliştirilen, `.cfg` dosyalarından yapılandırılabilir çoklu iş parçacıklı **Üretici–Tüketici**, **sınırlı tampon**, **Bekleme Grafiği ile kilitlenme (deadlock) tespiti** ve **`CLOCK_MONOTONIC` tabanlı performans ölçüm/CSV raporlama** sistemidir.

## Dizin Yapısı

```text
47.Grup/
├── Makefile          # Derleme ve deney hedefleri
├── src/              # main.c, producer.c, consumer.c, deadlock.c
│   └── common/       # utils.h, utils.c (tampon, .cfg ayrıştırıcı, log, CSV, atomikler)
├── configs/          # 5 deney + 1 ek deney yapılandırma dosyası (.cfg)
├── araclar/          # grafik_ciz.py (CSV çıktılarından grafik üretir)
├── logs/             # Terminal kanıt çıktıları (.txt) ve üretilen .log/.csv dosyaları
├── docs/             # DENEY_ANALIZI.md, grafikler/ ve teknik rapor (REPORT.pdf, 6–10 sayfa, kodsuz)
├── MIMARI.md         # Mimari tasarım özeti
├── KARARLAR.md       # Teknik kararlar ve gerekçeleri
└── DURUM.md          # Proje ve teslim durumu
```

## Derleme ve Çalıştırma

Linux (GCC) ve macOS (Xcode komut satırı araçları) için:

```bash
make                              # Derle (uretici_tuketici.out)
make DEBUG=1                      # Hata ayıklama sembolleriyle derle
./uretici_tuketici.out configs/deney1_dusuk_yuk.cfg
make deney1                       # Tekil deney (deney1..deney5, her biri 60 sn)
make deneyler                     # 5 deneyin tamamını sırayla çalıştır
make deney3b                      # Ek deney: kilitlenmeden kurtarma
make grafikler                    # Grafikleri üret (Python 3 + matplotlib)
make test                         # Birim testleri
make clean                        # Nesne ve çalıştırılabilir dosyaları sil
```

### İsteğe Bağlı Yapılandırma Anahtarları

Ödevdeki örnek biçime ek olarak iki anahtar desteklenir. Yazılmazlarsa kapalıdırlar.

- `zit_kilit:1` — Zincir tüketici (`A>C1>B`), kaynak tamponun kilidini tutarken hedefin kilidini ister. Deney 3'te kilitlenmeyi yapay olarak oluşturur.
- `kurtarma:1` — Kilitlenme tespit edilince izleyici bir kurban seçer. Kurban tuttuğu kilidi bırakır, elindeki öğeyi kaybetmez.

## Deney Sonuçları (60 sn, MacBook Air, Apple M5, 10 çekirdek, macOS 26.5)

| Deney | Tüketim (öğe/sn) | Kilit Çekişme | Ort. Bekleme (ms) | Toplam Bloke (ms) | Kilitlenme | CPU (%) |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| `deney1_dusuk_yuk` | 165,31 | 2071 | 0,115 | 262,4 | 0 | 1,09 |
| `deney2_yuksek_yuk` | 834,11 | 49205 | 0,079 | 4000,0 | 0 | 6,56 |
| `deney3_kilitlenme` | 0,03 | 12 | 38593,7 | 540311,7 | 1 | 0,96 |
| `deney3b_kurtarma` (ek) | 94,12 | 4954 | 42,2 | 433095,4 | 183 | 1,52 |
| `deney4_darbogaz` | 67,20 | 773 | 115,8 | 552085,2 | 0 | 1,05 |
| `deney5_dongusel_bagimlilik` | 41,76 | 101 | 218,1 | 570146,6 | 0 | 0,77 |

Grafikler ve yorumlar: [docs/DENEY_ANALIZI.md](docs/DENEY_ANALIZI.md)

Her koşum sonunda `logs/` klasörüne ham olay logu (`.log`), deney özet CSV (`.csv`), tampon detay CSV (`*_tamponlar.csv`) ve birleşik özet CSV (`tum_deneyler_ozet.csv`) yazılır.

## Ekip ve Teslim Durumu

- **1. Üye (Fatih Alperen Taşgın):** Çekirdek C modülleri, `CLOCK_MONOTONIC` senkronizasyon, `metrik_kilidi` / `<stdatomic.h>` iyileştirmeleri ve 5 deney doğrulaması.
- **2. Üye:** Deney doğrulama ve bulunan sorunların düzeltilmesi, CSV grafik üretimi ve deney karşılaştırma analizi (`docs/DENEY_ANALIZI.md`).
- **3. Üye:** Rapor (`docs/REPORT.pdf`, 6–10 sayfa, kodsuz), GitHub erişim ve SABİS teslim kontrolü.
