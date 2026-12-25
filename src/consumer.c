/* ============================================================================
 * src/consumer.c
 * Tuketici ve zincir donusturucu (orn. B>C3>A) is parcacigi gerceklemesi
 *
 * Kaynak tampondan oge alir, yapilandirilmis islem suresini (ms) bekler.
 * Zincir tanimi varsa (kaynak>tuketici>hedef) ciktisini hedef tampona aktarir.
 * Durdurma bayragi etkinlestiginde tum kilit ve kaynaklari temizleyerek cikar.
 *
 * 2026-2027 Guz Isletim Sistemleri Donem Projesi - 47.Grup
 * ============================================================================ */

#include "utils.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Sabitler ve Disa Acik Arguman Yapisi
 * ============================================================================ */

#define KILIT_BEKLEME_ILK_MS    1L
#define KILIT_BEKLEME_MAKS_MS   10L
#define SANIYE_BASINA_NS        1000000000L
#define MILISANIYE_BASINA_NS    1000000L

/* Tuketici is parcacigina aktarilan calisma baglami */
typedef struct {
    const IsParcacigiTanimi *tanim;     /* Tuketici yapilandirma tanimi */
    TamponListesi *tamponlar;           /* Paylasilan dinamik tampon listesi */
    LogYoneticisi *log;                 /* Thread-safe log yoneticisi */
    const volatile int *durdur_bayragi; /* Temiz kapanis durdurma bayragi */
    BeklemeKaydi *bekleme_kaydi;        /* Kilitlenme izleme kaydi (opsiyonel) */
    pthread_mutex_t *bekleme_kilidi;    /* Bekleme kaydi kilidi (opsiyonel) */
    unsigned long tuketilen_sayisi;     /* Kaynaktan tuketilen toplam oge */
    unsigned long aktarilan_sayisi;     /* Zincirle hedefe aktarilan toplam oge */
    unsigned long bekleme_sayisi;       /* Bos/dolu tampon veya kilit beklemesi */
    double toplam_bekleme_ms;           /* Toplam bekleme suresi (ms) */
    int cikis_kodu;                     /* Is parcacigi donus durumu */
    int dinamik_ayrildi;                /* 1 ise cikista bellek serbest birakilir */
} TuketiciArguman;

/* ============================================================================
 * Ic Yardimci Fonksiyonlar
 * ============================================================================ */

/* Durdurma bayraginin etkin olup olmadigini guvenli bicimde kontrol eder */
static int durduruldu_mu(const volatile int *durdur_bayragi) {
    if (durdur_bayragi == NULL) {
        return 0;
    }
    return (*durdur_bayragi != 0);
}

/* CLOCK_MONOTONIC uzerinden kosul degiskeni icin mutlak zaman asimi hesaplar */
static int kosul_zaman_asimi_hesapla(struct timespec *hedef, long ek_ms) {
    if (hedef == NULL || ek_ms < 0L) {
        return SONUC_HATA;
    }

    if (clock_gettime(CLOCK_MONOTONIC, hedef) != 0) {
        return SONUC_HATA;
    }

    hedef->tv_sec += ek_ms / 1000L;
    hedef->tv_nsec += (ek_ms % 1000L) * MILISANIYE_BASINA_NS;
    if (hedef->tv_nsec >= SANIYE_BASINA_NS) {
        hedef->tv_sec += 1;
        hedef->tv_nsec -= SANIYE_BASINA_NS;
    }

    return SONUC_BASARILI;
}

/* Goreli nanosleep ile duvar saati kaymalarindan bagimsiz kisa bekleme yapar */
static void kilit_icin_kisa_bekle(long ms, const volatile int *durdur_bayragi) {
    struct timespec istek;
    struct timespec kalan;

    if (ms <= 0L || durduruldu_mu(durdur_bayragi)) {
        return;
    }

    istek.tv_sec = ms / 1000L;
    istek.tv_nsec = (ms % 1000L) * MILISANIYE_BASINA_NS;

    while (nanosleep(&istek, &kalan) == -1 && errno == EINTR) {
        if (durduruldu_mu(durdur_bayragi)) {
            return;
        }
        istek = kalan;
    }
}

