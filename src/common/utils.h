/* ============================================================================
 * src/common/utils.h
 * Ortak veri yapilari, makrolar ve fonksiyon imzalari
 *
 * 2026-2027 Guz Isletim Sistemleri Donem Projesi - 47.Grup
 * ============================================================================ */

#ifndef UTILS_H
#define UTILS_H

#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <time.h>

/* ============================================================================
 * Sabitler ve Sinir Degerleri
 * ============================================================================ */

#define AD_UZUNLUK              32
#define DENEY_AD_UZUNLUK        64
#define YOL_UZUNLUK             256
#define SATIR_UZUNLUK           512
#define MESAJ_UZUNLUK           512

#define MIN_IS_PARCACIGI        3
#define VARSAYILAN_ARALIK_MS    10
#define MAKS_TAMPON_KAPASITE    1000000
#define KOSUL_BEKLEME_ADIM_MS   50L

/* Fonksiyon donus kodlari */
#define SONUC_BASARILI          0
#define SONUC_HATA             -1
#define SONUC_DURDURULDU        1
#define SONUC_DOLU              2
#define SONUC_BOS               3

/* Is parcacigi bloke turleri (0: bloke degil) */
#define BLOKE_YOK               0
#define BLOKE_KILIT             1       /* Mutex bekliyor */
#define BLOKE_DOLU              2       /* Dolu tamponda bos yer bekliyor */
#define BLOKE_BOS               3       /* Bos tamponda oge bekliyor */

/*
 * Kosul degiskeni zaman asimlarinda kullanilan saat.
 * macOS pthread_condattr_setclock saglamadigi icin kosul degiskenleri orada
 * varsayilan CLOCK_REALTIME ile calisir; diger sistemlerde CLOCK_MONOTONIC.
 */
#ifdef __APPLE__
#define KOSUL_SAATI             CLOCK_REALTIME
#else
#define KOSUL_SAATI             CLOCK_MONOTONIC
#endif

/* ============================================================================
 * Dinamik Sinirli Tampon Yapilari
 * ============================================================================ */

/* Paylasilan sinirli dairesel tampon ve senkronizasyon/metrik alanlari */
typedef struct {
    char ad[AD_UZUNLUK];                  /* Tampon adi (orn. "A", "B") */
    int kapasite;                         /* En fazla oge kapasitesi */
    int *veriler;                         /* Dairesel dizi (dinamik) */
    int sayac;                            /* Anlik oge sayisi */
    int yazma_indis;                      /* Sonraki yazma indisi */
    int okuma_indis;                      /* Sonraki okuma indisi */

    pthread_mutex_t kilit;                /* Karsilikli dislama kilidi */
    pthread_mutex_t metrik_kilidi;        /* Kilit cekisme/bekleme metriklerini kilitlenmeden bagimsiz korur */
    pthread_cond_t dolu_degil;            /* Tamponda bos yer oldugunu bildirir */
    pthread_cond_t bos_degil;             /* Tamponda oge oldugunu bildirir */

    /* Kilit ve bekleme metrikleri (kilit altinda guncellenir) */
    unsigned long toplam_uretilen;        /* Tampona eklenen toplam oge */
    unsigned long toplam_tuketilen;       /* Tampondan cekilen toplam oge */
    atomic_ulong kilit_alma_sayisi;       /* Toplam kilit edinim sayisi */
    unsigned long kilit_cekisme_sayisi;   /* Aninda alinamayan kilit sayisi */
    unsigned long uretici_bekleme_sayisi; /* Dolu tampon nedeniyle bekleme sayisi */
    unsigned long tuketici_bekleme_sayisi;/* Bos tampon nedeniyle bekleme sayisi */
    double toplam_kilit_bekleme_ms;       /* Kilit beklerken gecen sure (ms) */
    double toplam_kosul_bekleme_ms;       /* Kosul degiskeninde bloke sure (ms) */

    atomic_int sahip_is_parcacigi;        /* Kilidi tutan is parcacigi ID (-1: yok) */
} Tampon;

/* Dinamik tampon listesi (mutex/cond adres kararliligi icin isaretci dizisi) */
typedef struct {
    Tampon **tamponlar;                   /* Dinamik Tampon* dizisi */
    int sayisi;                           /* Mevcut tampon sayisi */
    int kapasite;                         /* Ayrilan dizi kapasitesi */
    int zit_kilit_modu;                   /* 1 ise zincir tuketicisi kaynak kilidini tutarken hedef kilidini ister */
    int kurtarma_modu;                    /* 1 ise tespit edilen kilit dongusu kurban secilerek cozulur */
} TamponListesi;

