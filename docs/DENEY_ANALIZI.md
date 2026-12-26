# Deney Karşılaştırma Analizi

Her deney 60 saniye çalıştırıldı.

- **Bilgisayar:** MacBook Air, Apple M5 (10 çekirdek), macOS 26.5
- **Veriler:** `logs/tum_deneyler_ozet.csv` ve deney logları
- **Grafikler:** `make grafikler`

Deney 3b, ödevdeki beş deneye ek olarak kilitlenme sıklığını ölçmek için eklendi.

| Deney | Verim (öğe/sn) | Kilit çekişme oranı | Ort. bekleme (ms) | Bloke süre oranı | Kilitlenme |
| :--- | ---: | ---: | ---: | ---: | ---: |
| 1 – Düşük yük | 165,3 | %10,4 | 0,11 | %0,1 | 0 |
| 2 – Yüksek yük | 834,1 | %49,1 | 0,08 | %0,3 | 0 |
| 3 – Kilitlenme | 0,03 | – | 38.593,7 | %100 | 1 |
| 3b – Kurtarmalı (ek) | 94,1 | %43,8 | 42,2 | %80,2 | 183 |
| 4 – Darboğaz | 67,2 | %9,6 | 115,8 | %65,6 | 0 |
| 5 – Döngüsel bağımlılık | 41,8 | %2,0 | 218,1 | %79,1 | 0 |

- **Kilit çekişme oranı:** İlk denemede alınamayan kilitlerin, alınan tüm kilitlere oranı.
- **Bloke süre oranı:** Toplam bloke süresinin, tüm iş parçacıklarının toplam çalışma süresine oranı.

## 1. Verim

![Verim](grafikler/1_verim.png)

Verimi yorumlamak için önce uyku sürelerine bakmak gerekir. İşletim sistemi bir iş parçacığını istenen süreden biraz geç uyandırır. Loglardan ölçülen gerçek üretim aralıkları:

| Deney | Yapılandırma | Ölçülen aralık | Beklenen üretim | Ölçülen üretim |
| :--- | ---: | ---: | ---: | ---: |
| 1 | 10 ms | 12,1 ms | 200 öğe/sn | 165,4 öğe/sn |
| 2 | 10 ms | 12,0 ms | 1000 öğe/sn | 834,4 öğe/sn |
| 4 | 50 ms | 59,5 ms | 80 öğe/sn | 67,2 öğe/sn |
| 5 | 100 ms | 118,4 ms | 20 öğe/sn | 16,9 öğe/sn |

Uzun uykular, programın durdurma isteğine hızlı yanıt vermesi için 20 ms'lik parçalara bölünür. Her parça birkaç milisaniye geciktiği için 50 ve 100 ms'lik aralıklarda gecikme birikir. Dört deneyde de üretim, beklenenin yaklaşık %83–84'inde kaldı.

- **Deney 1 ve 2:** İş parçacığı sayısı 5 katına çıkınca verim de 5 katına çıktı (165 → 834). Bu yükte ortak kilit verimi sınırlamadı.
- **Deney 4:** On tüketici çok daha hızlıdır, ama verimi yavaş taraf, yani dört üretici belirledi. Üretilen 4.037 öğenin tamamı tüketildi.
- **Deney 5:** Üreticiler 1.014 öğe üretti, toplam 2.507 tüketim yapıldı. Bir öğe A ile B arasında dönerek ortalama 2,5 kez tüketildi. A'dan alınan 1.760 öğenin 747'si B'ye geçip A'ya geri döndü, 1.013'ü C9 ve C10 ile sistemden çıktı.

## 2. Bekleme ve bloke süreleri

![Ortalama bekleme](grafikler/2_ortalama_bekleme.png)

![Bloke oranı](grafikler/3_bloke_orani.png)

- **Yük etkisi:** Deney 1'den 2'ye kilit çekişmesi %10,4'ten %49,1'e çıktı. Deney 2'de yaklaşık her iki kilitten biri ilk denemede alınamadı. Yine de ortalama bekleme 0,1 ms civarında kaldı, çünkü kritik bölge kısa ve kilit hızla el değiştiriyor.
- **Deney 4 ve 5:** Bekleme kilitten değil, boş tampondan kaynaklanıyor. Deney 4'te 552 saniyelik toplam blokenin yalnızca 0,03 saniyesi kilit beklemesi. On tüketici zamanlarının yaklaşık %92'sini öğe bekleyerek geçirdi; tüketici sayısını artırmak verimi artırmaz.
- **Deney 3:** Dokuz iş parçacığının tamamı neredeyse 60 saniyenin tümünde bloke kaldı. Ortalama beklemenin 60 saniyenin altında çıkması, kilitlenmeden önceki birkaç kısa beklemenin de ortalamaya girmesindendir.

## 3. Kilitlenme

![İlerleme](grafikler/4_ilerleme.png)

![Kilitlenme sıklığı](grafikler/5_kilitlenme_sikligi.png)

- **Deney 3:** C1–C3 kilitleri önce A sonra B, C4–C5 önce B sonra A sırasıyla ister. Sistem yaklaşık 14 ms içinde kilitlendi. İzleyici bunu 0,24. saniyede buldu: C2, A'yı tutup B'yi bekliyordu; C4, B'yi tutup A'yı bekliyordu. Kilitlenme kalıcı olduğu için sayı 1'dir.
- **Deney 3b:** Her tespitte bir kurban kilidini bırakır ve sistem devam eder. 60 saniyede 183 kilitlenme tespit edildi ve 5.650 öğe tüketildi; Deney 3'te bu sayı 2'ydi. Bedeli yüksek: zamanın %80'i yine blokede geçti. İzleyici 60 saniyede 254 tarama yaptı; ölçülebilecek en yüksek kilitlenme sayısı da budur. Kilitlenmeyi önlemek (herkesin kilitleri aynı sırada alması), tespit edip çözmekten daha verimlidir.
- **Deney 5:** A ile B arasında döngüsel bağımlılık var ama kilitlenme oluşmadı. Hiçbir iş parçacığı bir kilidi tutarken diğerini istemiyor; C9 ve C10 da A'yı sürekli boşaltıyor. Döngüsel bağımlılık tek başına kilitlenme için yeterli değildir.

## 4. CPU kullanımı

![CPU kullanımı](grafikler/6_cpu_kullanimi.png)

Hesaplama uyku ile temsil edildiği için kullanım düşüktür. En yüksek değer Deney 2'de (%6,6) görüldü; en çok kilit işlemi ve log kaydı orada yapıldı.

## 5. Deney doğrulaması sırasında düzeltilenler

- **Deney 5'in kilitlenmesi:** İlk sürümde zincir tüketiciler kaynak kilidini her deneyde işlem boyunca tutuyordu. Deney 5 bu yüzden ilk saniyede kilitleniyordu. Kilit artık yalnızca Deney 3 ve 3b'de tutuluyor.
- **Bekleme süresi ölçümü:** İlk sürümde meşgul kilit 1–10 ms aralıklarla yeniden deneniyordu ve bu, kısa beklemeleri olduğundan uzun gösteriyordu. Kilitlenme beklenmeyen deneylerde kilit artık doğrudan bekleniyor.

## Sınırlılıklar

- Her deney bir kez çalıştırıldı; sayılar bilgisayara ve koşuma göre biraz değişir.
- Olayların tamamı dosyaya loglandığı için log yazma süresi de ölçümlere dahildir.
- Uyku gecikmeleri nedeniyle gerçek aralıklar yapılandırılanlardan yaklaşık %20 uzundur.
