/* ============================================================================
 * src/deadlock.c
 * Bekleme Grafigi (Wait-for Graph) ve DFS tabanli kilitlenme (deadlock)
 * tespit, bloke is parcacigi ve kaynak cekismesi analiz modulu
 *
 * Tarama uc adimdan olusur:
 *   1) Bekleme Grafigi kurulur: i -> j kenari "i'nin bekledigini j saglayabilir"
 *      demektir (kilit sahibi, tampona oge koyan veya tampondan oge alan).
 *   2) Grafik indirgenir: ilerleyebilecek is parcaciklari ve onlarin
 *      kurtarabilecekleri elenir. Geriye kalanlar hicbir zaman ilerleyemez.
 *   3) Kalan dugumlerde DFS ile dongusel bekleme aranir ve raporlanir.
 * 2. adim sayesinde tamponlar arasi dongusel bagimlilik tek basina (Deney 5)
 * kilitlenme sayilmaz; yalnizca gercekten cozulemeyen beklemeler raporlanir.
 *
 * 2026-2027 Guz Isletim Sistemleri Donem Projesi - 47.Grup
 * ============================================================================ */

#include "utils.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Sabitler ve Disa Acik Arguman Yapisi
 * ============================================================================ */

#define VARSAYILAN_TARAMA_ARALIK_MS  200
#define UZUN_BLOKE_ESIK_MS           500.0
#define CEKISME_ORAN_ESIK            0.25
#define DEVAM_LOG_ARALIK_MS          5000.0
#define CEKISME_LOG_ARALIK_MS        2000.0
#define DONGU_METIN_UZUNLUK          256

/*
 * Kosul bekleyen bir is parcacigi en gec KOSUL_BEKLEME_ADIM_MS sonra uyanip
 * kosulu yeniden denetler. Uc adimdan uzun suren bekleme bu nedenle eski
 * (guncelligini yitirmis) bir kayit olamaz ve kilitlenme analizine alinir.
 */
#define KOSUL_ONAY_MS                (3.0 * (double)KOSUL_BEKLEME_ADIM_MS)

#define RENK_BEYAZ                   0U
#define RENK_GRI                     1U
#define RENK_SIYAH                   2U

#define FNV_TABAN_64                 14695981039346656037ULL
#define FNV_ASAL_64                  1099511628211ULL

/* Kilitlenme izleyici is parcacigina aktarilan calisma baglami */
typedef struct {
    const TamponListesi *tamponlar;         /* Paylasilan dinamik tampon listesi */
    BeklemeKaydi *bekleme_kayitlari;        /* Is parcacigi bekleme kaydi dizisi */
    int kayit_sayisi;                       /* Bekleme kaydi dizi uzunlugu */
    pthread_mutex_t *bekleme_kilidi;        /* Bekleme kaydi koruma kilidi (opsiyonel) */
    LogYoneticisi *log;                     /* Thread-safe log yoneticisi */
    atomic_int *durdur_bayragi;             /* Temiz kapanis durdurma bayragi */
    int tarama_araligi_ms;                  /* Periyodik tarama suresi (ms) */
    double bloke_esik_ms;                   /* Uzun sureli bloke uyari esigi (ms) */
    unsigned long *kilitlenme_sayisi_cikti; /* Disa aktarilan kilitlenme sayaci (opsiyonel) */
    int *bloke_sayisi_cikti;                /* Disa aktarilan anlik bloke sayisi (opsiyonel) */
    unsigned long tarama_sayisi;            /* Gerceklestirilen toplam tarama sayisi */
    unsigned long kilitlenme_sayisi;        /* Tespit edilen benzersiz kilitlenme olayi */
    unsigned long cekisme_uyari_sayisi;     /* Kaynak cekismesi uyari sayisi */
    int son_bloke_sayisi;                   /* Son taramadaki bloke is parcacigi sayisi */
    int maks_bloke_sayisi;                  /* Deney boyunca gorulen en yuksek bloke sayisi */
    int cikis_kodu;                         /* Is parcacigi donus kodu */
    int dinamik_ayrildi;                    /* 1 ise cikista bellek serbest birakilir */
} KilitlenmeIzleyiciArguman;

/* ============================================================================
 * Ic Veri Yapilari ve Yardimci Fonksiyonlar
 * ============================================================================ */

/* Tarama dongusu boyunca yeniden kullanilan dinamik calisma alani */
typedef struct {
    int kayit_sayisi;
    int tampon_sayisi;
    BeklemeKaydi *anlik_kayitlar;
    unsigned char *komsuluk;
    unsigned char *renk;
    unsigned char *ilerleyebilir;
    unsigned long *kurban_sayaci;
    int *ebeveyn;
    int *dongu_dugumleri;
    int *tampon_bekleyen;
    unsigned long *onceki_cekisme;
    unsigned long *onceki_kilit_alma;
    double *son_cekisme_log_ms;
} IzlemeCalismaAlani;

/* Calisma alaninin tum dinamik bellegini serbest birakir */
static void calisma_alani_yok_et(IzlemeCalismaAlani *alan) {
    if (alan == NULL) {
        return;
    }

    free(alan->anlik_kayitlar);
    free(alan->komsuluk);
    free(alan->renk);
    free(alan->ilerleyebilir);
    free(alan->kurban_sayaci);
    free(alan->ebeveyn);
    free(alan->dongu_dugumleri);
    free(alan->tampon_bekleyen);
    free(alan->onceki_cekisme);
    free(alan->onceki_kilit_alma);
    free(alan->son_cekisme_log_ms);

    memset(alan, 0, sizeof(IzlemeCalismaAlani));
}

