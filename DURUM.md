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
- İyileştirme turu (`iyilestirme` dalı): `metrik_kilidi` yaprak kilidiyle kilitlenme bekleme metrikleri düzeltildi (`a64e061`), C11 `<stdatomic.h>` atomik erişimlere geçildi ve ortak yardımcılar tekilleştirildi (`ace716c`), `KARARLAR.md` güncellendi ve Linux `-Wall -Wextra -std=c11` ile 0 hata/uyarı + 5 deney doğrulaması tamamlandı.

## Mevcut Durum
- Çalışma dizini `~/47.Grup` olup tüm C kaynak kodları, `Makefile` ve 5 deneyin ölçüm sonuçları hazırdır.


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
- **Tamamlananlar:** `common/utils.*`, `src/producer.c`, `src/consumer.c`, `src/deadlock.c` (`c71a54e`), `src/main.c` entegrasyonu, `metrik_kilidi` ve `<stdatomic.h>` iyileştirmeleri (`a64e061`, `ace716c`) ve derleme (`-Wall -Wextra -std=c11`, `CLOCK_MONOTONIC`, 0 hata/uyarı); 5 `.cfg` deneyinin güncel 60 sn'lik kosumlari ve `logs/` CSV/log/txt ciktilari (`deney1`: 191.63 oge/sn, `deney2`: 972.16 oge/sn, `deney3`: kilitlenme=1/bloke=9/bloke_ms=540257.49, `deney4`: ort. bekleme 111.05 ms/bloke=10, `deney5`: kilitlenme=1/bloke=12/bloke_ms=719625.04).
- **Yapilacaklar:** `src/main.c` ve bu `.md` guncellemelerinin commit/push edilmesi; 2. ve 3. uyenin kendi `noreply` kimlikleriyle commit atmasi; `docs/REPORT.pdf` ve SABIS paketinin 27.12.2026 23:59 oncesi tamamlanmasi.