/* Kilitlenme izleme kaydini kimlik ve ad bilgileriyle ilklendirir */
static void bekleme_kaydi_ilklendir(BeklemeKaydi *kayit,
                                    pthread_mutex_t *kilit,
                                    const IsParcacigiTanimi *tanim) {
    if (kayit == NULL || tanim == NULL) {
        return;
    }

    if (kilit != NULL && pthread_mutex_lock(kilit) != 0) {
        return;
    }

    kayit->is_parcacigi_id = tanim->kimlik;
    snprintf(kayit->ad, sizeof(kayit->ad), "%s", tanim->ad);
    kayit->tutulan_tampon_indis = -1;
    kayit->beklenen_tampon_indis = -1;
    kayit->bekleme_baslangic_ms = 0.0;
    kayit->bloke_mi = 0;

    if (kilit != NULL) {
        (void)pthread_mutex_unlock(kilit);
    }
}

/* Kilitlenme izleme kaydinin anlik tutulan/beklenen tampon durumunu gunceller */
static void bekleme_kaydi_guncelle(BeklemeKaydi *kayit,
                                   pthread_mutex_t *kilit,
                                   int tutulan_indis,
                                   int beklenen_indis,
                                   int bloke_mi) {
    if (kayit == NULL) {
        return;
    }

    if (kilit != NULL && pthread_mutex_lock(kilit) != 0) {
        return;
    }

    kayit->tutulan_tampon_indis = tutulan_indis;
    kayit->beklenen_tampon_indis = beklenen_indis;
    kayit->bloke_mi = (bloke_mi != 0) ? 1 : 0;
    kayit->bekleme_baslangic_ms = (bloke_mi != 0) ? zaman_simdi_ms() : 0.0;

    if (kilit != NULL) {
        (void)pthread_mutex_unlock(kilit);
    }
}

/* Tampon isaretcisinin ve ic alanlarinin gecerliligini dogrular */
static int tampon_gecerli_mi(const Tampon *tampon) {
    if (tampon == NULL || tampon->veriler == NULL) {
        return 0;
    }
    if (tampon->kapasite <= 0 || tampon->kapasite > MAKS_TAMPON_KAPASITE) {
        return 0;
    }
    return 1;
}