/* Dinamik boyutlu grafik ve analiz dizilerini tek seferde ayirir */
static int calisma_alani_olustur(IzlemeCalismaAlani *alan,
                                 int kayit_sayisi,
                                 int tampon_sayisi) {
    size_t n;
    size_t t;

    if (alan == NULL || kayit_sayisi <= 0 || tampon_sayisi < 0) {
        return SONUC_HATA;
    }

    memset(alan, 0, sizeof(IzlemeCalismaAlani));
    n = (size_t)kayit_sayisi;
    t = (tampon_sayisi > 0) ? (size_t)tampon_sayisi : 1U;

    /* Komusuluk matrisi boyutunda (n * n) carpim tasmasi kontrolu */
    if (n > (SIZE_MAX / n)) {
        return SONUC_HATA;
    }

    alan->kayit_sayisi = kayit_sayisi;
    alan->tampon_sayisi = tampon_sayisi;

    alan->anlik_kayitlar = (BeklemeKaydi *)calloc(n, sizeof(BeklemeKaydi));
    alan->komsuluk = (unsigned char *)calloc(n * n, sizeof(unsigned char));
    alan->renk = (unsigned char *)calloc(n, sizeof(unsigned char));
    alan->ilerleyebilir = (unsigned char *)calloc(n, sizeof(unsigned char));
    alan->kurban_sayaci = (unsigned long *)calloc(n, sizeof(unsigned long));
    alan->ebeveyn = (int *)calloc(n, sizeof(int));
    alan->dongu_dugumleri = (int *)calloc(n, sizeof(int));
    alan->tampon_bekleyen = (int *)calloc(t, sizeof(int));
    alan->onceki_cekisme = (unsigned long *)calloc(t, sizeof(unsigned long));
    alan->onceki_kilit_alma = (unsigned long *)calloc(t, sizeof(unsigned long));
    alan->son_cekisme_log_ms = (double *)calloc(t, sizeof(double));

    if (alan->anlik_kayitlar == NULL || alan->komsuluk == NULL ||
        alan->renk == NULL || alan->ilerleyebilir == NULL ||
        alan->kurban_sayaci == NULL || alan->ebeveyn == NULL ||
        alan->dongu_dugumleri == NULL || alan->tampon_bekleyen == NULL ||
        alan->onceki_cekisme == NULL || alan->onceki_kilit_alma == NULL ||
        alan->son_cekisme_log_ms == NULL) {
        calisma_alani_yok_et(alan);
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

/* Kimlik degerine gore anlik bekleme kaydi dizisindeki indisi bulur */
static int kayit_indisi_bul_kimlikle(const BeklemeKaydi *kayitlar,
                                     int kayit_sayisi,
                                     int kimlik) {
    int i;

    if (kayitlar == NULL || kayit_sayisi <= 0 || kimlik < 0) {
        return -1;
    }

    for (i = 0; i < kayit_sayisi; i++) {
        if (kayitlar[i].is_parcacigi_id == kimlik) {
            return i;
        }
    }

    return -1;
}

/* Bloke 'bekleyen' is parcaciginin bekledigini 'aday' saglayabilir mi? */
static int saglayabilir_mi(const BeklemeKaydi *bekleyen, const BeklemeKaydi *aday) {
    int beklenen = bekleyen->beklenen_tampon_indis;

    switch (bekleyen->bloke_mi) {
        case BLOKE_KILIT:   /* Kilidi ancak su anki sahibi birakabilir */
            return aday->tutulan_tampon_indis == beklenen;
        case BLOKE_DOLU:    /* Bos yeri ancak bu tampondan oge alan acar */
            return aday->kaynak_tampon_indis == beklenen;
        case BLOKE_BOS:     /* Ogeyi ancak bu tampona oge koyan saglar */
            return aday->hedef_tampon_indis == beklenen;
        default:
            return 0;
    }
}

/* Bekleme kayitlarinin tutarli anlik kopyasini alir ve Bekleme Grafigini kurar */
static int bekleme_grafigi_kur(IzlemeCalismaAlani *alan,
                               const TamponListesi *tamponlar,
                               const BeklemeKaydi *kayitlar,
                               pthread_mutex_t *bekleme_kilidi) {
    int i;
    int j;
    int n;
    int t_sayisi;

    if (alan == NULL || kayitlar == NULL || alan->kayit_sayisi <= 0) {
        return SONUC_HATA;
    }

    n = alan->kayit_sayisi;
    t_sayisi = (tamponlar != NULL && tamponlar->sayisi > 0) ? tamponlar->sayisi : 0;

    /* Tutarli anlik goruntu (snapshot) icin bekleme kilidini kisa sureli al */
    if (bekleme_kilidi != NULL && pthread_mutex_lock(bekleme_kilidi) != 0) {
        return SONUC_HATA;
    }
    memcpy(alan->anlik_kayitlar, kayitlar, (size_t)n * sizeof(BeklemeKaydi));
    if (bekleme_kilidi != NULL) {
        (void)pthread_mutex_unlock(bekleme_kilidi);
    }

    memset(alan->komsuluk, 0, (size_t)n * (size_t)n * sizeof(unsigned char));

    /* Her bloke is parcacigi i icin bekledigini saglayabilecek j'lere i -> j kenari ekle */
    for (i = 0; i < n; i++) {
        int beklenen_indis;
        int kenar_eklendi = 0;

        if (alan->anlik_kayitlar[i].bloke_mi == 0) {
            continue;
        }

        beklenen_indis = alan->anlik_kayitlar[i].beklenen_tampon_indis;
        if (beklenen_indis < 0) {
            continue;
        }
        if (t_sayisi > 0 && beklenen_indis >= t_sayisi) {
            continue;
        }

        for (j = 0; j < n; j++) {
            if (j == i) {
                continue;
            }
            if (saglayabilir_mi(&alan->anlik_kayitlar[i], &alan->anlik_kayitlar[j])) {
                alan->komsuluk[((size_t)i * (size_t)n) + (size_t)j] = 1U;
                kenar_eklendi = 1;
            }
        }

        /* Kayitlarda tutan gorunmuyorsa atomik kilit sahipliginden yedek kenar kontrolu */
        if (!kenar_eklendi && alan->anlik_kayitlar[i].bloke_mi == BLOKE_KILIT &&
            tamponlar != NULL && tamponlar->tamponlar != NULL &&
            beklenen_indis < tamponlar->sayisi) {
            Tampon *tampon = tamponlar->tamponlar[beklenen_indis];
            if (tampon != NULL) {
                int sahip_id = atomic_load_explicit(&tampon->sahip_is_parcacigi,
                                                    memory_order_acquire);
                if (sahip_id >= 0) {
                    int sahip_indis = kayit_indisi_bul_kimlikle(alan->anlik_kayitlar,
                                                                n, sahip_id);
                    if (sahip_indis >= 0 && sahip_indis < n && sahip_indis != i) {
                        alan->komsuluk[((size_t)i * (size_t)n) + (size_t)sahip_indis] = 1U;
                    }
                }
            }
        }
    }

    return SONUC_BASARILI;
}

/*
 * Bekleme Grafigini indirger: ilerleyebilen dugumler ve onlara bagli bekleyenler
 * tekrarli olarak elenir. Sonunda yalnizca birbirini bekleyen, hicbiri
 * ilerleyemeyecek is parcaciklari arasindaki kenarlar kalir.
 */
static void bekleme_grafigi_indirge(IzlemeCalismaAlani *alan, double simdi_ms) {
    size_t n = (size_t)alan->kayit_sayisi;
    size_t i;
    size_t j;
    int degisti = 1;

    /* Baslangic: bloke olmayanlar ve henuz kisa suredir kosul bekleyenler ilerleyebilir */
    for (i = 0; i < n; i++) {
        const BeklemeKaydi *kayit = &alan->anlik_kayitlar[i];
        int kosul_bekliyor = (kayit->bloke_mi == BLOKE_DOLU ||
                              kayit->bloke_mi == BLOKE_BOS);

        alan->ilerleyebilir[i] =
            (kayit->bloke_mi == BLOKE_YOK || kayit->beklenen_tampon_indis < 0 ||
             (kosul_bekliyor &&
              (simdi_ms - kayit->bekleme_baslangic_ms) < KOSUL_ONAY_MS)) ? 1U : 0U;
    }

    /* Bekledigini saglayabilecek en az bir ilerleyebilen varsa o da ilerleyebilir */
    while (degisti) {
        degisti = 0;
        for (i = 0; i < n; i++) {
            int kenar_var = 0;

            if (alan->ilerleyebilir[i]) {
                continue;
            }
            for (j = 0; j < n; j++) {
                if (alan->komsuluk[(i * n) + j] == 0U) {
                    continue;
                }
                kenar_var = 1;
                if (alan->ilerleyebilir[j]) {
                    alan->ilerleyebilir[i] = 1U;
                    break;
                }
            }
            /* Sahibi gorunmeyen kilit az once birakilmistir; bekleyen onu alabilir */
            if (!kenar_var && alan->anlik_kayitlar[i].bloke_mi == BLOKE_KILIT) {
                alan->ilerleyebilir[i] = 1U;
            }
            if (alan->ilerleyebilir[i]) {
                degisti = 1;
            }
        }
    }

    /* Ilerleyebilen dugumlere ait kenarlari sil */
    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            if (alan->ilerleyebilir[i] || alan->ilerleyebilir[j]) {
                alan->komsuluk[(i * n) + j] = 0U;
            }
        }
    }
}