/* ============================================================================
 * Yapilandirma (.cfg) Veri Yapilari
 * ============================================================================ */

/* Is parcacigi rolleri */
typedef enum {
    ROL_URETICI = 0,
    ROL_TUKETICI = 1
} IsParcacigiRolu;

/* .cfg dosyasindan okunan tekil tampon tanimi */
typedef struct {
    char ad[AD_UZUNLUK];
    int kapasite;
} TamponTanimi;

/* .cfg dosyasindan okunan is parcacigi tanimi */
typedef struct {
    int kimlik;                           /* Benzersiz tamsayi kimlik (0..N-1) */
    char ad[AD_UZUNLUK];                  /* Is parcacigi adi (orn. "P1", "C3") */
    IsParcacigiRolu rol;                  /* Uretici veya tuketici */
    char kaynak_tampon_ad[AD_UZUNLUK];    /* Kaynak tampon adi (tuketici icin) */
    char hedef_tampon_ad[AD_UZUNLUK];     /* Hedef tampon adi (uretici/zincir icin) */
    int kaynak_tampon_indis;              /* Cozumlenmis kaynak indisi (-1: yok) */
    int hedef_tampon_indis;               /* Cozumlenmis hedef indisi (-1: yok) */
    int aralik_ms;                        /* Calisma/islem araligi (ms) */
    int aralik_tanimli;                   /* .cfg icinde acikca verildi mi */
    int zincir_mi;                        /* 1 ise kaynak>tuketici>hedef zinciri */
} IsParcacigiTanimi;

/* Tum .cfg yapilandirmasini tutan ust yapi */
typedef struct {
    char kaynak_dosya[YOL_UZUNLUK];       /* Okunan .cfg dosya yolu */
    char deney_adi[DENEY_AD_UZUNLUK];     /* Dosya adindan turetilen deney adi */
    int sure_sn;                          /* Calisma suresi (saniye) */
    int zit_kilit;                        /* "zit_kilit:1" ise yapay kilitlenme modu (varsayilan 0) */
    int kurtarma;                         /* "kurtarma:1" ise kilitlenmeden kurtarma (varsayilan 0) */

    TamponTanimi *tamponlar;              /* Dinamik tampon tanimlari */
    int tampon_sayisi;
    int tampon_kapasite;

    IsParcacigiTanimi *is_parcaciklari;   /* Dinamik is parcacigi tanimlari */
    int is_parcacigi_sayisi;
    int is_parcacigi_kapasite;
    int uretici_sayisi;
    int tuketici_sayisi;
} Yapilandirma;

/* Kilitlenme izleme icin is parcacigi anlik kilit/bekleme kaydi */
typedef struct {
    int is_parcacigi_id;                  /* Is parcacigi kimligi */
    char ad[AD_UZUNLUK];                  /* Is parcacigi adi */
    int tutulan_tampon_indis;             /* Tutulan tampon indisi (-1: yok) */
    int beklenen_tampon_indis;            /* Beklenen tampon indisi (-1: yok) */
    double bekleme_baslangic_ms;          /* Bekleme baslangic zamani (ms) */
    int bloke_mi;                         /* BLOKE_YOK / BLOKE_KILIT / BLOKE_DOLU / BLOKE_BOS */
    int kaynak_tampon_indis;              /* Oge aldigi tampon (-1: yok, sabit) */
    int hedef_tampon_indis;               /* Oge ekledigi tampon (-1: yok, sabit) */
    int kurban_mi;                        /* Izleyici 1 yaparsa tuttugu kilidi birakir */
} BeklemeKaydi;

/* ============================================================================
 * Thread-Safe Loglama Yapilari
 * ============================================================================ */

/* Loglanacak sistem olay turleri */
typedef enum {
    LOG_BILGI = 0,
    LOG_URETIM,
    LOG_TUKETIM,
    LOG_KILIT_ALMA,
    LOG_KILIT_BIRAKMA,
    LOG_BEKLEME,
    LOG_KILITLENME,
    LOG_KURTARMA,
    LOG_HATA
} LogOlayTuru;

/* Mutex korumali log yoneticisi */
typedef struct {
    FILE *dosya;                          /* Acik log dosyasi */
    char dosya_yolu[YOL_UZUNLUK];         /* Log dosya yolu */
    pthread_mutex_t kilit;                /* Log yazim kilidi */
    int baslatildi;                       /* 1 ise kullanima hazir */
    int ekrana_yaz;                       /* 1 ise bilgi/kritik loglari stdout'a yazar */
    double baslangic_sn;                  /* Monotonic baslangic zamani (sn) */
} LogYoneticisi;

