# DURUM.md — Oturum ve Devir Durumu

## Tamamlanan İşler
- GitHub deposu (`47.Grup`) oluşturuldu, token ve e-posta gizlilik ayarları çözüldü.
- `MIMARI.md` ve `.gitignore` commitlendi (`8c4c8be`).
- `Makefile` ve 5 deneyin `.cfg` dosyaları oluşturuldu ve commitlendi (`f5b33d1`).
- `common/utils.h` ve `common/utils.c` modülleri eklendi (`768c6a1`).
- `src/producer.c`, `src/consumer.c` (`4385c3d`), `src/deadlock.c` (`c71a54e`) ve `src/main.c` (`60270a2`) entegrasyonu tamamlandı; proje `make` ile sıfır hata/uyarı ile derleniyor.
- 5 deneyin (her biri 60 sn) tamamı çalıştırıldı ve CSV/log/terminal çıktıları üretildi:
  - `deney1_dusuk_yuk`: verim 192.31 öğe/sn, kilitlenme=0, bloke=0.
  - `deney2_yuksek_yuk`: verim 975.79 öğe/sn, kilitlenme=0, bloke=0.
  - `deney3_kilitlenme`: kilitlenme=1, bloke=9.
  - `deney4_darbogaz`: ortalama bekleme 111.86 ms, kilitlenme=0, bloke=10.
  - `deney5_dongusel_bagimlilik`: kilitlenme=1, bloke=12.

## Mevcut Durum
- Çalışma dizini `~/47.Grup` olup tüm C kaynak kodları, `Makefile` ve 5 deneyin ölçüm sonuçları hazırdır.

## Sıradaki Tek Adım
- `docs/REPORT.pdf` (6–10 sayfa, kaynak kodu içermeyen teknik rapor) belgesinin hazırlanması.

## Açık Eksikler / Hatırlatmalar
- `docs/REPORT.pdf` (6–10 sayfa, kodsuz) hazırlanacak.
- Eğitmenlerin GitHub kullanıcı adları alınıp depoya okuma erişimi verilecek.
- 3 grup üyesinin her birinin en az 1 commit'i bulunacak (ekip commit'leri).
- **Son teslim:** 27.12.2026 23:59 (SABİS zip: `src/` `.c`/`.h` + kodsuz `REPORT.pdf` + terminal çıktısı).