/* Bulunan donguyu en kucuk dugum indisi basa gelecek sekilde kanoniklestirir */
static void donguyu_kanoniklestir(int *dongu, int uzunluk) {
    int i;
    int min_konum = 0;
    int min_deger;

    if (dongu == NULL || uzunluk <= 1) {
        return;
    }

    min_deger = dongu[0];
    for (i = 1; i < uzunluk; i++) {
        if (dongu[i] < min_deger) {
            min_deger = dongu[i];
            min_konum = i;
        }
    }

    if (min_konum == 0) {
        return;
    }

    /* Yerinde dairesel kaydirma (ek bellek tahsisi olmadan) */
    for (i = 0; i < min_konum; i++) {
        int ilk = dongu[0];
        int k;
        for (k = 0; k < uzunluk - 1; k++) {
            dongu[k] = dongu[k + 1];
        }
        dongu[uzunluk - 1] = ilk;
    }
}

/* Kanonik dongu uzerinden 64-bit FNV-1a imzasi uretir (ayni donguyu ayirt etmek icin) */
static uint64_t dongu_imzasi_hesapla(const IzlemeCalismaAlani *alan, int uzunluk) {
    uint64_t ozet = FNV_TABAN_64;
    int i;

    if (alan == NULL || alan->dongu_dugumleri == NULL || uzunluk <= 0) {
        return 0ULL;
    }

    for (i = 0; i < uzunluk; i++) {
        int dugum = alan->dongu_dugumleri[i];
        uint64_t deger;

        if (dugum < 0 || dugum >= alan->kayit_sayisi) {
            continue;
        }

        /* Dugum kimligi, tutulan ve beklenen tamponlari imzaya dahil et */
        deger = (uint64_t)(unsigned int)(alan->anlik_kayitlar[dugum].is_parcacigi_id + 1);
        ozet ^= deger;
        ozet *= FNV_ASAL_64;

        deger = (uint64_t)(unsigned int)(alan->anlik_kayitlar[dugum].tutulan_tampon_indis + 2);
        ozet ^= deger;
        ozet *= FNV_ASAL_64;

        deger = (uint64_t)(unsigned int)(alan->anlik_kayitlar[dugum].beklenen_tampon_indis + 2);
        ozet ^= deger;
        ozet *= FNV_ASAL_64;
    }

    return (ozet == 0ULL) ? 1ULL : ozet;
}

