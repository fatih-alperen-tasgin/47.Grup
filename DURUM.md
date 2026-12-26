# DURUM.md — Oturum ve Devir Durumu

## Tamamlanan İşler
- GitHub deposu (`47.Grup`) oluşturuldu, token ve e-posta gizlilik ayarları çözüldü.
- `MIMARI.md` ve `.gitignore` commitlendi (`8c4c8be`).
- `Makefile` ve 5 deneyin `.cfg` dosyaları oluşturuldu ve commitlendi (`f5b33d1`).
- `common/utils.h` ve `common/utils.c` modülleri eklendi (`768c6a1`).
- `src/producer.c`, `src/consumer.c` (`4385c3d`), `src/deadlock.c` (`c71a54e`) ve `src/main.c` (`60270a2`) entegrasyonu tamamlandı; proje `make` ile sıfır hata/uyarı ile derleniyor.
- 5 deneyin (her biri 60 sn) tamamı çalıştırıldı ve CSV/log/terminal çıktıları üretildi:
  - `deney1_dusuk_yuk`: verim 191.63 öğe/sn, kilitlenme=0, bloke=0.
  - `deney2_yuksek_yuk`: verim 972.16 öğe/sn, kilitlenme=0, bloke=0.
  - `deney3_kilitlenme`: kilitlenme=1, bloke=9, ort. bekleme=60028.61 ms, toplam bloke=540257.49 ms.
  - `deney4_darbogaz`: ortalama bekleme 111.05 ms, kilitlenme=0, bloke=10.
  - `deney5_dongusel_bagimlilik`: kilitlenme=1, bloke=12, toplam bloke=719625.04 ms.
- İyileştirme turu (`main` - `a189f15`): `metrik_kilidi` yaprak kilidiyle kilitlenme bekleme metrikleri düzeltildi, C11 `<stdatomic.h>` atomik erişimlere geçildi, ortak yardımcılar tekilleştirildi, `KARARLAR.md` güncellendi ve Linux `-Wall -Wextra -std=c11` ile 0 hata/uyarı + 5 deney doğrulaması tamamlandı.
- Saf C11 (`<assert.h>`) birim test altyapısı (`tests/unit_tests.c`) ve `Makefile` `test` hedefi eklendi (`a427f45`); Linux'ta `make clean && make test` 0 hata/uyarıyla geçti (`.cfg` ayrıştırıcı, dairesel tampon/metrikler, Bekleme Grafiği DFS).

## Mevcut Durum
- `main` dalı günceldir (`a427f45`). Hem `make` (5 deney, 60 sn) hem de `make test` (saf C11 birim testleri) Linux ortamında `-Wall -Wextra -std=c11` ile 0 hata/uyarıyla doğrulanmıştır; proje 2. ve 3. üye çalışmalarına hazırdır.


## Açık Eksikler / Hatırlatmalar
- `docs/REPORT.pdf` (6–10 sayfa, kodsuz) hazırlanacak.
- Eğitmenlerin GitHub kullanıcı adları alınıp depoya okuma erişimi verilecek.
- 3 grup üyesinin her birinin en az 1 commit'i bulunacak (ekip commit'leri).
- **Son teslim:** 27.12.2026 23:59 (SABİS zip: `src/` `.c`/`.h` + kodsuz `REPORT.pdf` + terminal çıktısı).

## Ekip Is Bolumu (3 Kisi)
- **1. Uye (Fatih Alperen Tasgin):** Cekirdek altyapi ve senkronizasyon (`common/utils.h`, `common/utils.c`, `src/producer.c`, `src/consumer.c`, `src/deadlock.c`, `src/main.c`), temel 5 deneyin (60 sn) alinmasi.
- **2. Uye:** Deney dogrulama, grafikler (`logs/tum_deneyler_ozet.csv` ve `*_tamponlar.csv` bazli verim, bekleme, cekisme/bloke) ve karsilastirma notlari (`docs/`).
- **3. Uye:** Kod icermeyen `docs/REPORT.pdf` (6-10 sayfa), `README.md`/kullanim ozeti, egitmen GitHub erisim kontrolu ve SABIS zip paketi dogrulamasi.

## 1. Uye Ilerleme Kaydi
- **Tamamlananlar:** `common/utils.*`, `src/producer.c`, `src/consumer.c`, `src/deadlock.c` (`c71a54e`), `src/main.c` entegrasyonu, `metrik_kilidi` / `<stdatomic.h>` / yardımcı tekilleştirme iyileştirmeleri (`a189f15`), saf C11 birim testleri (`tests/unit_tests.c` + `make test`, `a427f45`), derleme (`-Wall -Wextra -std=c11`, `CLOCK_MONOTONIC`, 0 hata/uyarı) ve 5 `.cfg` deneyinin güncel 60 sn'lik koşumları (`deney1`: 191.63 öğe/sn, `deney2`: 972.16 öğe/sn, `deney3`: kilitlenme=1/bloke=9/bloke_ms=540257.49, `deney4`: ort. bekleme 111.05 ms/bloke=10, `deney5`: kilitlenme=1/bloke=12/bloke_ms=719625.04).
- **Yapılacaklar:** 2. üyenin analiz/grafikleri ve 3. üyenin kodsuz `docs/REPORT.pdf` (6–10 sayfa) raporunu kendi `noreply` kimlikleriyle commit etmesi; eğitmen GitHub erişimi ve son teslim öncesi depo temizliği ile SABİS paketinin 27.12.2026 23:59 öncesi tamamlanması.