/* ============================================================================
 * Performans Olcumu ve CSV Metrik Yapisi
 * ============================================================================ */

typedef struct {
    char deney_adi[DENEY_AD_UZUNLUK];     /* Deney adi */
    double gecen_sure_sn;                 /* Gerceklesen sure (saniye) */
    unsigned long toplam_uretilen;        /* Toplam uretilen oge */
    unsigned long toplam_tuketilen;       /* Toplam tuketilen oge */
    unsigned long toplam_kilit_alma;      /* Toplam kilit edinimi */
    unsigned long toplam_kilit_cekisme;   /* Toplam kilit cekismesi */
    unsigned long toplam_bekleme_sayisi;  /* Toplam bekleme olayi sayisi */
    double toplam_bekleme_ms;             /* Kilit + kosul toplam bekleme (ms) */
    double toplam_bloke_suresi_ms;        /* Toplam bloke kalma suresi (ms) */
    unsigned long kilitlenme_sayisi;      /* Tespit edilen kilitlenme sayisi */
    int bloke_is_parcacigi_sayisi;        /* Bloke kalan is parcacigi sayisi */
    double cpu_suresi_sn;                 /* Surecin harcadigi toplam CPU suresi (sn) */

    /* Turetilmis metrikler */
    double uretim_verimi_sn;              /* Uretim verimi (oge/saniye) */
    double tuketim_verimi_sn;             /* Tuketim verimi (oge/saniye) */
    double ortalama_bekleme_ms;           /* Ortalama bekleme suresi (ms) */
    double kilitlenme_sikligi_sn;         /* Saniyede kilitlenme sikligi */
    double kilitlenme_sikligi_dk;         /* Dakikada kilitlenme sikligi */
    double cpu_kullanimi_yuzde;           /* CPU suresi / gecen sure (tek cekirdek = %100) */
} PerformansOzeti;

/* ============================================================================
 * Dinamik Tampon Listesi Fonksiyonlari
 * ============================================================================ */

/* Tampon listesini baslatir */
int tampon_listesi_baslat(TamponListesi *liste, int baslangic_kapasite);

/* Listeye yeni dinamik tampon ekler; basariliysa eklenen indisi, hata durumunda -1 doner */
int tampon_listesi_ekle(TamponListesi *liste, const char *ad, int kapasite);

/* Tampon adina gore indis arar; bulunamazsa -1 doner */
int tampon_listesi_bul(const TamponListesi *liste, const char *ad);

/* Indise gore tampon isaretcisini dondurur (aralik kontrolu ile) */
Tampon *tampon_listesi_al(TamponListesi *liste, int indis);

/* Yapilandirmadaki tum tamponlari listeye yukler */
int tampon_listesi_yapilandirmadan_kur(TamponListesi *liste, const Yapilandirma *yap);

/* Tum tamponlardaki kosul degiskenlerini uyandirir (temiz kapanis icin) */
void tampon_listesi_uyandir_hepsi(TamponListesi *liste);

/* Tum tamponlari ve liste bellegini serbest birakir */
void tampon_listesi_yok_et(TamponListesi *liste);

/* Tampon kilidini serbest birakir */
int tampon_kilit_birak(Tampon *tampon);

/* Kilit cekisme sayisini ve bekleme suresini kilitlenmeden bagimsiz kaydeder */
void tampon_kilit_bekleme_kaydet(Tampon *tampon, double bekleme_ms);

/* Kilit eldeyken tampona oge ekler (tampon doluysa SONUC_DOLU doner) */
int tampon_ekle_kilitsiz(Tampon *tampon, int deger);

/* Kilit eldeyken tampondan oge cikarir (tampon bossa SONUC_BOS doner) */
int tampon_cikar_kilitsiz(Tampon *tampon, int *deger_cikti);

/* ============================================================================
 * Bekleme Kaydi Yardimcilari
 * ============================================================================ */

/* Kilitlenme izleme kaydini kimlik ve ad bilgileriyle ilklendirir */
void bekleme_kaydi_ilklendir(BeklemeKaydi *kayit,
                             pthread_mutex_t *kilit,
                             const IsParcacigiTanimi *tanim);

/* Kilitlenme izleme kaydinin anlik tutulan/beklenen tampon durumunu gunceller */
void bekleme_kaydi_guncelle(BeklemeKaydi *kayit,
                            pthread_mutex_t *kilit,
                            int tutulan_indis,
                            int beklenen_indis,
                            int bloke_mi);