/* Geri kenar (u -> v) bulundugunda dongu dugumlerini sirali bicimde cikarir */
static int donguyu_cikar(IzlemeCalismaAlani *alan, int u, int v, int *uzunluk_cikti) {
    int simdiki;
    int sayac = 0;
    int sol;
    int sag;

    if (alan == NULL || uzunluk_cikti == NULL || alan->kayit_sayisi <= 0) {
        return SONUC_HATA;
    }

    if (u < 0 || u >= alan->kayit_sayisi || v < 0 || v >= alan->kayit_sayisi) {
        return SONUC_HATA;
    }

    /* u'dan geriye ebeveyn baglantilarini takip ederek v'ye kadar dugumleri topla */
    simdiki = u;
    while (simdiki >= 0 && simdiki < alan->kayit_sayisi && sayac < alan->kayit_sayisi) {
        alan->dongu_dugumleri[sayac++] = simdiki;
        if (simdiki == v) {
            break;
        }
        simdiki = alan->ebeveyn[simdiki];
    }

    if (sayac <= 0 || alan->dongu_dugumleri[sayac - 1] != v) {
        return SONUC_HATA;
    }

    /* Ters cevirerek v -> ... -> u yonune getir */
    sol = 0;
    sag = sayac - 1;
    while (sol < sag) {
        int gecici = alan->dongu_dugumleri[sol];
        alan->dongu_dugumleri[sol] = alan->dongu_dugumleri[sag];
        alan->dongu_dugumleri[sag] = gecici;
        sol++;
        sag--;
    }

    donguyu_kanoniklestir(alan->dongu_dugumleri, sayac);
    *uzunluk_cikti = sayac;
    return SONUC_BASARILI;
}

/* 3-renkli DFS ile yonlu bekleme grafiginde dongusel bekleme arar */
static int dfs_ziyaret(IzlemeCalismaAlani *alan,
                       int u,
                       int derinlik,
                       int *uzunluk_cikti) {
    int v;
    int n;

    if (alan == NULL || uzunluk_cikti == NULL) {
        return 0;
    }

    n = alan->kayit_sayisi;
    if (u < 0 || u >= n || derinlik > n) {
        return 0;
    }

    alan->renk[u] = RENK_GRI;

    for (v = 0; v < n; v++) {
        if (alan->komsuluk[((size_t)u * (size_t)n) + (size_t)v] == 0U) {
            continue;
        }

        if (alan->renk[v] == RENK_BEYAZ) {
            alan->ebeveyn[v] = u;
            if (dfs_ziyaret(alan, v, derinlik + 1, uzunluk_cikti) != 0) {
                return 1;
            }
        } else if (alan->renk[v] == RENK_GRI) {
            if (donguyu_cikar(alan, u, v, uzunluk_cikti) == SONUC_BASARILI) {
                return 1;
            }
        }
    }

    alan->renk[u] = RENK_SIYAH;
    return 0;
}

/* Tum bilesenler uzerinde DFS calistirarak dongu varligini tespit eder */
static int dfs_dongu_ara(IzlemeCalismaAlani *alan, int *uzunluk_cikti) {
    int i;
    int n;

    if (alan == NULL || uzunluk_cikti == NULL || alan->kayit_sayisi <= 0) {
        return 0;
    }

    n = alan->kayit_sayisi;
    *uzunluk_cikti = 0;

    for (i = 0; i < n; i++) {
        alan->renk[i] = RENK_BEYAZ;
        alan->ebeveyn[i] = -1;
    }

    for (i = 0; i < n; i++) {
        if (alan->renk[i] == RENK_BEYAZ) {
            if (dfs_ziyaret(alan, i, 0, uzunluk_cikti) != 0) {
                return 1;
            }
        }
    }

    return 0;
}

/* Tampon indisine karsilik gelen tampon adini aralik kontroluyle dondurur */
static const char *tampon_adi_al_guvenli(const TamponListesi *tamponlar, int indis) {
    if (tamponlar == NULL || tamponlar->tamponlar == NULL) {
        return "-";
    }
    if (indis < 0 || indis >= tamponlar->sayisi) {
        return "-";
    }
    if (tamponlar->tamponlar[indis] == NULL ||
        tamponlar->tamponlar[indis]->ad[0] == '\0') {
        return "-";
    }
    return tamponlar->tamponlar[indis]->ad;
}

/* Beklenen kaynagin turunu dongu metni icin aciklar */
static const char *bekleme_turu_metni(int bloke_turu) {
    switch (bloke_turu) {
        case BLOKE_DOLU: return " bos yer";
        case BLOKE_BOS:  return " oge";
        default:         return "";
    }
}