/* Tampon kilidini mevcut tutulan tampon bilgisini koruyarak zaman asimli alir */
static int tuketici_tampon_kilitle(Tampon *tampon,
                                   int tampon_indis,
                                   int tutulan_indis,
                                   TuketiciArguman *arg,
                                   double *bekleme_ms_cikti) {
    int durum;
    struct timespec baslangic;
    struct timespec bitis;
    double bekleme_ms = 0.0;

    if (tampon == NULL || arg == NULL || arg->tanim == NULL) {
        return SONUC_HATA;
    }

    if (bekleme_ms_cikti != NULL) {
        *bekleme_ms_cikti = 0.0;
    }

    /* Once beklemeden kilidi dene */
    durum = pthread_mutex_trylock(&tampon->kilit);
    if (durum == 0) {
        tampon->kilit_alma_sayisi++;
        tampon->sahip_is_parcacigi = arg->tanim->kimlik;
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               (tutulan_indis >= 0) ? tutulan_indis : tampon_indis,
                               -1, 0);
        log_yaz(arg->log, LOG_KILIT_ALMA, arg->tanim->ad,
                "Tampon %s kilidi alindi (bekleme=0.000 ms).", tampon->ad);
        return SONUC_BASARILI;
    }

    if (durum != EBUSY) {
        log_yaz(arg->log, LOG_HATA, arg->tanim->ad,
                "Tampon %s kilidi denenirken sistem hatasi olustu (kod=%d).",
                tampon->ad, durum);
        return SONUC_HATA;
    }

    /* Kilit mesgul: tutulan kaynak korunurken duvar saatinden bagimsiz bekle */
    (void)zaman_anlik_al(&baslangic);
    arg->bekleme_sayisi++;
    bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                           tutulan_indis, tampon_indis, 1);
    log_yaz(arg->log, LOG_BEKLEME, arg->tanim->ad,
            "Tampon %s kilidi mesgul, erisim icin bekleniyor.", tampon->ad);

    {
        long bekleme_adimi_ms = KILIT_BEKLEME_ILK_MS;

        while (!durduruldu_mu(arg->durdur_bayragi)) {
            kilit_icin_kisa_bekle(bekleme_adimi_ms, arg->durdur_bayragi);
            if (durduruldu_mu(arg->durdur_bayragi)) {
                break;
            }

            durum = pthread_mutex_trylock(&tampon->kilit);
            if (durum == 0) {
                (void)zaman_anlik_al(&bitis);
                bekleme_ms = zaman_farki_ms(&baslangic, &bitis);
                if (bekleme_ms < 0.0) {
                    bekleme_ms = 0.0;
                }

                tampon->kilit_cekisme_sayisi++;
                tampon->toplam_kilit_bekleme_ms += bekleme_ms;
                tampon->kilit_alma_sayisi++;
                tampon->sahip_is_parcacigi = arg->tanim->kimlik;

                bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                                       (tutulan_indis >= 0) ? tutulan_indis : tampon_indis,
                                       -1, 0);
                log_yaz(arg->log, LOG_KILIT_ALMA, arg->tanim->ad,
                        "Tampon %s kilidi alindi (bekleme=%.3f ms).",
                        tampon->ad, bekleme_ms);

                if (bekleme_ms_cikti != NULL) {
                    *bekleme_ms_cikti = bekleme_ms;
                }
                return SONUC_BASARILI;
            }

            if (durum != EBUSY) {
                bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                                       tutulan_indis, -1, 0);
                log_yaz(arg->log, LOG_HATA, arg->tanim->ad,
                        "Tampon %s kilidi beklenirken hata olustu (kod=%d).",
                        tampon->ad, durum);
                return SONUC_HATA;
            }

            if (bekleme_adimi_ms < KILIT_BEKLEME_MAKS_MS) {
                bekleme_adimi_ms *= 2L;
                if (bekleme_adimi_ms > KILIT_BEKLEME_MAKS_MS) {
                    bekleme_adimi_ms = KILIT_BEKLEME_MAKS_MS;
                }
            }
        }
    }

    (void)zaman_anlik_al(&bitis);
    bekleme_ms = zaman_farki_ms(&baslangic, &bitis);
    if (bekleme_ms < 0.0) {
        bekleme_ms = 0.0;
    }

    bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                           tutulan_indis, -1, 0);
    if (bekleme_ms_cikti != NULL) {
        *bekleme_ms_cikti = bekleme_ms;
    }
    return SONUC_DURDURULDU;
}

