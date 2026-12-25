/* ============================================================================
 * src/main.c
 * Ana giris noktasi: yapilandirma yukleme, tampon ve is parcacigi yonetimi,
 * sure/sinyal kontrolu, temiz kapanis ve CSV/terminal metrik raporlama
 *
 * 2026-2027 Guz Isletim Sistemleri Donem Projesi - 47.Grup
 * ============================================================================ */

#include "utils.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Sabitler ve Diger Modullerin Disa Acik Imzalari
 * ============================================================================ */

#define IZLEYICI_TARAMA_ARALIK_MS   200
#define ZAMANLAYICI_ADIM_MS         50
#define LOG_DIZINI                  "logs"

/* src/producer.c */
extern int uretici_baslat(pthread_t *tid,
                          const IsParcacigiTanimi *tanim,
                          TamponListesi *tamponlar,
                          LogYoneticisi *log,
                          atomic_int *durdur_bayragi,
                          BeklemeKaydi *bekleme_kaydi,
                          pthread_mutex_t *bekleme_kilidi);

/* src/consumer.c */
extern int tuketici_baslat(pthread_t *tid,
                           const IsParcacigiTanimi *tanim,
                           TamponListesi *tamponlar,
                           LogYoneticisi *log,
                           atomic_int *durdur_bayragi,
                           BeklemeKaydi *bekleme_kaydi,
                           pthread_mutex_t *bekleme_kilidi);

/* src/deadlock.c */
extern int kilitlenme_izleyici_baslat(pthread_t *tid,
                                      const TamponListesi *tamponlar,
                                      const BeklemeKaydi *bekleme_kayitlari,
                                      int kayit_sayisi,
                                      pthread_mutex_t *bekleme_kilidi,
                                      LogYoneticisi *log,
                                      atomic_int *durdur_bayragi,
                                      int tarama_araligi_ms,
                                      unsigned long *kilitlenme_sayisi_cikti,
                                      int *bloke_sayisi_cikti);

/* ============================================================================
 * Sinyal Yonetimi (SIGINT / SIGTERM)
 * ============================================================================ */

static volatile sig_atomic_t g_sinyal_yakalandi = 0;
static volatile sig_atomic_t g_son_sinyal = 0;
static atomic_int g_durdur_bayragi = 0;

/* Async-signal-safe sinyal isleyici: yalnizca durdurma bayraklarini isaretler */
static void sinyal_isleyici(int sinyal_no) {
    g_son_sinyal = (sig_atomic_t)sinyal_no;
    g_sinyal_yakalandi = 1;
    atomic_store_explicit(&g_durdur_bayragi, 1, memory_order_relaxed);
}