/* Tespit edilen donguyu okunakli ASCII Turkce metne donusturur */
static void dongu_metni_olustur(const IzlemeCalismaAlani *alan,
                                const TamponListesi *tamponlar,
                                int uzunluk,
                                char *cikti,
                                size_t cikti_boyut) {
    size_t konum = 0U;
    int i;

    if (cikti == NULL || cikti_boyut == 0U) {
        return;
    }
    cikti[0] = '\0';

    if (alan == NULL || alan->dongu_dugumleri == NULL || uzunluk <= 0) {
        return;
    }

    for (i = 0; i < uzunluk; i++) {
        int dugum = alan->dongu_dugumleri[i];
        const BeklemeKaydi *kayit;
        const char *tutan_ad;
        const char *beklenen_ad;
        char yedek_ad[AD_UZUNLUK];
        const char *dugum_ad;
        int yazilan;

        if (dugum < 0 || dugum >= alan->kayit_sayisi) {
            continue;
        }

        kayit = &alan->anlik_kayitlar[dugum];
        if (kayit->ad[0] != '\0') {
            dugum_ad = kayit->ad;
        } else {
            snprintf(yedek_ad, sizeof(yedek_ad), "T%d", kayit->is_parcacigi_id);
            dugum_ad = yedek_ad;
        }

        tutan_ad = tampon_adi_al_guvenli(tamponlar, kayit->tutulan_tampon_indis);
        beklenen_ad = tampon_adi_al_guvenli(tamponlar, kayit->beklenen_tampon_indis);

        yazilan = snprintf(cikti + konum, cikti_boyut - konum,
                           "%s%s(tutan:%s,bekleyen:%s%s)",
                           (i > 0) ? " -> " : "",
                           dugum_ad, tutan_ad, beklenen_ad,
                           bekleme_turu_metni(kayit->bloke_mi));
        if (yazilan < 0) {
            return;
        }
        if ((size_t)yazilan >= (cikti_boyut - konum)) {
            konum = cikti_boyut - 1U;
            return;
        }
        konum += (size_t)yazilan;
    }

    /* Donguyu kapatmak icin ilk dugumu sona ekle */
    if (uzunluk > 0 && konum < (cikti_boyut - 1U)) {
        int ilk = alan->dongu_dugumleri[0];
        if (ilk >= 0 && ilk < alan->kayit_sayisi) {
            const BeklemeKaydi *ilk_kayit = &alan->anlik_kayitlar[ilk];
            char yedek_ad[AD_UZUNLUK];
            const char *ilk_ad;

            if (ilk_kayit->ad[0] != '\0') {
                ilk_ad = ilk_kayit->ad;
            } else {
                snprintf(yedek_ad, sizeof(yedek_ad), "T%d", ilk_kayit->is_parcacigi_id);
                ilk_ad = yedek_ad;
            }

            (void)snprintf(cikti + konum, cikti_boyut - konum, " -> %s", ilk_ad);
        }
    }
}

/* Bloke olmus is parcaciklarini ve tampon bazli kaynak cekismesini analiz eder */
static void bloke_ve_cekisme_analiz_et(IzlemeCalismaAlani *alan,
                                       KilitlenmeIzleyiciArguman *arg,
                                       double simdi_ms) {
    int i;
    int r;
    int anlik_bloke = 0;
    int uzun_bloke = 0;
    double en_uzun_bloke_ms = 0.0;
    int t_sayisi;

    if (alan == NULL || arg == NULL) {
        return;
    }

    t_sayisi = (arg->tamponlar != NULL && arg->tamponlar->sayisi > 0)
                   ? arg->tamponlar->sayisi
                   : 0;

    if (t_sayisi > 0) {
        memset(alan->tampon_bekleyen, 0, (size_t)t_sayisi * sizeof(int));
    }

    /* 1) Bloke olmus is parcacigi sayisini ve uzun sureli bloke durumlarini tara */
    for (i = 0; i < alan->kayit_sayisi; i++) {
        const BeklemeKaydi *kayit = &alan->anlik_kayitlar[i];

        if (kayit->bloke_mi == 0) {
            continue;
        }

        anlik_bloke++;

        if (kayit->beklenen_tampon_indis >= 0 &&
            kayit->beklenen_tampon_indis < t_sayisi) {
            alan->tampon_bekleyen[kayit->beklenen_tampon_indis]++;
        }

        if (kayit->bekleme_baslangic_ms > 0.0 && simdi_ms >= kayit->bekleme_baslangic_ms) {
            double gecen_ms = simdi_ms - kayit->bekleme_baslangic_ms;
            if (gecen_ms > en_uzun_bloke_ms) {
                en_uzun_bloke_ms = gecen_ms;
            }
            if (gecen_ms >= arg->bloke_esik_ms) {
                uzun_bloke++;
            }
        }
    }

    arg->son_bloke_sayisi = anlik_bloke;
    if (anlik_bloke > arg->maks_bloke_sayisi) {
        arg->maks_bloke_sayisi = anlik_bloke;
    }
    if (arg->bloke_sayisi_cikti != NULL) {
        *(arg->bloke_sayisi_cikti) = anlik_bloke;
    }

    /* 2) Tampon bazli kaynak cekismesi (resource contention) analizi */
    if (arg->tamponlar == NULL || arg->tamponlar->tamponlar == NULL || t_sayisi <= 0) {
        return;
    }

    for (r = 0; r < t_sayisi; r++) {
        Tampon *tampon = arg->tamponlar->tamponlar[r];
        unsigned long anlik_alma;
        unsigned long anlik_cekisme;
        unsigned long delta_alma;
        unsigned long delta_cekisme;
        double anlik_kilit_bekleme_ms;
        double donem_cekisme_orani = 0.0;
        double toplam_cekisme_orani = 0.0;
        int bekleyen_sayisi;
        int cekisme_yuksek;

        if (tampon == NULL) {
            continue;
        }

        /* Kilit edinim sayaci kilitlenmeden bagimsiz atomik okunur */
        anlik_alma = atomic_load_explicit(&tampon->kilit_alma_sayisi,
                                          memory_order_relaxed);

        /* Cekisme ve bekleme metrikleri yaprak kilit altinda guvenli okunur */
        anlik_cekisme = 0UL;
        anlik_kilit_bekleme_ms = 0.0;
        if (pthread_mutex_lock(&tampon->metrik_kilidi) == 0) {
            anlik_cekisme = tampon->kilit_cekisme_sayisi;
            anlik_kilit_bekleme_ms = tampon->toplam_kilit_bekleme_ms;
            (void)pthread_mutex_unlock(&tampon->metrik_kilidi);
        }

        delta_alma = (anlik_alma >= alan->onceki_kilit_alma[r])
                         ? (anlik_alma - alan->onceki_kilit_alma[r])
                         : 0UL;
        delta_cekisme = (anlik_cekisme >= alan->onceki_cekisme[r])
                            ? (anlik_cekisme - alan->onceki_cekisme[r])
                            : 0UL;

        alan->onceki_kilit_alma[r] = anlik_alma;
        alan->onceki_cekisme[r] = anlik_cekisme;

        /* Sifira bolme korumasiyla donemlik ve kumulatif cekisme oranlarini hesapla */
        if (delta_alma > 0UL) {
            donem_cekisme_orani = (double)delta_cekisme / (double)delta_alma;
        }
        if (anlik_alma > 0UL) {
            toplam_cekisme_orani = (double)anlik_cekisme / (double)anlik_alma;
        }

        bekleyen_sayisi = alan->tampon_bekleyen[r];
        cekisme_yuksek = (bekleyen_sayisi >= 2) ||
                         (delta_cekisme > 0UL && donem_cekisme_orani >= CEKISME_ORAN_ESIK);

        if (cekisme_yuksek &&
            (alan->son_cekisme_log_ms[r] <= 0.0 ||
             (simdi_ms - alan->son_cekisme_log_ms[r]) >= CEKISME_LOG_ARALIK_MS)) {
            alan->son_cekisme_log_ms[r] = simdi_ms;
            arg->cekisme_uyari_sayisi++;
            log_yaz(arg->log, LOG_BILGI, "IZLEYICI",
                    "Kaynak cekismesi: tampon=%s bekleyen=%d donem_oran=%.1f%% "
                    "toplam_oran=%.1f%% toplam_kilit_bekleme=%.2f ms "
                    "(bloke=%d, uzun_bloke=%d, maks_bekleme=%.1f ms).",
                    tampon->ad, bekleyen_sayisi,
                    donem_cekisme_orani * 100.0, toplam_cekisme_orani * 100.0,
                    anlik_kilit_bekleme_ms, anlik_bloke, uzun_bloke, en_uzun_bloke_ms);
        }
    }
}

