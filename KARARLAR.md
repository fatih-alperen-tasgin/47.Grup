# KARARLAR.md — Karar ve Gerekçe Takibi

Bu belge, `47.Grup` projesinde alınan mimari, teknik ve süreç kararlarını gerekçeleriyle birlikte kayıt altına alır.

## 1. Temel Tercihler

- **Senkronizasyon Mekanizması:** `pthread_mutex_t` ve `pthread_cond_t` kullanılacak.
  - **Gerekçe:** POSIX standardında güvenli bekleme ve karşılıklı dışlama sağlamak.
- **Depo Adı:** Depo adı ödev yönergesine uygun olarak `47.Grup` olarak güncellendi.
  - **Gerekçe:** SABİS ve teslim kurallarına uyum.
- **Git E-posta Gizliliği:** Commit işlemlerinde GitHub `noreply` e-posta adresi kullanılıyor.
  - **Gerekçe:** GH007 hatasını aşmak ve kişisel e-postayı korumak.

## 2. Eklenen Özellikler

- **Dinamik Tampon Listesi ve `.cfg` Ayrıştırıcı Sözleşmesi:** Konfigürasyon dosyaları üzerinden parametre okuyan esnek yapı tasarlandı.
  - **Gerekçe:** 5 farklı deneyin tek ikili dosyayla esnek çalıştırılması.
- **`MIMARI.md` Dosyasının Depoda Tutulması:** Mimari tasarım dokümanı doğrudan Git deposunda yer alacak.
  - **Gerekçe:** Ekip üyelerinin ve eğitmenlerin mimariyi doğrudan görebilmesi.
- **Log ve Terminal Çıktısı Saklama Politikası:** `logs/*.log` ve `logs/*.csv` dosyaları `.gitignore` ile yok sayıldı; `logs/*.txt` terminal çıktıları boyutları küçük (~1–2 KB) olduğu için kanıt amaçlı korunabilir.
  - **Gerekçe:** Büyük (~45 MB) ham log dosyalarının Git deposunu şişirmesini önlerken özet terminal çıktılarının kanıt ve teslim için erişilebilir kalmasını sağlamak.
- **3 Kisilik Sorumluluk ve Commit Ayrimi:** Kod ve deney ciktilari 1. uyede, analiz/grafikler 2. uyede, kodsuz `docs/REPORT.pdf` ve teslim paketi kontrolu 3. uyede olacak; her uye kendi `noreply` adresiyle commit atacak.
- **Log Saklama Siniri:** Buyuk `.log` ve `.csv` dosyalari `.gitignore` ile disarida tutulur; kucuk `logs/deney*.txt` terminal ciktilari kanit olarak korunabilir.

## 3. Vazgeçilen / Değiştirilenler

- **Eski Depo Adları:** `os_proje` ve `Isletim_Sistemleri_2026_Donem_Projesi` depo adları terk edildi.
  - **Gerekçe:** Grup adı zorunluluğu.