/* Kaynak tampondan oge ceker; kilidi_tut == 1 ise kaynak kilidini elde tutarak doner */
static int kaynak_tampondan_al(Tampon *kaynak,
                               int kaynak_indis,
                               int kilidi_tut,
                               TuketiciArguman *arg,
                               int *deger_cikti,
                               double *bekleme_ms_cikti) {
    double kilit_bekleme_ms = 0.0;
    double kosul_bekleme_ms = 0.0;
    int bekledi = 0;
    int kilit_sonuc;
    int anlik_sayac;
    int anlik_kapasite;

    if (!tampon_gecerli_mi(kaynak) || arg == NULL || arg->tanim == NULL ||
        deger_cikti == NULL) {
        return SONUC_HATA;
    }

    if (bekleme_ms_cikti != NULL) {
        *bekleme_ms_cikti = 0.0;
    }

    kilit_sonuc = tuketici_tampon_kilitle(kaynak, kaynak_indis, -1, arg,
                                          &kilit_bekleme_ms);
    if (kilit_sonuc != SONUC_BASARILI) {
        if (bekleme_ms_cikti != NULL) {
            *bekleme_ms_cikti = kilit_bekleme_ms;
        }
        return kilit_sonuc;
    }

    /* Kaynak tampon bos oldugu surece kosul degiskeni uzerinde zaman asimli bekle */
    while (kaynak->sayac <= 0) {
        struct timespec bekle_bas;
        struct timespec bekle_bit;
        struct timespec son_zaman;
        double gecen_ms;

        if (durduruldu_mu(arg->durdur_bayragi)) {
            (void)tampon_kilit_birak(kaynak);
            bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                                   -1, -1, 0);
            log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                    "Durdurma nedeniyle tampon %s kilidi birakildi.", kaynak->ad);
            if (bekleme_ms_cikti != NULL) {
                *bekleme_ms_cikti = kilit_bekleme_ms + kosul_bekleme_ms;
            }
            return SONUC_DURDURULDU;
        }

        if (!bekledi) {
            kaynak->tuketici_bekleme_sayisi++;
            arg->bekleme_sayisi++;
            bekledi = 1;
            log_yaz(arg->log, LOG_BEKLEME, arg->tanim->ad,
                    "Tampon %s bos (0/%d), oge icin kosul degiskeninde bekleniyor.",
                    kaynak->ad, kaynak->kapasite);
        }

        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               -1, kaynak_indis, 1);
        (void)zaman_anlik_al(&bekle_bas);
        kaynak->sahip_is_parcacigi = -1;

        /* utils.c kosul degiskenleri CLOCK_MONOTONIC ile ilklendirildiginden ayni saati kullan */
        if (kosul_zaman_asimi_hesapla(&son_zaman,
                                      KOSUL_BEKLEME_ADIM_MS) == SONUC_BASARILI) {
            (void)pthread_cond_timedwait(&kaynak->bos_degil, &kaynak->kilit,
                                         &son_zaman);
        } else {
            (void)pthread_cond_wait(&kaynak->bos_degil, &kaynak->kilit);
        }

        kaynak->sahip_is_parcacigi = arg->tanim->kimlik;
        (void)zaman_anlik_al(&bekle_bit);

        gecen_ms = zaman_farki_ms(&bekle_bas, &bekle_bit);
        if (gecen_ms > 0.0) {
            kosul_bekleme_ms += gecen_ms;
            kaynak->toplam_kosul_bekleme_ms += gecen_ms;
        }

        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               kaynak_indis, -1, 0);
    }

    if (durduruldu_mu(arg->durdur_bayragi)) {
        (void)tampon_kilit_birak(kaynak);
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi, -1, -1, 0);
        log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                "Durdurma nedeniyle tampon %s kilidi birakildi.", kaynak->ad);
        if (bekleme_ms_cikti != NULL) {
            *bekleme_ms_cikti = kilit_bekleme_ms + kosul_bekleme_ms;
        }
        return SONUC_DURDURULDU;
    }

    if (tampon_cikar_kilitsiz(kaynak, deger_cikti) != SONUC_BASARILI) {
        (void)tampon_kilit_birak(kaynak);
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi, -1, -1, 0);
        log_yaz(arg->log, LOG_HATA, arg->tanim->ad,
                "Tampon %s icinden oge cikarilamadi.", kaynak->ad);
        return SONUC_HATA;
    }

    anlik_sayac = kaynak->sayac;
    anlik_kapasite = kaynak->kapasite;
    (void)pthread_cond_signal(&kaynak->dolu_degil);

    if (!kilidi_tut) {
        (void)tampon_kilit_birak(kaynak);
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi, -1, -1, 0);
    }

    log_yaz(arg->log, LOG_TUKETIM, arg->tanim->ad,
            "Oge=%d kaynak=%s tamponundan alindi (doluluk=%d/%d, bekleme=%.3f ms).",
            *deger_cikti, kaynak->ad, anlik_sayac, anlik_kapasite,
            kilit_bekleme_ms + kosul_bekleme_ms);

    if (!kilidi_tut) {
        log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                "Tampon %s kilidi birakildi.", kaynak->ad);
    }

    if (bekleme_ms_cikti != NULL) {
        *bekleme_ms_cikti = kilit_bekleme_ms + kosul_bekleme_ms;
    }
    return SONUC_BASARILI;
}

