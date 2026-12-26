# DURUM.md — Oturum ve Devir Durumu

## Tamamlanan İşler
- GitHub deposu (`47.Grup`) oluşturuldu, token ve e-posta gizlilik ayarları çözüldü.
- `MIMARI.md` ve `.gitignore` commitlendi (`8c4c8be`).
- `Makefile` ve 5 deneyin `.cfg` dosyaları oluşturuldu ve commitlendi (`f5b33d1`).
- `common/utils.h` ve `common/utils.c` modülleri eklendi (`768c6a1`).
- `src/producer.c`, `src/consumer.c` (`4385c3d`), `src/deadlock.c` (`c71a54e`) ve `src/main.c` (`60270a2`) entegrasyonu tamamlandı; proje `make` ile sıfır hata/uyarı ile derleniyor.
- 5 deney ve ek Deney 3b, 2. üyenin bilgisayarında (MacBook Air M5, macOS 26.5) 60 sn çalıştırıldı; güncel sonuçlar `README.md` ve `docs/DENEY_ANALIZI.md` içindedir.
- İyileştirme turu (`main` - `a189f15`): `metrik_kilidi` yaprak kilidiyle kilitlenme bekleme metrikleri düzeltildi, C11 `<stdatomic.h>` atomik erişimlere geçildi, ortak yardımcılar tekilleştirildi, `KARARLAR.md` güncellendi ve Linux `-Wall -Wextra -std=c11` ile 0 hata/uyarı + 5 deney doğrulaması tamamlandı.
- Saf C11 (`<assert.h>`) birim test altyapısı (`tests/unit_tests.c`) ve `Makefile` `test` hedefi eklendi (`a427f45`); Linux'ta `make clean && make test` 0 hata/uyarıyla geçti (`.cfg` ayrıştırıcı, dairesel tampon/metrikler, Bekleme Grafiği DFS).

## 2. Üye Çalışması
- Deneyler doğrulandı; bulunan sorunlar düzeltildi (Deney 5'in yapay kilitlenmesi, log sırası, macOS derlemesi, `src/common/` dizini). Gerekçeler `KARARLAR.md` içindedir.
- Kilitlenmeden kurtarma ve Deney 3b eklendi, tespit modülü tampon döngülerini de kapsayacak biçimde genişletildi.
- Grafikler (`docs/grafikler/`) ve karşılaştırma analizi (`docs/DENEY_ANALIZI.md`) tamamlandı.

## Açık Eksikler / Hatırlatmalar
- `docs/REPORT.pdf` (6–10 sayfa, kodsuz) hazırlanacak.
- Eğitmenlerin GitHub kullanıcı adları alınıp depoya okuma erişimi verilecek.
- 3 grup üyesinin her birinin en az 1 commit'i bulunacak (ekip commit'leri).
- **Son teslim:** 27.12.2026 23:59 (SABİS zip: `src/` `.c`/`.h` + kodsuz `REPORT.pdf` + terminal çıktısı).

## Ekip Is Bolumu (3 Kisi)
- **1. Uye (Fatih Alperen Tasgin):** Cekirdek altyapi ve senkronizasyon (`src/common/utils.h`, `src/common/utils.c`, `src/producer.c`, `src/consumer.c`, `src/deadlock.c`, `src/main.c`), temel 5 deneyin (60 sn) alinmasi.
- **2. Uye:** Deney dogrulama, grafikler (`logs/tum_deneyler_ozet.csv` ve `*_tamponlar.csv` bazli verim, bekleme, cekisme/bloke) ve karsilastirma notlari (`docs/`).
- **3. Uye:** Kod icermeyen `docs/REPORT.pdf` (6-10 sayfa), `README.md`/kullanim ozeti, egitmen GitHub erisim kontrolu ve SABIS zip paketi dogrulamasi.