/* SIGINT ve SIGTERM sinyallerini guvenli kapanis isleyicisine baglar */
static int sinyal_isleyicilerini_kur(void) {
    struct sigaction eylem;

    memset(&eylem, 0, sizeof(eylem));
    eylem.sa_handler = sinyal_isleyici;
    if (sigemptyset(&eylem.sa_mask) != 0) {
        return SONUC_HATA;
    }
    eylem.sa_flags = 0;

    if (sigaction(SIGINT, &eylem, NULL) != 0) {
        return SONUC_HATA;
    }
    if (sigaction(SIGTERM, &eylem, NULL) != 0) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

/* ============================================================================
 * Yardimci Fonksiyonlar
 * ============================================================================ */

/* Komut satiri kullanim bilgisini yazdirir */
static void kullanim_yazdir(const char *program_adi) {
    const char *ad = (program_adi != NULL && program_adi[0] != '\0')
                         ? program_adi
                         : "./uretici_tuketici.out";

    printf("Kullanim:\n");
    printf("  %s <yapilandirma_dosyasi.cfg> [-v|--ekran-log]\n", ad);
    printf("  %s -h|--yardim\n", ad);
    printf("\nOrnek:\n");
    printf("  %s configs/deney1_dusuk_yuk.cfg\n", ad);
}

/* Guvenli dosya yolu olusturur (tasma durumunda SONUC_HATA doner) */
static int cikti_yolu_olustur(char *hedef,
                              size_t hedef_boyut,
                              const char *dizin,
                              const char *deney_adi,
                              const char *ek) {
    int yazilan;

    if (hedef == NULL || hedef_boyut == 0U || dizin == NULL ||
        deney_adi == NULL || ek == NULL) {
        return SONUC_HATA;
    }

    yazilan = snprintf(hedef, hedef_boyut, "%s/%s%s", dizin, deney_adi, ek);
    if (yazilan < 0 || (size_t)yazilan >= hedef_boyut) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

/* Komut satiri argumanlarini ayristirir (erken donus yaklasimiyla) */
static int argumanlari_ayristir(int argc,
                                char *argv[],
                                const char **cfg_yolu_cikti,
                                int *ekrana_yaz_cikti,
                                int *yardim_istendi_cikti) {
    int i;
    const char *cfg_yolu = NULL;
    int ekrana_yaz = 0;

    if (cfg_yolu_cikti == NULL || ekrana_yaz_cikti == NULL ||
        yardim_istendi_cikti == NULL) {
        return SONUC_HATA;
    }

    *cfg_yolu_cikti = NULL;
    *ekrana_yaz_cikti = 0;
    *yardim_istendi_cikti = 0;

    if (argc < 2 || argv == NULL) {
        return SONUC_HATA;
    }

    for (i = 1; i < argc; i++) {
        if (argv[i] == NULL) {
            return SONUC_HATA;
        }

        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--yardim") == 0) {
            *yardim_istendi_cikti = 1;
            return SONUC_BASARILI;
        }

        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--ekran-log") == 0) {
            ekrana_yaz = 1;
            continue;
        }

        if (argv[i][0] == '-') {
            fprintf(stderr, "[HATA] Bilinmeyen secenek: '%s'\n", argv[i]);
            return SONUC_HATA;
        }

        if (cfg_yolu != NULL) {
            fprintf(stderr, "[HATA] Birden fazla yapilandirma dosyasi verildi: '%s'\n",
                    argv[i]);
            return SONUC_HATA;
        }

        cfg_yolu = argv[i];
    }

    if (cfg_yolu == NULL || cfg_yolu[0] == '\0') {
        fprintf(stderr, "[HATA] Yapilandirma (.cfg) dosyasi belirtilmedi.\n");
        return SONUC_HATA;
    }

    *cfg_yolu_cikti = cfg_yolu;
    *ekrana_yaz_cikti = ekrana_yaz;
    return SONUC_BASARILI;
}

/* Baslatilmis is parcaciklarini guvenli bicimde durdurur ve join eder */
static void is_parcaciklarini_durdur_ve_bekle(TamponListesi *tamponlar,
                                              pthread_t *is_parcacigi_tidleri,
                                              int baslatilan_sayisi,
                                              pthread_t izleyici_tid,
                                              int izleyici_baslatildi,
                                              LogYoneticisi *log) {
    int i;

    durdurma_bayragi_ayarla(&g_durdur_bayragi, 1);

    /* Once izleyiciyi sonlandir ki son tarama bloke sayisi korunabilsin */
    if (izleyici_baslatildi) {
        int durum = pthread_join(izleyici_tid, NULL);
        if (durum != 0) {
            log_yaz(log, LOG_HATA, "ANA",
                    "Kilitlenme izleyicisi join edilemedi (kod=%d).", durum);
        }
    }

    if (tamponlar != NULL) {
        tampon_listesi_uyandir_hepsi(tamponlar);
    }

    if (is_parcacigi_tidleri != NULL && baslatilan_sayisi > 0) {
        for (i = 0; i < baslatilan_sayisi; i++) {
            int durum = pthread_join(is_parcacigi_tidleri[i], NULL);
            if (durum != 0) {
                log_yaz(log, LOG_HATA, "ANA",
                        "Is parcacigi #%d join edilemedi (kod=%d).", i, durum);
            }
        }
    }
}

/* ============================================================================
 * Ana Fonksiyon
 * ============================================================================ */