/* Kurban isaretini okur ve sifirlar (1: bu is parcacigi kurban secildi) */
int bekleme_kaydi_kurban_al(BeklemeKaydi *kayit, pthread_mutex_t *kilit);

/* ============================================================================
 * Yapilandirma (.cfg) Ayristirici Fonksiyonlari
 * ============================================================================ */

/* Yapilandirma yapisini sifirlar */
void yapilandirma_baslat(Yapilandirma *yap);

/* .cfg dosyasini okur, ayristirir ve dogrular (en az 3 is parcacigi dahil) */
int yapilandirma_yukle(const char *dosya_yolu, Yapilandirma *yap);

/* Yapilandirmanin dinamik bellegini serbest birakir */
void yapilandirma_yok_et(Yapilandirma *yap);

/* Yuklenen yapilandirma ozetini terminale yazdirir */
void yapilandirma_yazdir(const Yapilandirma *yap);

/* ============================================================================
 * Thread-Safe Loglama Fonksiyonlari
 * ============================================================================ */

/* Log yoneticisini baslatir ve cikti dosyasini acar */
int log_baslat(LogYoneticisi *log, const char *dosya_yolu, int ekrana_yaz);

/* Mutex korumali ve zaman damgali log satiri yazar */
void log_yaz(LogYoneticisi *log, LogOlayTuru tur, const char *kaynak,
             const char *bicim, ...);

/* Log olay turunun metin karsiligini dondurur */
const char *log_olay_adi(LogOlayTuru tur);

/* Log dosyasini kapatir ve kilidi yok eder */
void log_kapat(LogYoneticisi *log);

/* ============================================================================
 * Monotonic Zaman Yardimcilari
 * ============================================================================ */

/* Anlik CLOCK_MONOTONIC degerini timespec olarak alir */
int zaman_anlik_al(struct timespec *ts);

/* Anlik CLOCK_MONOTONIC zamanini saniye cinsinden dondurur */
double zaman_simdi_sn(void);

/* Anlik CLOCK_MONOTONIC zamanini milisaniye cinsinden dondurur */
double zaman_simdi_ms(void);

/* Iki timespec arasindaki farki milisaniye cinsinden hesaplar */
double zaman_farki_ms(const struct timespec *baslangic, const struct timespec *bitis);

/* Durdurma bayragini acquire bellek sirasiyla guvenli okur (1: durduruldu, 0: devam) */
int durdurma_bayragi_oku(atomic_int *durdur_bayragi);

/* Durdurma bayragini release bellek sirasiyla guvenli ayarlar */
void durdurma_bayragi_ayarla(atomic_int *durdur_bayragi, int deger);

/* Durdurma bayragini gozeterek belirtilen milisaniye kadar bekler */
void milisaniye_bekle(int ms, atomic_int *durdur_bayragi);

/* Surecin su ana kadar harcadigi CPU suresini saniye cinsinden dondurur */
double islemci_suresi_sn(void);

/* KOSUL_SAATI uzerinden kosul degiskeni icin mutlak zaman asimi hesaplar */
int kosul_zaman_asimi_hesapla(struct timespec *hedef, long ek_ms);

/* ============================================================================
 * Metrik Hesaplama ve CSV Yazici Fonksiyonlari
 * ============================================================================ */

/* Sifira bolme korumali olarak turetilmis metrikleri hesaplar */
void metrik_ozeti_hesapla(PerformansOzeti *ozet);

/* Tampon listesindeki metrikleri toplayarak PerformansOzeti olusturur */
int metrik_ozeti_topla(const TamponListesi *liste, const char *deney_adi,
                       double gecen_sure_sn, unsigned long kilitlenme_sayisi,
                       int bloke_is_parcacigi_sayisi, PerformansOzeti *ozet);

/* Tek deneyin performans ozetini CSV dosyasina yazar (ustune yazar) */
int csv_deney_yaz(const char *dosya_yolu, const PerformansOzeti *ozet);

/* Birlesik ozet CSV dosyasina deney satirini ekler (yoksa baslik olusturur) */
int csv_ozet_ekle(const char *dosya_yolu, const PerformansOzeti *ozet);

/* Tampon bazli ayrintili metrikleri CSV dosyasina yazar */
int csv_tampon_detay_yaz(const char *dosya_yolu, const TamponListesi *liste,
                         double gecen_sure_sn);

/* Performans ozetini terminale okunakli sekilde yazdirir */
void metrik_ozeti_yazdir(const PerformansOzeti *ozet);

#endif /* UTILS_H */