/* Zincir ciktisini hedef tampona ekler (tutulan_indis >= 0 ise kaynak kilidi elde tutulur) */
static int hedef_tampona_aktar(Tampon *hedef,
                               int hedef_indis,
                               int tutulan_indis,
                               const char *kaynak_ad,
                               int deger,
                               TuketiciArguman *arg,
                               double *bekleme_ms_cikti) {
    double kilit_bekleme_ms = 0.0;
    double kosul_bekleme_ms = 0.0;
    int bekledi = 0;
    int kilit_sonuc;
    int anlik_sayac;
    int anlik_kapasite;

    if (!tampon_gecerli_mi(hedef) || arg == NULL || arg->tanim == NULL) {
        return SONUC_HATA;
    }

    if (bekleme_ms_cikti != NULL) {
        *bekleme_ms_cikti = 0.0;
    }

    kilit_sonuc = tuketici_tampon_kilitle(hedef, hedef_indis, tutulan_indis,
                                          arg, &kilit_bekleme_ms);
    if (kilit_sonuc != SONUC_BASARILI) {
        if (bekleme_ms_cikti != NULL) {
            *bekleme_ms_cikti = kilit_bekleme_ms;
        }
        return kilit_sonuc;
    }

    /* Hedef tampon dolu oldugu surece kosul degiskeni uzerinde zaman asimli bekle */
    while (hedef->sayac >= hedef->kapasite) {
        struct timespec bekle_bas;
        struct timespec bekle_bit;
        struct timespec son_zaman;
        double gecen_ms;

        if (durduruldu_mu(arg->durdur_bayragi)) {
            (void)tampon_kilit_birak(hedef);
            bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                                   tutulan_indis, -1, 0);
            log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                    "Durdurma nedeniyle hedef tampon %s kilidi birakildi.",
                    hedef->ad);
            if (bekleme_ms_cikti != NULL) {
                *bekleme_ms_cikti = kilit_bekleme_ms + kosul_bekleme_ms;
            }
            return SONUC_DURDURULDU;
        }

        if (!bekledi) {
            hedef->uretici_bekleme_sayisi++;
            arg->bekleme_sayisi++;
            bekledi = 1;
            log_yaz(arg->log, LOG_BEKLEME, arg->tanim->ad,
                    "Hedef tampon %s dolu (%d/%d), aktarim icin bos yer bekleniyor.",
                    hedef->ad, hedef->sayac, hedef->kapasite);
        }

        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               tutulan_indis, hedef_indis, 1);
        (void)zaman_anlik_al(&bekle_bas);
        hedef->sahip_is_parcacigi = -1;

        if (kosul_zaman_asimi_hesapla(&son_zaman,
                                      KOSUL_BEKLEME_ADIM_MS) == SONUC_BASARILI) {
            (void)pthread_cond_timedwait(&hedef->dolu_degil, &hedef->kilit,
                                         &son_zaman);
        } else {
            (void)pthread_cond_wait(&hedef->dolu_degil, &hedef->kilit);
        }

        hedef->sahip_is_parcacigi = arg->tanim->kimlik;
        (void)zaman_anlik_al(&bekle_bit);

        gecen_ms = zaman_farki_ms(&bekle_bas, &bekle_bit);
        if (gecen_ms > 0.0) {
            kosul_bekleme_ms += gecen_ms;
            hedef->toplam_kosul_bekleme_ms += gecen_ms;
        }

        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               (tutulan_indis >= 0) ? tutulan_indis : hedef_indis,
                               -1, 0);
    }

    if (durduruldu_mu(arg->durdur_bayragi)) {
        (void)tampon_kilit_birak(hedef);
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               tutulan_indis, -1, 0);
        log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                "Durdurma nedeniyle hedef tampon %s kilidi birakildi.", hedef->ad);
        if (bekleme_ms_cikti != NULL) {
            *bekleme_ms_cikti = kilit_bekleme_ms + kosul_bekleme_ms;
        }
        return SONUC_DURDURULDU;
    }

    if (tampon_ekle_kilitsiz(hedef, deger) != SONUC_BASARILI) {
        (void)tampon_kilit_birak(hedef);
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               tutulan_indis, -1, 0);
        log_yaz(arg->log, LOG_HATA, arg->tanim->ad,
                "Zincir ogesi (%d) hedef tampon %s icine aktarilamadi.",
                deger, hedef->ad);
        return SONUC_HATA;
    }

    anlik_sayac = hedef->sayac;
    anlik_kapasite = hedef->kapasite;

    (void)pthread_cond_signal(&hedef->bos_degil);
    (void)tampon_kilit_birak(hedef);
    bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                           tutulan_indis, -1, 0);

    log_yaz(arg->log, LOG_URETIM, arg->tanim->ad,
            "Zincir aktarimi: oge=%d kaynak=%s -> hedef=%s (doluluk=%d/%d, bekleme=%.3f ms).",
            deger, (kaynak_ad != NULL) ? kaynak_ad : "?", hedef->ad,
            anlik_sayac, anlik_kapasite, kilit_bekleme_ms + kosul_bekleme_ms);
    log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
            "Hedef tampon %s kilidi birakildi.", hedef->ad);

    if (bekleme_ms_cikti != NULL) {
        *bekleme_ms_cikti = kilit_bekleme_ms + kosul_bekleme_ms;
    }
    return SONUC_BASARILI;
}