int main(int argc, char *argv[]) {
    const char *cfg_yolu = NULL;
    int ekrana_yaz = 0;
    int yardim_istendi = 0;

    Yapilandirma yap;
    TamponListesi tamponlar;
    LogYoneticisi log;
    pthread_mutex_t bekleme_kilidi;
    BeklemeKaydi *bekleme_kayitlari = NULL;
    pthread_t *is_parcacigi_tidleri = NULL;
    pthread_t izleyici_tid;

    int tamponlar_kuruldu = 0;
    int log_acildi = 0;
    int bekleme_kilidi_kuruldu = 0;
    int izleyici_baslatildi = 0;
    int baslatilan_sayisi = 0;
    int cikis_kodu = EXIT_FAILURE;

    unsigned long kilitlenme_sayisi = 0UL;
    int bloke_is_parcacigi_sayisi = 0;

    char log_dosya_yolu[YOL_UZUNLUK];
    char deney_csv_yolu[YOL_UZUNLUK];
    char tampon_csv_yolu[YOL_UZUNLUK];
    char ozet_csv_yolu[YOL_UZUNLUK];

    double baslangic_sn = 0.0;
    double gecen_sure_sn = 0.0;
    double hedef_sure_sn = 0.0;
    int i;

    yapilandirma_baslat(&yap);
    memset(&tamponlar, 0, sizeof(tamponlar));
    memset(&log, 0, sizeof(log));

    /* 1) Komut satiri argumanlarini dogrula (erken donus) */
    if (argumanlari_ayristir(argc, argv, &cfg_yolu, &ekrana_yaz,
                             &yardim_istendi) != SONUC_BASARILI) {
        kullanim_yazdir((argc > 0 && argv != NULL) ? argv[0] : NULL);
        return EXIT_FAILURE;
    }

    if (yardim_istendi) {
        kullanim_yazdir((argc > 0 && argv != NULL) ? argv[0] : NULL);
        return EXIT_SUCCESS;
    }

    /* 2) SIGINT ve SIGTERM sinyal isleyicilerini kur */
    g_sinyal_yakalandi = 0;
    g_son_sinyal = 0;
    durdurma_bayragi_ayarla(&g_durdur_bayragi, 0);

    if (sinyal_isleyicilerini_kur() != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] Sinyal isleyicileri kurulamadi (%s).\n",
                strerror(errno));
        return EXIT_FAILURE;
    }

    /* 3) Yapilandirma (.cfg) dosyasini yukle ve dogrula */
    if (yapilandirma_yukle(cfg_yolu, &yap) != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] Yapilandirma yuklenemedi: '%s'\n", cfg_yolu);
        return EXIT_FAILURE;
    }

    if (yap.sure_sn <= 0 || yap.is_parcacigi_sayisi < MIN_IS_PARCACIGI ||
        yap.tampon_sayisi <= 0) {
        fprintf(stderr, "[HATA] Yapilandirma kisitlari saglanmadi.\n");
        yapilandirma_yok_et(&yap);
        return EXIT_FAILURE;
    }

    yapilandirma_yazdir(&yap);

    /* 4) Log ve CSV cikti yollarini tasma kontrollu olarak hazirla */
    if (cikti_yolu_olustur(log_dosya_yolu, sizeof(log_dosya_yolu),
                           LOG_DIZINI, yap.deney_adi, ".log") != SONUC_BASARILI ||
        cikti_yolu_olustur(deney_csv_yolu, sizeof(deney_csv_yolu),
                           LOG_DIZINI, yap.deney_adi, ".csv") != SONUC_BASARILI ||
        cikti_yolu_olustur(tampon_csv_yolu, sizeof(tampon_csv_yolu),
                           LOG_DIZINI, yap.deney_adi, "_tamponlar.csv") != SONUC_BASARILI ||
        cikti_yolu_olustur(ozet_csv_yolu, sizeof(ozet_csv_yolu),
                           LOG_DIZINI, "tum_deneyler_ozet", ".csv") != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] Cikti dosya yollari olusturulamadi.\n");
        yapilandirma_yok_et(&yap);
        return EXIT_FAILURE;
    }

    /* 5) Log yoneticisini baslat */
    if (log_baslat(&log, log_dosya_yolu, ekrana_yaz) != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] Log yoneticisi baslatilamadi: '%s'\n",
                log_dosya_yolu);
        yapilandirma_yok_et(&yap);
        return EXIT_FAILURE;
    }
    log_acildi = 1;

    log_yaz(&log, LOG_BILGI, "ANA",
            "Deney baslatiliyor: ad=%s, sure=%d sn, tampon=%d, is_parcacigi=%d.",
            yap.deney_adi, yap.sure_sn, yap.tampon_sayisi, yap.is_parcacigi_sayisi);

    /* 6) Dinamik tampon listesini kur */
    if (tampon_listesi_yapilandirmadan_kur(&tamponlar, &yap) != SONUC_BASARILI) {
        log_yaz(&log, LOG_HATA, "ANA", "Dinamik tampon listesi kurulamadi.");
        goto temizlik;
    }
    tamponlar_kuruldu = 1;

    /* 7) Bekleme kaydi dizisi, kilidi ve thread ID dizisini ayir */
    if (pthread_mutex_init(&bekleme_kilidi, NULL) != 0) {
        log_yaz(&log, LOG_HATA, "ANA", "Bekleme kaydi kilidi baslatilamadi.");
        goto temizlik;
    }
    bekleme_kilidi_kuruldu = 1;

    bekleme_kayitlari = (BeklemeKaydi *)calloc((size_t)yap.is_parcacigi_sayisi,
                                               sizeof(BeklemeKaydi));
    is_parcacigi_tidleri = (pthread_t *)calloc((size_t)yap.is_parcacigi_sayisi,
                                               sizeof(pthread_t));
    if (bekleme_kayitlari == NULL || is_parcacigi_tidleri == NULL) {
        log_yaz(&log, LOG_HATA, "ANA",
                "Is parcacigi dizileri icin bellek ayrilamadi.");
        goto temizlik;
    }

    for (i = 0; i < yap.is_parcacigi_sayisi; i++) {
        bekleme_kayitlari[i].is_parcacigi_id = yap.is_parcaciklari[i].kimlik;
        snprintf(bekleme_kayitlari[i].ad, sizeof(bekleme_kayitlari[i].ad),
                 "%s", yap.is_parcaciklari[i].ad);
        bekleme_kayitlari[i].tutulan_tampon_indis = -1;
        bekleme_kayitlari[i].beklenen_tampon_indis = -1;
        bekleme_kayitlari[i].bekleme_baslangic_ms = 0.0;
        bekleme_kayitlari[i].bloke_mi = 0;
    }

    /* 8) Uretici ve tuketici is parcaciklarini baslat */
    baslangic_sn = zaman_simdi_sn();
    for (i = 0; i < yap.is_parcacigi_sayisi; i++) {
        const IsParcacigiTanimi *tanim = &yap.is_parcaciklari[i];
        int sonuc;

        if (tanim->rol == ROL_URETICI) {
            sonuc = uretici_baslat(&is_parcacigi_tidleri[i], tanim, &tamponlar,
                                   &log, &g_durdur_bayragi,
                                   &bekleme_kayitlari[i], &bekleme_kilidi);
        } else {
            sonuc = tuketici_baslat(&is_parcacigi_tidleri[i], tanim, &tamponlar,
                                    &log, &g_durdur_bayragi,
                                    &bekleme_kayitlari[i], &bekleme_kilidi);
        }

        if (sonuc != SONUC_BASARILI) {
            log_yaz(&log, LOG_HATA, "ANA",
                    "Is parcacigi '%s' baslatilamadi; kismi baslatma geri aliniyor.",
                    tanim->ad);
            is_parcaciklarini_durdur_ve_bekle(&tamponlar, is_parcacigi_tidleri,
                                              baslatilan_sayisi, izleyici_tid,
                                              izleyici_baslatildi, &log);
            goto temizlik;
        }

        baslatilan_sayisi++;
    }

    /* 9) Kilitlenme izleyici (monitor) is parcacigini baslat */
    if (kilitlenme_izleyici_baslat(&izleyici_tid, &tamponlar, bekleme_kayitlari,
                                   yap.is_parcacigi_sayisi, &bekleme_kilidi,
                                   &log, &g_durdur_bayragi,
                                   IZLEYICI_TARAMA_ARALIK_MS,
                                   &kilitlenme_sayisi,
                                   &bloke_is_parcacigi_sayisi) != SONUC_BASARILI) {
        log_yaz(&log, LOG_HATA, "ANA",
                "Kilitlenme izleyicisi baslatilamadi; sistem durduruluyor.");
        is_parcaciklarini_durdur_ve_bekle(&tamponlar, is_parcacigi_tidleri,
                                          baslatilan_sayisi, izleyici_tid,
                                          izleyici_baslatildi, &log);
        goto temizlik;
    }
    izleyici_baslatildi = 1;

    printf("Deney '%s' calisiyor (hedef sure: %d saniye)...\n",
           yap.deney_adi, yap.sure_sn);
    fflush(stdout);

    /* 10) t:<sure_sn> dolana veya SIGINT/SIGTERM gelene kadar monotonic bekle */
    hedef_sure_sn = (double)yap.sure_sn;
    while (!durdurma_bayragi_oku(&g_durdur_bayragi) && !g_sinyal_yakalandi) {
        double simdi_gecen = zaman_simdi_sn() - baslangic_sn;
        if (simdi_gecen >= hedef_sure_sn) {
            break;
        }
        milisaniye_bekle(ZAMANLAYICI_ADIM_MS, &g_durdur_bayragi);
    }

    if (g_sinyal_yakalandi) {
        log_yaz(&log, LOG_BILGI, "ANA",
                "Sinyal (%d) alindi; temiz kapanis baslatiliyor.",
                (int)g_son_sinyal);
    } else {
        log_yaz(&log, LOG_BILGI, "ANA",
                "Hedef calisma suresi (%d sn) tamamlandi; temiz kapanis baslatiliyor.",
                yap.sure_sn);
    }

    /* 11) Tum is parcaciklarini durdur ve join ile temiz sonlandir */
    is_parcaciklarini_durdur_ve_bekle(&tamponlar, is_parcacigi_tidleri,
                                      baslatilan_sayisi, izleyici_tid,
                                      izleyici_baslatildi, &log);

    gecen_sure_sn = zaman_simdi_sn() - baslangic_sn;
    if (gecen_sure_sn <= 0.0) {
        gecen_sure_sn = 0.0;
    }

    /* 12) Performans ozetini topla, terminale yazdir ve CSV ciktilarini uret */
    {
        PerformansOzeti ozet;
        int csv_hatasi = 0;

        if (metrik_ozeti_topla(&tamponlar, yap.deney_adi, gecen_sure_sn,
                               kilitlenme_sayisi, bloke_is_parcacigi_sayisi,
                               &ozet) != SONUC_BASARILI) {
            log_yaz(&log, LOG_HATA, "ANA", "Performans ozeti toplanamadi.");
            goto temizlik;
        }

        metrik_ozeti_yazdir(&ozet);

        if (csv_deney_yaz(deney_csv_yolu, &ozet) != SONUC_BASARILI) {
            log_yaz(&log, LOG_HATA, "ANA",
                    "Deney CSV dosyasi yazilamadi: '%s'", deney_csv_yolu);
            csv_hatasi = 1;
        }

        if (csv_tampon_detay_yaz(tampon_csv_yolu, &tamponlar,
                                 gecen_sure_sn) != SONUC_BASARILI) {
            log_yaz(&log, LOG_HATA, "ANA",
                    "Tampon detay CSV dosyasi yazilamadi: '%s'", tampon_csv_yolu);
            csv_hatasi = 1;
        }

        if (csv_ozet_ekle(ozet_csv_yolu, &ozet) != SONUC_BASARILI) {
            log_yaz(&log, LOG_HATA, "ANA",
                    "Birlesik ozet CSV dosyasi guncellenemedi: '%s'", ozet_csv_yolu);
            csv_hatasi = 1;
        }

        printf("Cikti Dosyalari:\n");
        printf("  - Log dosyasi         : %s\n", log_dosya_yolu);
        printf("  - Deney ozet CSV      : %s\n", deney_csv_yolu);
        printf("  - Tampon detay CSV    : %s\n", tampon_csv_yolu);
        printf("  - Birlesik ozet CSV   : %s\n", ozet_csv_yolu);

        log_yaz(&log, LOG_BILGI, "ANA",
                "Deney tamamlandi: sure=%.3f sn, uretilen=%lu, tuketilen=%lu, "
                "kilitlenme=%lu, bloke=%d.",
                ozet.gecen_sure_sn, ozet.toplam_uretilen, ozet.toplam_tuketilen,
                ozet.kilitlenme_sayisi, ozet.bloke_is_parcacigi_sayisi);

        cikis_kodu = (csv_hatasi == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
    }

temizlik:
    free(is_parcacigi_tidleri);
    is_parcacigi_tidleri = NULL;
    free(bekleme_kayitlari);
    bekleme_kayitlari = NULL;

    if (bekleme_kilidi_kuruldu) {
        (void)pthread_mutex_destroy(&bekleme_kilidi);
    }
    if (tamponlar_kuruldu) {
        tampon_listesi_yok_et(&tamponlar);
    }
    if (log_acildi) {
        log_kapat(&log);
    }
    yapilandirma_yok_et(&yap);

    return cikis_kodu;
}
