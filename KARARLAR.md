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
- **3 Kişilik Sorumluluk ve Commit Ayrımı:** Kod ve deney çıktıları 1. üyede, analiz/grafikler 2. üyede, kodsuz `docs/REPORT.pdf` ve teslim paketi kontrolü 3. üyede olacak; her üye kendi `noreply` adresiyle commit atacak.
  - **Gerekçe:** Görev dağılımını netleştirmek ve her üyenin depoda izlenebilir katkısını sağlamak.
- **Yaprak Metrik Kilidi (`metrik_kilidi`) ve Kilitlenme Bekleme Kaydı:** `Tampon` yapısına ayrı bir yaprak kilit (`metrik_kilidi`) eklendi; `SONUC_DURDURULDU` çıkışında da kilit bekleme ve çekişme metrikleri kaydedilip `toplam_bloke_suresi_ms` hesabına dahil edildi.
  - **Gerekçe:** Deney 3 gibi kilitlenme senaryolarında tampon kilidi alınamadan çıkılsa dahi bloke kalma ve çekişme metriklerinin sıfır raporlanmasını önlemek.
- **C11 Atomik Erişimler (`<stdatomic.h>`):** `g_durdur_bayragi`, `sahip_is_parcacigi` ve `kilit_alma_sayisi` atomik tiplere geçirildi.
  - **Gerekçe:** `deadlock.c` ve işçi iş parçacıkları arasındaki kilitsiz okuma (veri yarışı) riskini ortadan kaldırmak ve bellek görünürlüğünü garanti etmek.
- **Zincir Tüketicide Kilit Tutma Yalnızca `zit_kilit:1` Modunda (2. üye, deney doğrulama):** `A>C>B` zincir tüketicileri kaynak kilidini yalnızca bu modda elde tutar ve 1–10 ms artan aralıkla `trylock` dener. Normal modda kaynak kilidi öğe alınınca bırakılır ve kilit `pthread_mutex_lock` ile beklenir.
  - **Gerekçe:** Kilit her deneyde tutulduğunda Deney 5 de ilk saniyede kilitleniyor (0,35 öğe/sn) ve döngüsel bağımlılık ölçülemiyordu. `trylock` aralığı da Deney 1–2'nin bekleme süresini yapay olarak ~1 ms'ye çıkarıyordu. Deney 3'te zıt kilit sırası kilitlenmesini üretmek ve `t` süresi dolduğunda kilitli iş parçacıklarının takılmadan temiz çıkış yapmasını sağlamak (raporda deneysel gerekçe olarak belirtilecektir).
- **Bekleme Grafiğinin İndirgenmesi:** Grafik artık boş yer ve öğe bekleyenleri de içerir. İlerleyebilen iş parçacıkları ve onların açabileceği beklemeler elenir; döngü yalnızca kalanlarda aranır.
  - **Gerekçe:** Tamponlar dolduğu için oluşan (kilitsiz) kilitlenmeyi yakalamak, Deney 5 gibi çıkışı olan döngülerde yanlış alarm vermemek.
- **Kilitlenmeden Kurtarma (`kurtarma:1`, Deney 3b):** İzleyici döngüden en az kurban edilmiş iş parçacığını seçer, o da kaynak kilidini bırakır.
  - **Gerekçe:** Deney 3 ilk kilitlenmede durduğu için sıklık hep 1 çıkıyordu; sıklık metriğini anlamlı ölçmek.
- **Log Kayıtlarının Kilit Eldeyken Yazılması:** Üretim, tüketim ve kilit bırakma kayıtları kilit bırakılmadan önce yazılır.
  - **Gerekçe:** Log sırası gerçek olay sırasıyla aynı olsun ve karşılıklı dışlama loglardan doğrulanabilsin.
- **macOS Uyumu ve `src/common/`:** macOS'ta bulunmayan `pthread_condattr_setclock` yerine orada `CLOCK_REALTIME` kullanılır. `common/` dizini ödevdeki teslim yapısına uygun olarak `src/` altına taşındı.
- **Saf C11 Birim Test Altyapısı (`tests/unit_tests.c` ve `make test`):** Harici test çerçevesi kurmadan `<assert.h>` ile `.cfg` ayrıştırıcı, sınırlı tampon/metrikler ve Bekleme Grafiği (`bekleme_grafigi_tara`) birim testleri ayrı `tests/` dizinine eklendi.
  - **Gerekçe:** 60 saniyelik deneylere ek olarak sınır/hatalı girdileri 1 saniyenin altında otomatik doğrulamak ve `src/` teslim dizin yapısını bozmamak.

## 3. Vazgeçilen / Değiştirilenler

- **`volatile int` Durdurma Bayrağı ve `trylock` Tabanlı Kilitsiz Sayaç Okumaları:** C11 `atomic_int` / `atomic_ulong` erişimleriyle değiştirildi.
  - **Gerekçe:** Çoklu iş parçacığında veri yarışı riskini gidermek ve izleyicinin ana tampon kilidine gereksiz çekişme eklemesini önlemek.
- **Kullanılmayan Tampon Sarmalayıcıları ve Tekrarlı Yardımcılar:** `common/utils.c` içindeki çağrılmayan `tampon_kilitle`, `tampon_ekle`, `tampon_cikar` fonksiyonları kaldırıldı; `producer.c`, `consumer.c` ve `deadlock.c` içindeki tekrarlı yardımcılar `common/utils.c` altında tekilleştirildi.
  - **Gerekçe:** Ölü kodu temizlemek ve ortak yardımcıların bakım tutarlılığını sağlamak.