/* Zincir tanimli tuketici (orn. B>C3>A) icin tek bir al-isle-aktar adimi uygular */
static int zincir_adimi_calistir(Tampon *kaynak,
                                 int kaynak_indis,
                                 Tampon *hedef,
                                 int hedef_indis,
                                 int aralik_ms,
                                 TuketiciArguman *arg) {
    int oge = 0;
    int sonuc;
    int farkli_tamponlar;
    double bekleme_ms = 0.0;

    if (!tampon_gecerli_mi(kaynak) || !tampon_gecerli_mi(hedef) ||
        arg == NULL || arg->tanim == NULL) {
        return SONUC_HATA;
    }

    /* Ayni tampona zincir (A>C>A) durumunda oz-kilitlenmeyi onlemek icin kilidi birak */
    farkli_tamponlar = (kaynak_indis != hedef_indis);

    sonuc = kaynak_tampondan_al(kaynak, kaynak_indis, farkli_tamponlar,
                                arg, &oge, &bekleme_ms);
    if (bekleme_ms > 0.0) {
        arg->toplam_bekleme_ms += bekleme_ms;
    }

    if (sonuc != SONUC_BASARILI) {
        return sonuc;
    }

    arg->tuketilen_sayisi++;

    /* Yapilandirilmis islem suresini bekle */
    if (aralik_ms > 0) {
        milisaniye_bekle(aralik_ms, arg->durdur_bayragi);
    }

    if (durduruldu_mu(arg->durdur_bayragi)) {
        if (farkli_tamponlar) {
            (void)tampon_kilit_birak(kaynak);
            bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                                   -1, -1, 0);
            log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                    "Durdurma nedeniyle kaynak tampon %s kilidi birakildi.",
                    kaynak->ad);
        }
        return SONUC_DURDURULDU;
    }

    /* Islenen ogeyi hedef tampona aktar */
    bekleme_ms = 0.0;
    sonuc = hedef_tampona_aktar(hedef, hedef_indis,
                                farkli_tamponlar ? kaynak_indis : -1,
                                kaynak->ad, oge, arg, &bekleme_ms);
    if (bekleme_ms > 0.0) {
        arg->toplam_bekleme_ms += bekleme_ms;
    }

    /* Kaynak kilidi tutulduysa her durumda (basari/durdurma/hata) serbest birak */
    if (farkli_tamponlar) {
        (void)tampon_kilit_birak(kaynak);
        bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi,
                               -1, -1, 0);
        log_yaz(arg->log, LOG_KILIT_BIRAKMA, arg->tanim->ad,
                "Kaynak tampon %s kilidi birakildi.", kaynak->ad);
    }

    if (sonuc == SONUC_BASARILI) {
        arg->aktarilan_sayisi++;
    }

    return sonuc;
}

/* ============================================================================
 * Disa Acik Tuketici Fonksiyonlari
 * ============================================================================ */