/*
 * Kilit dongusunu cozmek icin bir kurban secer ve isaretler. Kurban, tuttugu
 * kaynak kilidini kendisi birakir (consumer.c), elindeki ogeyi kaybetmez.
 * Hep ayni is parcacigi ceza almasin diye en az kurban edilmis olan secilir.
 */
static int kurban_sec(IzlemeCalismaAlani *alan,
                      KilitlenmeIzleyiciArguman *arg,
                      int dongu_uzunluk) {
    int i;
    int secilen = -1;
    BeklemeKaydi *kayit;

    for (i = 0; i < dongu_uzunluk; i++) {
        int dugum = alan->dongu_dugumleri[i];

        if (alan->anlik_kayitlar[dugum].bloke_mi != BLOKE_KILIT ||
            alan->anlik_kayitlar[dugum].tutulan_tampon_indis < 0) {
            continue;
        }
        if (secilen < 0 || alan->kurban_sayaci[dugum] < alan->kurban_sayaci[secilen]) {
            secilen = dugum;
        }
    }

    /* Kilit tutan yoksa (tampon doluluk dongusu) biraktirilacak kaynak da yoktur */
    if (secilen < 0) {
        return SONUC_HATA;
    }

    kayit = &arg->bekleme_kayitlari[secilen];
    if (arg->bekleme_kilidi != NULL && pthread_mutex_lock(arg->bekleme_kilidi) != 0) {
        return SONUC_HATA;
    }
    kayit->kurban_mi = 1;
    if (arg->bekleme_kilidi != NULL) {
        (void)pthread_mutex_unlock(arg->bekleme_kilidi);
    }

    alan->kurban_sayaci[secilen]++;
    log_yaz(arg->log, LOG_KURTARMA, "IZLEYICI",
            "%s kurban secildi (toplam=%lu); tuttugu %s kilidini birakacak.",
            alan->anlik_kayitlar[secilen].ad, alan->kurban_sayaci[secilen],
            tampon_adi_al_guvenli(arg->tamponlar,
                                  alan->anlik_kayitlar[secilen].tutulan_tampon_indis));
    return SONUC_BASARILI;
}

/* ============================================================================
 * Disa Acik Kilitlenme Tespit ve Izleyici Fonksiyonlari
 * ============================================================================ */

/*
 * Tek seferlik senkron Bekleme Grafigi taramasi yapar.
 * Donus: 1 (dongusel bekleme tespit edildi), 0 (dongu yok), SONUC_HATA (-1).
 */
