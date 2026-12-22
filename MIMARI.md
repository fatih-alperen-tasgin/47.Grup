# Proje Mimarisi — 2026-2027 Güz İşletim Sistemleri Projesi

## 1. Hedef ve Kapsam
C dili ve POSIX `pthread` kullanarak yapılandırılabilir, çoklu iş parçacıklı bir **Üretici–Tüketici (Producer–Consumer)** sistemi, **sınırlı tampon (bounded buffer)** yönetimi, **kilitlenme (deadlock) tespiti** ve 60 saniyelik 5 deney için **performans ölçüm/loglama** altyapısı geliştirmek.

## 2. Dizin Düzeni (Teslim Yapısı)
```text
ogrenci_no/
├── Makefile
├── README.md
├── MIMARI.md
├── configs/                 # 5 deney + test yapılandırma dosyaları (.cfg)
├── src/
│   ├── main.c               # Giriş noktası, başlatma, zamanlayıcı ve temiz kapanış
│   ├── producer.c           # Üretici iş parçacığı mantığı
│   ├── consumer.c           # Tüketici (ve ara dönüştürücü B>C3>A) mantığı
│   └── deadlock.c           # Bekleme Grafiği ve döngüsel bekleme tespit modülü
├── common/
│   ├── utils.h              # Ortak veri yapıları, makrolar ve fonksiyon imzaları
│   └── utils.c              # Yapılandırma ayrıştırıcı, dinamik tampon, loglama ve metrikler
├── logs/                    # Deney çıktıları (metin ve CSV)
└── docs/
    └── REPORT.pdf           # 6-10 sayfa, kod içermeyen teknik rapor
```

## 3. Kesinleşen Mimari Kararlar
- **Senkronizasyon:** `pthread_mutex_t` ve `pthread_cond_t` kullanılır.
- **Tampon Esnekliği:** Yapılandırma dosyasındaki `A[22]`, `B[12]` gibi tanımları dinamik olarak okuyan genel tampon listesi kullanılır.
- **Kilitlenme Davranışı:** İzleme (monitor) iş parçacığı döngüsel beklemeyi tespit ettiğinde loglar, kilitlenme sayacını artırır ve `t` süresi dolduğunda güvenli çıkış yapar.
- **Çıktı ve Ölçüm:** Üretim, tüketim, kilit alma/bırakma ve kilitlenme olayları loglanır; deney sonunda `logs/` klasörüne verim (throughput), ortalama bekleme, bloke olma süresi ve kilitlenme sıklığını içeren CSV çıktısı yazılır.

## 4. Yapılandırma Dosyası Sözleşmesi (`.cfg`)
Örnek format:
```text
A[22]
B[12]
t:20
P1>A
P2>A
P3>B
A>C1
B>C2
B>C3>A
P1:2
P2:3
P3:2
C1:2
C2:3
```
- Yorum satırları (`//` veya `#`) ve boş satırlar yok sayılır.
- Tampon boyutu, çalışma süresi (`t`, deneylerde `60`), üretici/tüketici bağlantıları ve aralıkları (ms) ayrıştırılıp doğrulanır.
- En az 3 iş parçacığı tanımı zorunludur.

## 5. Modüller ve Veri Akışı
- **`common/utils.h` & `common/utils.c`:** Dinamik tampon dizisi (`ad`, `kapasite`, `dairesel dizi`, `sayac`, `mutex`, `cond`), `.cfg` ayrıştırıcı, thread-safe loglama, zaman ölçümü ve CSV metrik yazıcı.
- **`src/producer.c`:** Belirlenen aralıkla (`ms`) tamsayı üretip hedef tampona ekler; tampon doluysa koşul değişkeniyle bekler.
- **`src/consumer.c`:** Kaynak tampondan öğe alır, işlem süresini bekler; zincir tanımı varsa (ör. `B>C3>A`) çıktıyı hedef tampona aktarır.
- **`src/deadlock.c`:** Aktif kilit/bekleme kayıtlarından Bekleme Grafiği (Wait-for Graph) kurar, döngüsel bekleme (DFS), bloke olmuş iş parçacıkları ve kaynak çekişmesini tarar.
- **`src/main.c`:** Konfigürasyonu yükler, iş parçacıklarını ve izleyiciyi başlatır, `t` süresi dolduğunda durdurma bayrağıyla temiz kapanış yapar, özet ve CSV üretir.

## 6. Deney Matrisi (Her biri 60 saniye)
| Deney | Üreticiler | Tüketiciler | Tamponlar | Özel Not |
| :--- | :--- | :--- | :--- | :--- |
| Deney 1 (Düşük yük) | 2 (10 ms) | 2 (10 ms) | A[6] | Temel doğrulama |
| Deney 2 (Yüksek yük) | 10 (10 ms) | 10 (10 ms) | A[20] | Çekişme ve verim |
| Deney 3 (Kilitlenme) | 4 (10 ms) | 5 (10 ms) | A[5], B[5] | Zıt kilit sırası ile yapay deadlock |
| Deney 4 (Darboğaz) | 4 (50 ms) | 10 (10 ms) | A[5] | Tüketici ağırlıklı bekleme |
| Deney 5 (Döngüsel bağımlılık) | 2 (100 ms) | 10 (10 ms) | A[5], B[5] | 2 tüketici A->B, 6 tüketici B->A |

## 7. Antigravity İçin Modül Sırası
1. `Makefile` ve `configs/` (5 deneyin `.cfg` dosyaları)
2. `common/utils.h` ve `common/utils.c` (veri yapıları, ayrıştırıcı, tampon, loglama)
3. `src/producer.c` ve `src/consumer.c` (iş parçacığı döngüleri)
4. `src/deadlock.c` (Bekleme Grafiği / döngüsel bekleme kontrolü)
5. `src/main.c` (tüm modüllerin bağlanması, `t` süresi ve metrik özeti)

## 8. Kritik Kısıtlar ve Teslim Kuralları
- Saf C (`gcc -Wall -Wextra -pthread`), kök dizinde `make` ile hatasız derlenmeli.
- Tüm dosya ve fonksiyonlarda açıklayıcı **Türkçe yorum satırları** ve ASCII Türkçe isimlendirme kullanılmalı.
- `REPORT.pdf` 6–10 sayfa olmalı ve **hiçbir kaynak kodu içermemeli**.
- GitHub deposunda grup adı kullanılmalı, eğitmenlere okuma yetkisi verilmeli ve tüm grup üyelerinin en az 1 commit'i bulunmalı.
- SABİS zip dosyası `src/` altındaki `.c`/`.h` dosyalarını, `REPORT.pdf` dosyasını ve çalışan uygulamanın terminal çıktısını içermeli.