/* Tuketici is parcacigi ana giris noktasi (pthread_create ile uyumlu) */
void *tuketici_is_parcacigi(void *veri) {
    TuketiciArguman *arg = (TuketiciArguman *)veri;
    const IsParcacigiTanimi *tanim;
    Tampon *kaynak = NULL;
    Tampon *hedef = NULL;
    int kaynak_indis;
    int hedef_indis = -1;
    int aralik_ms;
    double baslangic_sn;
    double gecen_sn;
    double ortalama_bekleme_ms = 0.0;
    double tuketim_verimi_sn = 0.0;
    int serbest_birak;

    if (arg == NULL) {
        return NULL;
    }

    serbest_birak = (arg->dinamik_ayrildi != 0);
    arg->cikis_kodu = SONUC_HATA;

    /* Zorunlu baglam isaretcilerini dogrula (erken donus) */
    if (arg->tanim == NULL || arg->tamponlar == NULL ||
        arg->durdur_bayragi == NULL) {
        log_yaz(arg->log, LOG_HATA, "TUKETICI",
                "Gecersiz tuketici argumani (NULL isaretci).");
        if (serbest_birak) {
            free(arg);
        }
        return NULL;
    }

    tanim = arg->tanim;
    if (tanim->rol != ROL_TUKETICI) {
        log_yaz(arg->log, LOG_HATA, tanim->ad,
                "Tuketici is parcacigi gecersiz rolle baslatildi.");
        if (serbest_birak) {
            free(arg);
        }
        return NULL;
    }

    /* Kaynak tampon indis sinir ve gecerlilik kontrolleri */
    kaynak_indis = tanim->kaynak_tampon_indis;
    if (kaynak_indis < 0 || kaynak_indis >= arg->tamponlar->sayisi) {
        log_yaz(arg->log, LOG_HATA, tanim->ad,
                "Kaynak tampon indisi aralik disi (%d / %d).",
                kaynak_indis, arg->tamponlar->sayisi);
        if (serbest_birak) {
            free(arg);
        }
        return NULL;
    }

    kaynak = tampon_listesi_al(arg->tamponlar, kaynak_indis);
    if (!tampon_gecerli_mi(kaynak)) {
        log_yaz(arg->log, LOG_HATA, tanim->ad,
                "Kaynak tampon gecersiz veya baslatilmamis (indis=%d).",
                kaynak_indis);
        if (serbest_birak) {
            free(arg);
        }
        return NULL;
    }

    /* Zincir tanimi varsa hedef tampon indis sinir ve gecerlilik kontrolleri */
    if (tanim->zincir_mi) {
        hedef_indis = tanim->hedef_tampon_indis;
        if (hedef_indis < 0 || hedef_indis >= arg->tamponlar->sayisi) {
            log_yaz(arg->log, LOG_HATA, tanim->ad,
                    "Zincir hedef tampon indisi aralik disi (%d / %d).",
                    hedef_indis, arg->tamponlar->sayisi);
            if (serbest_birak) {
                free(arg);
            }
            return NULL;
        }

        hedef = tampon_listesi_al(arg->tamponlar, hedef_indis);
        if (!tampon_gecerli_mi(hedef)) {
            log_yaz(arg->log, LOG_HATA, tanim->ad,
                    "Zincir hedef tamponu gecersiz veya baslatilmamis (indis=%d).",
                    hedef_indis);
            if (serbest_birak) {
                free(arg);
            }
            return NULL;
        }
    }

    aralik_ms = (tanim->aralik_ms >= 0) ? tanim->aralik_ms : VARSAYILAN_ARALIK_MS;
    arg->tuketilen_sayisi = 0UL;
    arg->aktarilan_sayisi = 0UL;
    arg->bekleme_sayisi = 0UL;
    arg->toplam_bekleme_ms = 0.0;
    arg->cikis_kodu = SONUC_BASARILI;

    bekleme_kaydi_ilklendir(arg->bekleme_kaydi, arg->bekleme_kilidi, tanim);
    baslangic_sn = zaman_simdi_sn();

    if (tanim->zincir_mi && hedef != NULL) {
        log_yaz(arg->log, LOG_BILGI, tanim->ad,
                "Zincir tuketicisi baslatildi (%s[%d] > %s > %s[%d], islem=%d ms).",
                kaynak->ad, kaynak->kapasite, tanim->ad,
                hedef->ad, hedef->kapasite, aralik_ms);
    } else {
        log_yaz(arg->log, LOG_BILGI, tanim->ad,
                "Tuketici baslatildi (kaynak=%s[%d], islem=%d ms).",
                kaynak->ad, kaynak->kapasite, aralik_ms);
    }

    /* Durdurma bayragi etkinlesene kadar tuketim/aktarim dongusunu calistir */
    while (!durduruldu_mu(arg->durdur_bayragi)) {
        int sonuc;

        if (tanim->zincir_mi) {
            sonuc = zincir_adimi_calistir(kaynak, kaynak_indis,
                                          hedef, hedef_indis,
                                          aralik_ms, arg);
            if (sonuc == SONUC_DURDURULDU) {
                break;
            }
            if (sonuc != SONUC_BASARILI) {
                arg->cikis_kodu = SONUC_HATA;
                log_yaz(arg->log, LOG_HATA, tanim->ad,
                        "Zincir tuketim dongusu hata nedeniyle sonlandiriliyor.");
                break;
            }
        } else {
            int oge = 0;
            double bekleme_ms = 0.0;

            sonuc = kaynak_tampondan_al(kaynak, kaynak_indis, 0,
                                        arg, &oge, &bekleme_ms);
            if (bekleme_ms > 0.0) {
                arg->toplam_bekleme_ms += bekleme_ms;
            }

            if (sonuc == SONUC_DURDURULDU) {
                break;
            }
            if (sonuc != SONUC_BASARILI) {
                arg->cikis_kodu = SONUC_HATA;
                log_yaz(arg->log, LOG_HATA, tanim->ad,
                        "Tuketim dongusu hata nedeniyle sonlandiriliyor.");
                break;
            }

            arg->tuketilen_sayisi++;

            if (durduruldu_mu(arg->durdur_bayragi)) {
                break;
            }

            /* Alinan oge icin yapilandirilmis islem suresini bekle */
            if (aralik_ms > 0) {
                milisaniye_bekle(aralik_ms, arg->durdur_bayragi);
            }
        }
    }

    /* Kapanista bekleme kaydini temizle ve sifira bolme korumali ozet logla */
    bekleme_kaydi_guncelle(arg->bekleme_kaydi, arg->bekleme_kilidi, -1, -1, 0);
    gecen_sn = zaman_simdi_sn() - baslangic_sn;
    if (gecen_sn > 0.0) {
        tuketim_verimi_sn = (double)arg->tuketilen_sayisi / gecen_sn;
    }
    if (arg->bekleme_sayisi > 0UL) {
        ortalama_bekleme_ms = arg->toplam_bekleme_ms / (double)arg->bekleme_sayisi;
    }

    log_yaz(arg->log, LOG_BILGI, tanim->ad,
            "Tuketici temiz cikti (tuketilen=%lu, aktarilan=%lu, verim=%.2f oge/sn, bekleme=%lu, ort_bekleme=%.3f ms).",
            arg->tuketilen_sayisi, arg->aktarilan_sayisi, tuketim_verimi_sn,
            arg->bekleme_sayisi, ortalama_bekleme_ms);

    if (serbest_birak) {
        free(arg);
    }

    return NULL;
}