int bekleme_grafigi_tara(const TamponListesi *tamponlar,
                         const BeklemeKaydi *bekleme_kayitlari,
                         int kayit_sayisi,
                         pthread_mutex_t *bekleme_kilidi,
                         char *dongu_metni_cikti,
                         size_t dongu_metni_boyut,
                         int *bloke_sayisi_cikti) {
    IzlemeCalismaAlani alan;
    int tampon_sayisi;
    int dongu_uzunluk = 0;
    int dongu_bulundu;
    int i;
    int bloke_sayisi = 0;

    if (dongu_metni_cikti != NULL && dongu_metni_boyut > 0U) {
        dongu_metni_cikti[0] = '\0';
    }
    if (bloke_sayisi_cikti != NULL) {
        *bloke_sayisi_cikti = 0;
    }

    if (bekleme_kayitlari == NULL || kayit_sayisi <= 0) {
        return SONUC_HATA;
    }

    tampon_sayisi = (tamponlar != NULL && tamponlar->sayisi > 0) ? tamponlar->sayisi : 0;
    if (calisma_alani_olustur(&alan, kayit_sayisi, tampon_sayisi) != SONUC_BASARILI) {
        return SONUC_HATA;
    }

    if (bekleme_grafigi_kur(&alan, tamponlar, bekleme_kayitlari,
                            bekleme_kilidi) != SONUC_BASARILI) {
        calisma_alani_yok_et(&alan);
        return SONUC_HATA;
    }

    for (i = 0; i < kayit_sayisi; i++) {
        if (alan.anlik_kayitlar[i].bloke_mi != 0) {
            bloke_sayisi++;
        }
    }
    if (bloke_sayisi_cikti != NULL) {
        *bloke_sayisi_cikti = bloke_sayisi;
    }

    bekleme_grafigi_indirge(&alan, zaman_simdi_ms());
    dongu_bulundu = dfs_dongu_ara(&alan, &dongu_uzunluk);
    if (dongu_bulundu != 0 && dongu_metni_cikti != NULL && dongu_metni_boyut > 0U) {
        dongu_metni_olustur(&alan, tamponlar, dongu_uzunluk,
                            dongu_metni_cikti, dongu_metni_boyut);
    }

    calisma_alani_yok_et(&alan);
    return (dongu_bulundu != 0) ? 1 : 0;
}

/* Kilitlenme izleyici (monitor) is parcacigi ana giris noktasi */
void *kilitlenme_izleyici_is_parcacigi(void *veri) {
    KilitlenmeIzleyiciArguman *arg = (KilitlenmeIzleyiciArguman *)veri;
    IzlemeCalismaAlani alan;
    int serbest_birak;
    int tarama_araligi_ms;
    int tampon_sayisi;
    int aktif_dongu_var = 0;
    uint64_t son_dongu_imza = 0ULL;
    double son_devam_log_ms = 0.0;
    double baslangic_sn;
    double gecen_sn;
    double kilitlenme_sikligi_dk = 0.0;

    if (arg == NULL) {
        return NULL;
    }

    serbest_birak = (arg->dinamik_ayrildi != 0);
    arg->cikis_kodu = SONUC_HATA;

    /* Zorunlu parametre ve sinir kontrolleri (erken donus) */
    if (arg->tamponlar == NULL || arg->bekleme_kayitlari == NULL ||
        arg->durdur_bayragi == NULL || arg->kayit_sayisi <= 0) {
        log_yaz(arg->log, LOG_HATA, "IZLEYICI",
                "Gecersiz kilitlenme izleyici argumani (NULL veya gecersiz kayit sayisi).");
        if (serbest_birak) {
            free(arg);
        }
        return NULL;
    }

    tampon_sayisi = (arg->tamponlar->sayisi > 0) ? arg->tamponlar->sayisi : 0;
    if (calisma_alani_olustur(&alan, arg->kayit_sayisi, tampon_sayisi) != SONUC_BASARILI) {
        log_yaz(arg->log, LOG_HATA, "IZLEYICI",
                "Kilitlenme izleyicisi icin calisma bellegi ayrilamadi.");
        if (serbest_birak) {
            free(arg);
        }
        return NULL;
    }

    tarama_araligi_ms = (arg->tarama_araligi_ms > 0)
                            ? arg->tarama_araligi_ms
                            : VARSAYILAN_TARAMA_ARALIK_MS;
    if (arg->bloke_esik_ms <= 0.0) {
        arg->bloke_esik_ms = UZUN_BLOKE_ESIK_MS;
    }

    arg->tarama_sayisi = 0UL;
    arg->kilitlenme_sayisi = 0UL;
    arg->cekisme_uyari_sayisi = 0UL;
    arg->son_bloke_sayisi = 0;
    arg->maks_bloke_sayisi = 0;
    arg->cikis_kodu = SONUC_BASARILI;

    if (arg->kilitlenme_sayisi_cikti != NULL) {
        *(arg->kilitlenme_sayisi_cikti) = 0UL;
    }
    if (arg->bloke_sayisi_cikti != NULL) {
        *(arg->bloke_sayisi_cikti) = 0;
    }

    baslangic_sn = zaman_simdi_sn();
    log_yaz(arg->log, LOG_BILGI, "IZLEYICI",
            "Kilitlenme izleyicisi baslatildi (is_parcacigi=%d, tampon=%d, aralik=%d ms).",
            arg->kayit_sayisi, tampon_sayisi, tarama_araligi_ms);

    /* Durdurma bayragi etkinlesene kadar periyodik Wait-for Graph taramasi yap */
    while (!durdurma_bayragi_oku(arg->durdur_bayragi)) {
        int dongu_uzunluk = 0;
        int dongu_bulundu;
        double simdi_ms;

        if (bekleme_grafigi_kur(&alan, arg->tamponlar, arg->bekleme_kayitlari,
                                arg->bekleme_kilidi) != SONUC_BASARILI) {
            arg->cikis_kodu = SONUC_HATA;
            log_yaz(arg->log, LOG_HATA, "IZLEYICI",
                    "Bekleme grafigi kurulurken hata olustu, izleyici sonlandiriliyor.");
            break;
        }

        arg->tarama_sayisi++;
        simdi_ms = zaman_simdi_ms();

        /* Bloke is parcacigi ve tampon bazli kaynak cekismesi analizi */
        bloke_ve_cekisme_analiz_et(&alan, arg, simdi_ms);

        /* Grafik indirgeme ve 3-renkli DFS ile dongusel bekleme tespiti */
        bekleme_grafigi_indirge(&alan, simdi_ms);
        dongu_bulundu = dfs_dongu_ara(&alan, &dongu_uzunluk);
        if (dongu_bulundu != 0) {
            uint64_t yeni_imza = dongu_imzasi_hesapla(&alan, dongu_uzunluk);
            char dongu_metni[DONGU_METIN_UZUNLUK];

            dongu_metni_olustur(&alan, arg->tamponlar, dongu_uzunluk,
                                dongu_metni, sizeof(dongu_metni));

            /* Durum/imza degisimi bazli sayac artirma ve kilitlenme loglama */
            if (!aktif_dongu_var || yeni_imza != son_dongu_imza) {
                aktif_dongu_var = 1;
                son_dongu_imza = yeni_imza;
                son_devam_log_ms = simdi_ms;
                arg->kilitlenme_sayisi++;

                if (arg->kilitlenme_sayisi_cikti != NULL) {
                    *(arg->kilitlenme_sayisi_cikti) = arg->kilitlenme_sayisi;
                }

                log_yaz(arg->log, LOG_KILITLENME, "IZLEYICI",
                        "Dongusel bekleme tespit edildi (olay=#%lu, dugum=%d, bloke=%d): %s",
                        arg->kilitlenme_sayisi, dongu_uzunluk,
                        arg->son_bloke_sayisi, dongu_metni);

                /* Kurban kilidini birakinca dongu bozulur; sonraki dongu yeni olay sayilir */
                if (arg->tamponlar->kurtarma_modu &&
                    kurban_sec(&alan, arg, dongu_uzunluk) == SONUC_BASARILI) {
                    aktif_dongu_var = 0;
                    son_dongu_imza = 0ULL;
                }
            } else if ((simdi_ms - son_devam_log_ms) >= DEVAM_LOG_ARALIK_MS) {
                son_devam_log_ms = simdi_ms;
                log_yaz(arg->log, LOG_BILGI, "IZLEYICI",
                        "Kilitlenme durumu devam ediyor (olay=#%lu, bloke=%d): %s",
                        arg->kilitlenme_sayisi, arg->son_bloke_sayisi, dongu_metni);
            }
        } else if (aktif_dongu_var) {
            aktif_dongu_var = 0;
            son_dongu_imza = 0ULL;
            log_yaz(arg->log, LOG_BILGI, "IZLEYICI",
                    "Dongusel bekleme durumu sona erdi (anlik bloke=%d).",
                    arg->son_bloke_sayisi);
        }

        if (durdurma_bayragi_oku(arg->durdur_bayragi)) {
            break;
        }

        /* Goreli nanosleep ile duvar saati kaymasindan bagimsiz bekleme */
        milisaniye_bekle(tarama_araligi_ms, arg->durdur_bayragi);
    }

    /* Kapanis ozeti (sifira bolme korumali) ve kaynak temizligi */
    gecen_sn = zaman_simdi_sn() - baslangic_sn;
    if (gecen_sn > 0.0) {
        kilitlenme_sikligi_dk = ((double)arg->kilitlenme_sayisi / gecen_sn) * 60.0;
    }

    log_yaz(arg->log, LOG_BILGI, "IZLEYICI",
            "Kilitlenme izleyicisi temiz cikti (tarama=%lu, kilitlenme=%lu, "
            "siklik=%.2f/dk, cekisme_uyari=%lu, son_bloke=%d, maks_bloke=%d).",
            arg->tarama_sayisi, arg->kilitlenme_sayisi, kilitlenme_sikligi_dk,
            arg->cekisme_uyari_sayisi, arg->son_bloke_sayisi, arg->maks_bloke_sayisi);

    calisma_alani_yok_et(&alan);

    if (serbest_birak) {
        free(arg);
    }

    return NULL;
}

/* Yalnizca common/utils.h tipleriyle kilitlenme izleyici is parcacigini baslatir */
int kilitlenme_izleyici_baslat(pthread_t *tid,
                               const TamponListesi *tamponlar,
                               BeklemeKaydi *bekleme_kayitlari,
                               int kayit_sayisi,
                               pthread_mutex_t *bekleme_kilidi,
                               LogYoneticisi *log,
                               atomic_int *durdur_bayragi,
                               int tarama_araligi_ms,
                               unsigned long *kilitlenme_sayisi_cikti,
                               int *bloke_sayisi_cikti) {
    KilitlenmeIzleyiciArguman *arg;

    if (tid == NULL || tamponlar == NULL || bekleme_kayitlari == NULL ||
        durdur_bayragi == NULL || kayit_sayisi <= 0) {
        return SONUC_HATA;
    }

    arg = (KilitlenmeIzleyiciArguman *)calloc(1, sizeof(KilitlenmeIzleyiciArguman));
    if (arg == NULL) {
        log_yaz(log, LOG_HATA, "IZLEYICI",
                "Kilitlenme izleyici argumani icin bellek ayrilamadi.");
        return SONUC_HATA;
    }

    arg->tamponlar = tamponlar;
    arg->bekleme_kayitlari = bekleme_kayitlari;
    arg->kayit_sayisi = kayit_sayisi;
    arg->bekleme_kilidi = bekleme_kilidi;
    arg->log = log;
    arg->durdur_bayragi = durdur_bayragi;
    arg->tarama_araligi_ms = (tarama_araligi_ms > 0)
                                 ? tarama_araligi_ms
                                 : VARSAYILAN_TARAMA_ARALIK_MS;
    arg->bloke_esik_ms = UZUN_BLOKE_ESIK_MS;
    arg->kilitlenme_sayisi_cikti = kilitlenme_sayisi_cikti;
    arg->bloke_sayisi_cikti = bloke_sayisi_cikti;
    arg->cikis_kodu = SONUC_BASARILI;
    arg->dinamik_ayrildi = 1;

    if (pthread_create(tid, NULL, kilitlenme_izleyici_is_parcacigi, arg) != 0) {
        log_yaz(log, LOG_HATA, "IZLEYICI",
                "Kilitlenme izleyici is parcacigi olusturulamadi.");
        free(arg);
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}