/* Yalnizca common/utils.h tipleriyle yeni tuketici is parcacigi olusturur ve baslatir */
int tuketici_baslat(pthread_t *tid,
                    const IsParcacigiTanimi *tanim,
                    TamponListesi *tamponlar,
                    LogYoneticisi *log,
                    const volatile int *durdur_bayragi,
                    BeklemeKaydi *bekleme_kaydi,
                    pthread_mutex_t *bekleme_kilidi) {
    TuketiciArguman *arg;

    if (tid == NULL || tanim == NULL || tamponlar == NULL ||
        durdur_bayragi == NULL) {
        return SONUC_HATA;
    }

    if (tanim->rol != ROL_TUKETICI) {
        return SONUC_HATA;
    }

    if (tanim->kaynak_tampon_indis < 0 ||
        tanim->kaynak_tampon_indis >= tamponlar->sayisi) {
        return SONUC_HATA;
    }

    if (tanim->zincir_mi &&
        (tanim->hedef_tampon_indis < 0 ||
         tanim->hedef_tampon_indis >= tamponlar->sayisi)) {
        return SONUC_HATA;
    }

    arg = (TuketiciArguman *)calloc(1, sizeof(TuketiciArguman));
    if (arg == NULL) {
        log_yaz(log, LOG_HATA, tanim->ad,
                "Tuketici argumani icin bellek ayrilamadi.");
        return SONUC_HATA;
    }

    arg->tanim = tanim;
    arg->tamponlar = tamponlar;
    arg->log = log;
    arg->durdur_bayragi = durdur_bayragi;
    arg->bekleme_kaydi = bekleme_kaydi;
    arg->bekleme_kilidi = bekleme_kilidi;
    arg->cikis_kodu = SONUC_BASARILI;
    arg->dinamik_ayrildi = 1;

    if (pthread_create(tid, NULL, tuketici_is_parcacigi, arg) != 0) {
        log_yaz(log, LOG_HATA, tanim->ad,
                "Tuketici is parcacigi olusturulamadi.");
        free(arg);
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}
