/* ============================================================================
 * src/common/utils.c
 * Dinamik tampon listesi, .cfg yapilandirma ayristirici, thread-safe loglama,
 * monotonic zaman olcumu ve CSV metrik yazici gerceklemesi
 *
 * 2026-2027 Guz Isletim Sistemleri Donem Projesi - 47.Grup
 * ============================================================================ */

#include "utils.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

/* ============================================================================
 * Ic Yardimci Fonksiyonlar
 * ============================================================================ */

/* Guvenli ve her zaman '\0' sonlandirmali metin kopyalama yardimcisi */
static void metin_kopyala(char *hedef, size_t hedef_boyut, const char *kaynak) {
    size_t kopya_uzunluk;

    if (hedef == NULL || hedef_boyut == 0) {
        return;
    }

    if (kaynak == NULL) {
        hedef[0] = '\0';
        return;
    }

    kopya_uzunluk = strlen(kaynak);
    if (kopya_uzunluk >= hedef_boyut) {
        kopya_uzunluk = hedef_boyut - 1;
    }

    if (kopya_uzunluk > 0) {
        memcpy(hedef, kaynak, kopya_uzunluk);
    }
    hedef[kopya_uzunluk] = '\0';
}

/* Verilen dosya yolunun ust dizinlerini gerekiyorsa olusturur (orn. logs/) */
static int ust_dizin_olustur(const char *dosya_yolu) {
    char gecici[YOL_UZUNLUK];
    size_t uzunluk;
    size_t i;

    if (dosya_yolu == NULL || dosya_yolu[0] == '\0') {
        return SONUC_HATA;
    }

    uzunluk = strlen(dosya_yolu);
    if (uzunluk >= sizeof(gecici)) {
        return SONUC_HATA;
    }

    memcpy(gecici, dosya_yolu, uzunluk + 1);

    /* Son '/' karakterine kadar tum ara dizinleri olustur */
    for (i = 1; i < uzunluk; i++) {
        if (gecici[i] == '/') {
            gecici[i] = '\0';
            if (mkdir(gecici, 0755) != 0 && errno != EEXIST) {
                return SONUC_HATA;
            }
            gecici[i] = '/';
        }
    }

    return SONUC_BASARILI;
}

/* Metnin basindaki ve sonundaki bosluk karakterlerini temizler */
static char *bosluk_kirp(char *metin) {
    char *bas;
    char *son;

    if (metin == NULL) {
        return NULL;
    }

    bas = metin;
    while (*bas != '\0' && isspace((unsigned char)*bas)) {
        bas++;
    }

    if (*bas == '\0') {
        metin[0] = '\0';
        return metin;
    }

    son = bas + strlen(bas) - 1;
    while (son > bas && isspace((unsigned char)*son)) {
        *son = '\0';
        son--;
    }

    if (bas != metin) {
        memmove(metin, bas, strlen(bas) + 1);
    }

    return metin;
}

/* Satirdaki // ve # yorum kisimlarini keser */
static void yorum_temizle(char *satir) {
    char *cift_egik;
    char *diyez;

    if (satir == NULL) {
        return;
    }

    cift_egik = strstr(satir, "//");
    if (cift_egik != NULL) {
        *cift_egik = '\0';
    }

    diyez = strchr(satir, '#');
    if (diyez != NULL) {
        *diyez = '\0';
    }
}

/* Metni guvenli bicimde tamsayiya cevirir (ek karakter varsa hata doner) */
static int tamsayi_ayristir(const char *metin, int *deger_cikti) {
    char *bitis = NULL;
    long okunan;

    if (metin == NULL || metin[0] == '\0' || deger_cikti == NULL) {
        return SONUC_HATA;
    }

    errno = 0;
    okunan = strtol(metin, &bitis, 10);
    if (errno == ERANGE || bitis == metin || *bitis != '\0') {
        return SONUC_HATA;
    }

    if (okunan < INT_MIN || okunan > INT_MAX) {
        return SONUC_HATA;
    }

    *deger_cikti = (int)okunan;
    return SONUC_BASARILI;
}

/* Gecerli ad kontrolu (bos olmamali, alfasayisal veya '_' olmali) */
static int ad_gecerli_mi(const char *ad) {
    size_t i;
    size_t uzunluk;

    if (ad == NULL || ad[0] == '\0') {
        return 0;
    }

    uzunluk = strlen(ad);
    if (uzunluk >= AD_UZUNLUK) {
        return 0;
    }

    for (i = 0; i < uzunluk; i++) {
        unsigned char c = (unsigned char)ad[i];
        if (!isalnum(c) && c != '_') {
            return 0;
        }
    }

    return 1;
}

/* Dosya yolundan uzantisiz deney adini cikarir (orn. configs/deney1.cfg -> deney1) */
static void deney_adi_cikar(const char *dosya_yolu, char *hedef, size_t hedef_boyut) {
    const char *son_egik;
    const char *taban;
    const char *son_nokta;
    size_t uzunluk;
    size_t i;

    if (hedef == NULL || hedef_boyut == 0) {
        return;
    }

    if (dosya_yolu == NULL || dosya_yolu[0] == '\0') {
        snprintf(hedef, hedef_boyut, "bilinmeyen_deney");
        return;
    }

    son_egik = strrchr(dosya_yolu, '/');
    taban = (son_egik != NULL) ? (son_egik + 1) : dosya_yolu;
    son_nokta = strrchr(taban, '.');

    if (son_nokta != NULL && son_nokta > taban) {
        uzunluk = (size_t)(son_nokta - taban);
    } else {
        uzunluk = strlen(taban);
    }

    if (uzunluk == 0) {
        snprintf(hedef, hedef_boyut, "bilinmeyen_deney");
        return;
    }

    if (uzunluk >= hedef_boyut) {
        uzunluk = hedef_boyut - 1;
    }

    memcpy(hedef, taban, uzunluk);
    hedef[uzunluk] = '\0';

    /* CSV sutunlarini bozabilecek karakterleri '_' ile guvenli hale getir */
    for (i = 0; i < uzunluk; i++) {
        unsigned char c = (unsigned char)hedef[i];
        if (!isalnum(c) && c != '_' && c != '-') {
            hedef[i] = '_';
        }
    }
}

/* Kosul degiskeni saatine (KOSUL_SAATI) ek_ms ekleyerek zaman asimi hedefini hesaplar */
int kosul_zaman_asimi_hesapla(struct timespec *hedef, long ek_ms) {
    if (hedef == NULL || ek_ms < 0) {
        return SONUC_HATA;
    }

    if (clock_gettime(KOSUL_SAATI, hedef) != 0) {
        return SONUC_HATA;
    }

    hedef->tv_sec += ek_ms / 1000L;
    hedef->tv_nsec += (ek_ms % 1000L) * 1000000L;
    if (hedef->tv_nsec >= 1000000000L) {
        hedef->tv_sec += 1;
        hedef->tv_nsec -= 1000000000L;
    }

    return SONUC_BASARILI;
}

/* Tek bir tamponu guvenli bicimde bellekten ve POSIX kaynaklarindan temizler */
static void tampon_tek_yok_et(Tampon *tampon) {
    if (tampon == NULL) {
        return;
    }

    (void)pthread_cond_destroy(&tampon->dolu_degil);
    (void)pthread_cond_destroy(&tampon->bos_degil);
    (void)pthread_mutex_destroy(&tampon->metrik_kilidi);
    (void)pthread_mutex_destroy(&tampon->kilit);

    free(tampon->veriler);
    tampon->veriler = NULL;
    free(tampon);
}

/* ============================================================================
 * Monotonic Zaman Yardimcilari
 * ============================================================================ */

int zaman_anlik_al(struct timespec *ts) {
    if (ts == NULL) {
        return SONUC_HATA;
    }

    if (clock_gettime(CLOCK_MONOTONIC, ts) != 0) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

double zaman_simdi_sn(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0.0;
    }

    return (double)ts.tv_sec + ((double)ts.tv_nsec / 1000000000.0);
}

double zaman_simdi_ms(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0.0;
    }

    return ((double)ts.tv_sec * 1000.0) + ((double)ts.tv_nsec / 1000000.0);
}

double islemci_suresi_sn(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) {
        return 0.0;
    }

    return (double)ts.tv_sec + ((double)ts.tv_nsec / 1000000000.0);
}

double zaman_farki_ms(const struct timespec *baslangic, const struct timespec *bitis) {
    double fark_sn;
    double fark_ns;

    if (baslangic == NULL || bitis == NULL) {
        return 0.0;
    }

    fark_sn = (double)(bitis->tv_sec - baslangic->tv_sec);
    fark_ns = (double)(bitis->tv_nsec - baslangic->tv_nsec);
    return (fark_sn * 1000.0) + (fark_ns / 1000000.0);
}

int durdurma_bayragi_oku(atomic_int *durdur_bayragi) {
    if (durdur_bayragi == NULL) {
        return 0;
    }

    return (atomic_load_explicit(durdur_bayragi, memory_order_acquire) != 0);
}

void durdurma_bayragi_ayarla(atomic_int *durdur_bayragi, int deger) {
    if (durdur_bayragi == NULL) {
        return;
    }

    atomic_store_explicit(durdur_bayragi, (deger != 0) ? 1 : 0, memory_order_release);
}

void milisaniye_bekle(int ms, atomic_int *durdur_bayragi) {
    int kalan_ms;

    if (ms <= 0) {
        return;
    }

    kalan_ms = ms;
    while (kalan_ms > 0) {
        int dilim_ms;
        struct timespec istek;
        struct timespec kalan;

        if (durdurma_bayragi_oku(durdur_bayragi)) {
            return;
        }

        dilim_ms = (kalan_ms > 20) ? 20 : kalan_ms;
        istek.tv_sec = dilim_ms / 1000;
        istek.tv_nsec = (long)(dilim_ms % 1000) * 1000000L;

        while (nanosleep(&istek, &kalan) == -1 && errno == EINTR) {
            if (durdurma_bayragi_oku(durdur_bayragi)) {
                return;
            }
            istek = kalan;
        }

        kalan_ms -= dilim_ms;
    }
}

/* ============================================================================
 * Dinamik Tampon Listesi Fonksiyonlari
 * ============================================================================ */

int tampon_listesi_baslat(TamponListesi *liste, int baslangic_kapasite) {
    int kapasite;

    if (liste == NULL) {
        return SONUC_HATA;
    }

    kapasite = (baslangic_kapasite > 0) ? baslangic_kapasite : 4;
    liste->tamponlar = (Tampon **)calloc((size_t)kapasite, sizeof(Tampon *));
    if (liste->tamponlar == NULL) {
        liste->sayisi = 0;
        liste->kapasite = 0;
        return SONUC_HATA;
    }

    liste->sayisi = 0;
    liste->kapasite = kapasite;
    return SONUC_BASARILI;
}

int tampon_listesi_bul(const TamponListesi *liste, const char *ad) {
    int i;

    if (liste == NULL || ad == NULL || ad[0] == '\0') {
        return SONUC_HATA;
    }

    for (i = 0; i < liste->sayisi; i++) {
        if (liste->tamponlar[i] != NULL && strcmp(liste->tamponlar[i]->ad, ad) == 0) {
            return i;
        }
    }

    return SONUC_HATA;
}

Tampon *tampon_listesi_al(TamponListesi *liste, int indis) {
    if (liste == NULL || liste->tamponlar == NULL) {
        return NULL;
    }

    if (indis < 0 || indis >= liste->sayisi) {
        return NULL;
    }

    return liste->tamponlar[indis];
}

int tampon_listesi_ekle(TamponListesi *liste, const char *ad, int kapasite) {
    Tampon *yeni;
    pthread_condattr_t kosul_ozellik;

    if (liste == NULL || ad == NULL || !ad_gecerli_mi(ad)) {
        return SONUC_HATA;
    }

    if (kapasite <= 0 || kapasite > MAKS_TAMPON_KAPASITE) {
        return SONUC_HATA;
    }

    if (tampon_listesi_bul(liste, ad) >= 0) {
        return SONUC_HATA;
    }

    /* Gerekiyorsa isaretci dizisini dinamik olarak buyut */
    if (liste->sayisi >= liste->kapasite) {
        int yeni_kapasite = (liste->kapasite > 0) ? (liste->kapasite * 2) : 4;
        Tampon **yeni_dizi = (Tampon **)realloc(liste->tamponlar,
                                                (size_t)yeni_kapasite * sizeof(Tampon *));
        if (yeni_dizi == NULL) {
            return SONUC_HATA;
        }
        liste->tamponlar = yeni_dizi;
        liste->kapasite = yeni_kapasite;
    }

    yeni = (Tampon *)calloc(1, sizeof(Tampon));
    if (yeni == NULL) {
        return SONUC_HATA;
    }

    yeni->veriler = (int *)calloc((size_t)kapasite, sizeof(int));
    if (yeni->veriler == NULL) {
        free(yeni);
        return SONUC_HATA;
    }

    metin_kopyala(yeni->ad, sizeof(yeni->ad), ad);
    yeni->kapasite = kapasite;
    atomic_init(&yeni->kilit_alma_sayisi, 0UL);
    atomic_init(&yeni->sahip_is_parcacigi, -1);

    if (pthread_mutex_init(&yeni->kilit, NULL) != 0) {
        free(yeni->veriler);
        free(yeni);
        return SONUC_HATA;
    }

    if (pthread_mutex_init(&yeni->metrik_kilidi, NULL) != 0) {
        pthread_mutex_destroy(&yeni->kilit);
        free(yeni->veriler);
        free(yeni);
        return SONUC_HATA;
    }

    if (pthread_condattr_init(&kosul_ozellik) != 0) {
        pthread_mutex_destroy(&yeni->metrik_kilidi);
        pthread_mutex_destroy(&yeni->kilit);
        free(yeni->veriler);
        free(yeni);
        return SONUC_HATA;
    }

    /* Kosul degiskeni zaman asimlarini CLOCK_MONOTONIC ile senkronize et (macOS haric) */
#ifndef __APPLE__
    if (pthread_condattr_setclock(&kosul_ozellik, CLOCK_MONOTONIC) != 0) {
        pthread_condattr_destroy(&kosul_ozellik);
        pthread_mutex_destroy(&yeni->metrik_kilidi);
        pthread_mutex_destroy(&yeni->kilit);
        free(yeni->veriler);
        free(yeni);
        return SONUC_HATA;
    }
#endif

    if (pthread_cond_init(&yeni->dolu_degil, &kosul_ozellik) != 0) {
        pthread_condattr_destroy(&kosul_ozellik);
        pthread_mutex_destroy(&yeni->metrik_kilidi);
        pthread_mutex_destroy(&yeni->kilit);
        free(yeni->veriler);
        free(yeni);
        return SONUC_HATA;
    }

    if (pthread_cond_init(&yeni->bos_degil, &kosul_ozellik) != 0) {
        pthread_cond_destroy(&yeni->dolu_degil);
        pthread_condattr_destroy(&kosul_ozellik);
        pthread_mutex_destroy(&yeni->metrik_kilidi);
        pthread_mutex_destroy(&yeni->kilit);
        free(yeni->veriler);
        free(yeni);
        return SONUC_HATA;
    }

    pthread_condattr_destroy(&kosul_ozellik);

    liste->tamponlar[liste->sayisi] = yeni;
    liste->sayisi++;
    return liste->sayisi - 1;
}

int tampon_listesi_yapilandirmadan_kur(TamponListesi *liste, const Yapilandirma *yap) {
    int i;

    if (liste == NULL || yap == NULL || yap->tampon_sayisi <= 0) {
        return SONUC_HATA;
    }

    if (tampon_listesi_baslat(liste, yap->tampon_sayisi) != SONUC_BASARILI) {
        return SONUC_HATA;
    }

    liste->zit_kilit_modu = yap->zit_kilit;
    liste->kurtarma_modu = yap->kurtarma;

    for (i = 0; i < yap->tampon_sayisi; i++) {
        if (tampon_listesi_ekle(liste, yap->tamponlar[i].ad,
                                yap->tamponlar[i].kapasite) < 0) {
            tampon_listesi_yok_et(liste);
            return SONUC_HATA;
        }
    }

    return SONUC_BASARILI;
}

void tampon_listesi_uyandir_hepsi(TamponListesi *liste) {
    int i;

    if (liste == NULL || liste->tamponlar == NULL) {
        return;
    }

    for (i = 0; i < liste->sayisi; i++) {
        Tampon *tampon = liste->tamponlar[i];
        int kilit_alindi;

        if (tampon == NULL) {
            continue;
        }

        /* Kilitlenme durumunda ana is parcaciginin takilmamasi icin trylock kullan */
        kilit_alindi = (pthread_mutex_trylock(&tampon->kilit) == 0);
        pthread_cond_broadcast(&tampon->dolu_degil);
        pthread_cond_broadcast(&tampon->bos_degil);
        if (kilit_alindi) {
            pthread_mutex_unlock(&tampon->kilit);
        }
    }
}

void tampon_listesi_yok_et(TamponListesi *liste) {
    int i;

    if (liste == NULL) {
        return;
    }

    if (liste->tamponlar != NULL) {
        for (i = 0; i < liste->sayisi; i++) {
            tampon_tek_yok_et(liste->tamponlar[i]);
            liste->tamponlar[i] = NULL;
        }
        free(liste->tamponlar);
        liste->tamponlar = NULL;
    }

    liste->sayisi = 0;
    liste->kapasite = 0;
}

/*
 * metrik_kilidi bir yaprak kilittir; baska kilit beklenmez.
 * Boylece tampon->kilit kilitlenme nedeniyle alinamasa bile bekleme ve
 * cekisme sayaclari guvenli bicimde guncellenebilir.
 */
void tampon_kilit_bekleme_kaydet(Tampon *tampon, double bekleme_ms) {
    if (tampon == NULL) {
        return;
    }

    if (bekleme_ms < 0.0) {
        bekleme_ms = 0.0;
    }

    if (pthread_mutex_lock(&tampon->metrik_kilidi) == 0) {
        tampon->kilit_cekisme_sayisi++;
        tampon->toplam_kilit_bekleme_ms += bekleme_ms;
        (void)pthread_mutex_unlock(&tampon->metrik_kilidi);
    }
}

int tampon_kilit_birak(Tampon *tampon) {
    if (tampon == NULL) {
        return SONUC_HATA;
    }

    atomic_store_explicit(&tampon->sahip_is_parcacigi, -1, memory_order_release);
    if (pthread_mutex_unlock(&tampon->kilit) != 0) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

int tampon_ekle_kilitsiz(Tampon *tampon, int deger) {
    if (tampon == NULL || tampon->veriler == NULL || tampon->kapasite <= 0) {
        return SONUC_HATA;
    }

    if (tampon->sayac >= tampon->kapasite) {
        return SONUC_DOLU;
    }

    if (tampon->yazma_indis < 0 || tampon->yazma_indis >= tampon->kapasite) {
        return SONUC_HATA;
    }

    tampon->veriler[tampon->yazma_indis] = deger;
    tampon->yazma_indis = (tampon->yazma_indis + 1) % tampon->kapasite;
    tampon->sayac++;
    tampon->toplam_uretilen++;

    return SONUC_BASARILI;
}

int tampon_cikar_kilitsiz(Tampon *tampon, int *deger_cikti) {
    if (tampon == NULL || tampon->veriler == NULL || deger_cikti == NULL ||
        tampon->kapasite <= 0) {
        return SONUC_HATA;
    }

    if (tampon->sayac <= 0) {
        return SONUC_BOS;
    }

    if (tampon->okuma_indis < 0 || tampon->okuma_indis >= tampon->kapasite) {
        return SONUC_HATA;
    }

    *deger_cikti = tampon->veriler[tampon->okuma_indis];
    tampon->okuma_indis = (tampon->okuma_indis + 1) % tampon->kapasite;
    tampon->sayac--;
    tampon->toplam_tuketilen++;

    return SONUC_BASARILI;
}

/* ============================================================================
 * Bekleme Kaydi Yardimcilari
 * ============================================================================ */

/* Kilitlenme izleme kaydini kimlik ve ad bilgileriyle ilklendirir */
void bekleme_kaydi_ilklendir(BeklemeKaydi *kayit,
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
    kayit->bloke_mi = BLOKE_YOK;
    kayit->kaynak_tampon_indis = tanim->kaynak_tampon_indis;
    kayit->hedef_tampon_indis = tanim->hedef_tampon_indis;
    kayit->kurban_mi = 0;

    if (kilit != NULL) {
        (void)pthread_mutex_unlock(kilit);
    }
}

/* Kilitlenme izleme kaydinin anlik tutulan/beklenen tampon durumunu gunceller */
void bekleme_kaydi_guncelle(BeklemeKaydi *kayit,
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
    kayit->bloke_mi = bloke_mi;
    kayit->bekleme_baslangic_ms = (bloke_mi != 0) ? zaman_simdi_ms() : 0.0;

    if (kilit != NULL) {
        (void)pthread_mutex_unlock(kilit);
    }
}

/* Kurban isaretini oku-ve-sifirla biciminde tek kritik bolgede alir */
int bekleme_kaydi_kurban_al(BeklemeKaydi *kayit, pthread_mutex_t *kilit) {
    int kurban;

    if (kayit == NULL) {
        return 0;
    }

    if (kilit != NULL && pthread_mutex_lock(kilit) != 0) {
        return 0;
    }

    kurban = kayit->kurban_mi;
    kayit->kurban_mi = 0;

    if (kilit != NULL) {
        (void)pthread_mutex_unlock(kilit);
    }

    return kurban;
}

/* ============================================================================
 * Yapilandirma (.cfg) Ayristirici Fonksiyonlari
 * ============================================================================ */

void yapilandirma_baslat(Yapilandirma *yap) {
    if (yap == NULL) {
        return;
    }

    memset(yap, 0, sizeof(Yapilandirma));
}

void yapilandirma_yok_et(Yapilandirma *yap) {
    if (yap == NULL) {
        return;
    }

    free(yap->tamponlar);
    free(yap->is_parcaciklari);
    memset(yap, 0, sizeof(Yapilandirma));
}

/* Yapilandirma icinde tampon adini arar; bulunamazsa -1 doner */
static int yap_tampon_bul(const Yapilandirma *yap, const char *ad) {
    int i;

    if (yap == NULL || ad == NULL) {
        return SONUC_HATA;
    }

    for (i = 0; i < yap->tampon_sayisi; i++) {
        if (strcmp(yap->tamponlar[i].ad, ad) == 0) {
            return i;
        }
    }

    return SONUC_HATA;
}

/* Yapilandirmaya yeni tampon tanimi ekler */
static int yap_tampon_ekle(Yapilandirma *yap, const char *ad, int kapasite) {
    if (yap == NULL || !ad_gecerli_mi(ad)) {
        return SONUC_HATA;
    }

    if (kapasite <= 0 || kapasite > MAKS_TAMPON_KAPASITE) {
        return SONUC_HATA;
    }

    if (yap_tampon_bul(yap, ad) >= 0) {
        return SONUC_HATA;
    }

    if (yap->tampon_sayisi >= yap->tampon_kapasite) {
        int yeni_kapasite = (yap->tampon_kapasite > 0) ? (yap->tampon_kapasite * 2) : 4;
        TamponTanimi *yeni = (TamponTanimi *)realloc(yap->tamponlar,
                                                     (size_t)yeni_kapasite * sizeof(TamponTanimi));
        if (yeni == NULL) {
            return SONUC_HATA;
        }
        yap->tamponlar = yeni;
        yap->tampon_kapasite = yeni_kapasite;
    }

    metin_kopyala(yap->tamponlar[yap->tampon_sayisi].ad, AD_UZUNLUK, ad);
    yap->tamponlar[yap->tampon_sayisi].kapasite = kapasite;
    yap->tampon_sayisi++;
    return SONUC_BASARILI;
}

/* Is parcacigini ada gore bulur; yoksa belirtilen rolle olusturur */
static IsParcacigiTanimi *yap_is_parcacigi_bul_veya_ekle(Yapilandirma *yap,
                                                         const char *ad,
                                                         IsParcacigiRolu rol) {
    int i;
    IsParcacigiTanimi *hedef;

    if (yap == NULL || !ad_gecerli_mi(ad)) {
        return NULL;
    }

    for (i = 0; i < yap->is_parcacigi_sayisi; i++) {
        if (strcmp(yap->is_parcaciklari[i].ad, ad) == 0) {
            if (yap->is_parcaciklari[i].rol != rol) {
                return NULL;
            }
            return &yap->is_parcaciklari[i];
        }
    }

    if (yap->is_parcacigi_sayisi >= yap->is_parcacigi_kapasite) {
        int yeni_kapasite = (yap->is_parcacigi_kapasite > 0)
                                ? (yap->is_parcacigi_kapasite * 2)
                                : 8;
        IsParcacigiTanimi *yeni = (IsParcacigiTanimi *)realloc(
            yap->is_parcaciklari,
            (size_t)yeni_kapasite * sizeof(IsParcacigiTanimi));
        if (yeni == NULL) {
            return NULL;
        }
        yap->is_parcaciklari = yeni;
        yap->is_parcacigi_kapasite = yeni_kapasite;
    }

    hedef = &yap->is_parcaciklari[yap->is_parcacigi_sayisi];
    memset(hedef, 0, sizeof(IsParcacigiTanimi));
    hedef->kimlik = yap->is_parcacigi_sayisi;
    metin_kopyala(hedef->ad, sizeof(hedef->ad), ad);
    hedef->rol = rol;
    hedef->kaynak_tampon_indis = -1;
    hedef->hedef_tampon_indis = -1;
    hedef->aralik_ms = VARSAYILAN_ARALIK_MS;
    hedef->aralik_tanimli = 0;
    hedef->zincir_mi = 0;

    yap->is_parcacigi_sayisi++;
    if (rol == ROL_URETICI) {
        yap->uretici_sayisi++;
    } else {
        yap->tuketici_sayisi++;
    }

    return hedef;
}

/* Adin uretici (P...) mi yoksa tuketici (C...) mi oldugunu kontrol eder */
static int uretici_adi_mi(const char *ad) {
    return (ad != NULL && ad[0] == 'P' && ad[1] != '\0');
}

static int tuketici_adi_mi(const char *ad) {
    return (ad != NULL && ad[0] == 'C' && ad[1] != '\0');
}

/* Tek bir .cfg satirini ayristirir */
static int cfg_satir_ayristir(Yapilandirma *yap, char *satir, int satir_no) {
    char *acik_parantez;
    char *ok_ilk;
    char *iki_nokta;

    if (yap == NULL || satir == NULL) {
        return SONUC_HATA;
    }

    yorum_temizle(satir);
    bosluk_kirp(satir);

    if (satir[0] == '\0') {
        return SONUC_BASARILI;
    }

    /* 1) Tampon tanimi: A[22] veya B[12] */
    acik_parantez = strchr(satir, '[');
    if (acik_parantez != NULL) {
        char *kapali_parantez = strchr(acik_parantez + 1, ']');
        char *kapasite_str;
        int kapasite = 0;

        if (kapali_parantez == NULL || *(kapali_parantez + 1) != '\0') {
            fprintf(stderr, "[HATA] Satir %d: Gecersiz tampon sozdizimi: '%s'\n",
                    satir_no, satir);
            return SONUC_HATA;
        }

        *acik_parantez = '\0';
        *kapali_parantez = '\0';
        bosluk_kirp(satir);
        kapasite_str = bosluk_kirp(acik_parantez + 1);

        if (!ad_gecerli_mi(satir) || tamsayi_ayristir(kapasite_str, &kapasite) != SONUC_BASARILI ||
            kapasite <= 0 || kapasite > MAKS_TAMPON_KAPASITE) {
            fprintf(stderr, "[HATA] Satir %d: Gecersiz tampon adi veya kapasitesi.\n", satir_no);
            return SONUC_HATA;
        }

        if (yap_tampon_ekle(yap, satir, kapasite) != SONUC_BASARILI) {
            fprintf(stderr, "[HATA] Satir %d: Tampon '%s' eklenemedi (yinelenen veya bellek hatasi).\n",
                    satir_no, satir);
            return SONUC_HATA;
        }

        return SONUC_BASARILI;
    }

    /* 2) Baglanti veya zincir tanimi: P1>A, A>C1 veya B>C3>A */
    ok_ilk = strchr(satir, '>');
    if (ok_ilk != NULL) {
        char *ok_ikinci = strchr(ok_ilk + 1, '>');
        char *parca1;
        char *parca2;

        *ok_ilk = '\0';
        parca1 = bosluk_kirp(satir);

        if (ok_ikinci == NULL) {
            /* Iki parcali baglanti: P1>A veya A>C1 */
            parca2 = bosluk_kirp(ok_ilk + 1);
            if (!ad_gecerli_mi(parca1) || !ad_gecerli_mi(parca2)) {
                fprintf(stderr, "[HATA] Satir %d: Gecersiz baglanti tanimi.\n", satir_no);
                return SONUC_HATA;
            }

            if (uretici_adi_mi(parca1)) {
                IsParcacigiTanimi *uretici =
                    yap_is_parcacigi_bul_veya_ekle(yap, parca1, ROL_URETICI);
                if (uretici == NULL) {
                    fprintf(stderr, "[HATA] Satir %d: Uretici '%s' eklenemedi.\n",
                            satir_no, parca1);
                    return SONUC_HATA;
                }
                if (uretici->hedef_tampon_ad[0] != '\0') {
                    fprintf(stderr, "[HATA] Satir %d: Uretici '%s' icin birden fazla hedef tanimlandi.\n",
                            satir_no, parca1);
                    return SONUC_HATA;
                }
                metin_kopyala(uretici->hedef_tampon_ad, sizeof(uretici->hedef_tampon_ad), parca2);
                return SONUC_BASARILI;
            }

            if (tuketici_adi_mi(parca2)) {
                IsParcacigiTanimi *tuketici =
                    yap_is_parcacigi_bul_veya_ekle(yap, parca2, ROL_TUKETICI);
                if (tuketici == NULL) {
                    fprintf(stderr, "[HATA] Satir %d: Tuketici '%s' eklenemedi.\n",
                            satir_no, parca2);
                    return SONUC_HATA;
                }
                if (tuketici->kaynak_tampon_ad[0] != '\0') {
                    fprintf(stderr, "[HATA] Satir %d: Tuketici '%s' icin birden fazla kaynak tanimlandi.\n",
                            satir_no, parca2);
                    return SONUC_HATA;
                }
                metin_kopyala(tuketici->kaynak_tampon_ad, sizeof(tuketici->kaynak_tampon_ad), parca1);
                tuketici->zincir_mi = 0;
                return SONUC_BASARILI;
            }

            fprintf(stderr, "[HATA] Satir %d: Baglantida gecerli P.../C... is parcacigi bulunamadi.\n",
                    satir_no);
            return SONUC_HATA;
        } else {
            /* Uc parcali zincir: B>C3>A */
            char *parca3;
            IsParcacigiTanimi *tuketici;

            if (strchr(ok_ikinci + 1, '>') != NULL) {
                fprintf(stderr, "[HATA] Satir %d: Desteklenmeyen zincir uzunlugu.\n", satir_no);
                return SONUC_HATA;
            }

            *ok_ikinci = '\0';
            parca2 = bosluk_kirp(ok_ilk + 1);
            parca3 = bosluk_kirp(ok_ikinci + 1);

            if (!ad_gecerli_mi(parca1) || !ad_gecerli_mi(parca2) || !ad_gecerli_mi(parca3) ||
                !tuketici_adi_mi(parca2)) {
                fprintf(stderr, "[HATA] Satir %d: Gecersiz zincir tanimi (beklenen: Kaynak>C...>Hedef).\n",
                        satir_no);
                return SONUC_HATA;
            }

            tuketici = yap_is_parcacigi_bul_veya_ekle(yap, parca2, ROL_TUKETICI);
            if (tuketici == NULL) {
                fprintf(stderr, "[HATA] Satir %d: Zincir tuketicisi '%s' eklenemedi.\n",
                        satir_no, parca2);
                return SONUC_HATA;
            }
            if (tuketici->kaynak_tampon_ad[0] != '\0' || tuketici->hedef_tampon_ad[0] != '\0') {
                fprintf(stderr, "[HATA] Satir %d: Tuketici '%s' zaten bagli.\n",
                        satir_no, parca2);
                return SONUC_HATA;
            }

            metin_kopyala(tuketici->kaynak_tampon_ad, sizeof(tuketici->kaynak_tampon_ad), parca1);
            metin_kopyala(tuketici->hedef_tampon_ad, sizeof(tuketici->hedef_tampon_ad), parca3);
            tuketici->zincir_mi = 1;
            return SONUC_BASARILI;
        }
    }

    /* 3) Sure veya aralik tanimi: t:60, P1:2, C1:2 */
    iki_nokta = strchr(satir, ':');
    if (iki_nokta != NULL) {
        char *sol;
        char *sag;
        int deger = 0;

        if (strchr(iki_nokta + 1, ':') != NULL) {
            fprintf(stderr, "[HATA] Satir %d: Gecersiz ':' kullanimi.\n", satir_no);
            return SONUC_HATA;
        }

        *iki_nokta = '\0';
        sol = bosluk_kirp(satir);
        sag = bosluk_kirp(iki_nokta + 1);

        if (tamsayi_ayristir(sag, &deger) != SONUC_BASARILI) {
            fprintf(stderr, "[HATA] Satir %d: Gecersiz sayisal deger: '%s'\n", satir_no, sag);
            return SONUC_HATA;
        }

        if (strcmp(sol, "t") == 0) {
            if (deger <= 0) {
                fprintf(stderr, "[HATA] Satir %d: Calisma suresi (t) pozitif olmalidir.\n",
                        satir_no);
                return SONUC_HATA;
            }
            if (yap->sure_sn > 0) {
                fprintf(stderr, "[HATA] Satir %d: Calisma suresi (t) birden fazla kez tanimlandi.\n",
                        satir_no);
                return SONUC_HATA;
            }
            yap->sure_sn = deger;
            return SONUC_BASARILI;
        }

        /* Istege bagli deney anahtarlari: zit_kilit:0|1 ve kurtarma:0|1 */
        if (strcmp(sol, "zit_kilit") == 0 || strcmp(sol, "kurtarma") == 0) {
            if (deger != 0 && deger != 1) {
                fprintf(stderr, "[HATA] Satir %d: '%s' yalnizca 0 veya 1 olabilir.\n",
                        satir_no, sol);
                return SONUC_HATA;
            }
            if (sol[0] == 'z') {
                yap->zit_kilit = deger;
            } else {
                yap->kurtarma = deger;
            }
            return SONUC_BASARILI;
        }

        if (deger < 0) {
            fprintf(stderr, "[HATA] Satir %d: Aralik degeri negatif olamaz (%s:%d).\n",
                    satir_no, sol, deger);
            return SONUC_HATA;
        }

        if (uretici_adi_mi(sol)) {
            IsParcacigiTanimi *uretici =
                yap_is_parcacigi_bul_veya_ekle(yap, sol, ROL_URETICI);
            if (uretici == NULL) {
                fprintf(stderr, "[HATA] Satir %d: Uretici '%s' icin aralik atanamadi.\n",
                        satir_no, sol);
                return SONUC_HATA;
            }
            if (uretici->aralik_tanimli) {
                fprintf(stderr, "[HATA] Satir %d: Uretici '%s' araligi birden fazla kez tanimlandi.\n",
                        satir_no, sol);
                return SONUC_HATA;
            }
            uretici->aralik_ms = deger;
            uretici->aralik_tanimli = 1;
            return SONUC_BASARILI;
        }

        if (tuketici_adi_mi(sol)) {
            IsParcacigiTanimi *tuketici =
                yap_is_parcacigi_bul_veya_ekle(yap, sol, ROL_TUKETICI);
            if (tuketici == NULL) {
                fprintf(stderr, "[HATA] Satir %d: Tuketici '%s' icin aralik atanamadi.\n",
                        satir_no, sol);
                return SONUC_HATA;
            }
            if (tuketici->aralik_tanimli) {
                fprintf(stderr, "[HATA] Satir %d: Tuketici '%s' araligi birden fazla kez tanimlandi.\n",
                        satir_no, sol);
                return SONUC_HATA;
            }
            tuketici->aralik_ms = deger;
            tuketici->aralik_tanimli = 1;
            return SONUC_BASARILI;
        }

        fprintf(stderr, "[HATA] Satir %d: Bilinmeyen parametre anahtari: '%s'\n",
                satir_no, sol);
        return SONUC_HATA;
    }

    fprintf(stderr, "[HATA] Satir %d: Tanimlanamayan yapilandirma satiri: '%s'\n",
            satir_no, satir);
    return SONUC_HATA;
}

/* Okunan yapilandirmadaki tum tampon referanslarini ve kisitlari dogrular */
static int yapilandirma_dogrula(Yapilandirma *yap) {
    int i;

    if (yap == NULL) {
        return SONUC_HATA;
    }

    if (yap->tampon_sayisi <= 0) {
        fprintf(stderr, "[HATA] Yapilandirma dosyasinda en az 1 tampon tanimlanmalidir.\n");
        return SONUC_HATA;
    }

    if (yap->sure_sn <= 0) {
        fprintf(stderr, "[HATA] Gecerli bir calisma suresi (t:<saniye>) tanimlanmalidir.\n");
        return SONUC_HATA;
    }

    if (yap->is_parcacigi_sayisi < MIN_IS_PARCACIGI) {
        fprintf(stderr, "[HATA] En az %d is parcacigi gereklidir (bulunan: %d).\n",
                MIN_IS_PARCACIGI, yap->is_parcacigi_sayisi);
        return SONUC_HATA;
    }

    for (i = 0; i < yap->is_parcacigi_sayisi; i++) {
        IsParcacigiTanimi *ip = &yap->is_parcaciklari[i];

        if (ip->rol == ROL_URETICI) {
            if (ip->hedef_tampon_ad[0] == '\0') {
                fprintf(stderr, "[HATA] Uretici '%s' herhangi bir tampona baglanmamis.\n", ip->ad);
                return SONUC_HATA;
            }
            ip->hedef_tampon_indis = yap_tampon_bul(yap, ip->hedef_tampon_ad);
            if (ip->hedef_tampon_indis < 0) {
                fprintf(stderr, "[HATA] Uretici '%s' tanimsiz '%s' tamponuna bagli.\n",
                        ip->ad, ip->hedef_tampon_ad);
                return SONUC_HATA;
            }
        } else {
            if (ip->kaynak_tampon_ad[0] == '\0') {
                fprintf(stderr, "[HATA] Tuketici '%s' herhangi bir kaynak tampona baglanmamis.\n",
                        ip->ad);
                return SONUC_HATA;
            }
            ip->kaynak_tampon_indis = yap_tampon_bul(yap, ip->kaynak_tampon_ad);
            if (ip->kaynak_tampon_indis < 0) {
                fprintf(stderr, "[HATA] Tuketici '%s' tanimsiz kaynak '%s' tamponuna bagli.\n",
                        ip->ad, ip->kaynak_tampon_ad);
                return SONUC_HATA;
            }

            if (ip->zincir_mi) {
                if (ip->hedef_tampon_ad[0] == '\0') {
                    fprintf(stderr, "[HATA] Zincir tuketicisi '%s' icin hedef tampon eksik.\n",
                            ip->ad);
                    return SONUC_HATA;
                }
                ip->hedef_tampon_indis = yap_tampon_bul(yap, ip->hedef_tampon_ad);
                if (ip->hedef_tampon_indis < 0) {
                    fprintf(stderr, "[HATA] Zincir tuketicisi '%s' tanimsiz hedef '%s' tamponuna bagli.\n",
                            ip->ad, ip->hedef_tampon_ad);
                    return SONUC_HATA;
                }
            }
        }
    }

    return SONUC_BASARILI;
}

int yapilandirma_yukle(const char *dosya_yolu, Yapilandirma *yap) {
    FILE *dosya;
    char satir[SATIR_UZUNLUK];
    int satir_no = 0;

    if (dosya_yolu == NULL || dosya_yolu[0] == '\0' || yap == NULL) {
        return SONUC_HATA;
    }

    yapilandirma_baslat(yap);

    dosya = fopen(dosya_yolu, "r");
    if (dosya == NULL) {
        fprintf(stderr, "[HATA] Yapilandirma dosyasi acilamadi: '%s' (%s)\n",
                dosya_yolu, strerror(errno));
        return SONUC_HATA;
    }

    metin_kopyala(yap->kaynak_dosya, sizeof(yap->kaynak_dosya), dosya_yolu);
    deney_adi_cikar(dosya_yolu, yap->deney_adi, sizeof(yap->deney_adi));

    while (fgets(satir, (int)sizeof(satir), dosya) != NULL) {
        satir_no++;
        /* Tamponu dolduran ve '\n' ile bitmeyen fiziksel satirlari bolmeden reddet */
        if (strchr(satir, '\n') == NULL && !feof(dosya)) {
            fprintf(stderr, "[HATA] Satir %d: Satir uzunlugu izin verilen siniri (%d) asti.\n",
                    satir_no, (int)sizeof(satir) - 1);
            fclose(dosya);
            yapilandirma_yok_et(yap);
            return SONUC_HATA;
        }
        if (cfg_satir_ayristir(yap, satir, satir_no) != SONUC_BASARILI) {
            fclose(dosya);
            yapilandirma_yok_et(yap);
            return SONUC_HATA;
        }
    }

    if (ferror(dosya)) {
        fprintf(stderr, "[HATA] Yapilandirma dosyasi okunurken hata olustu: '%s'\n", dosya_yolu);
        fclose(dosya);
        yapilandirma_yok_et(yap);
        return SONUC_HATA;
    }

    fclose(dosya);

    if (yapilandirma_dogrula(yap) != SONUC_BASARILI) {
        yapilandirma_yok_et(yap);
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

void yapilandirma_yazdir(const Yapilandirma *yap) {
    int i;

    if (yap == NULL) {
        return;
    }

    printf("============================================================\n");
    printf("Yapilandirma Ozeti : %s\n", yap->deney_adi);
    printf("Kaynak Dosya       : %s\n", yap->kaynak_dosya);
    printf("Calisma Suresi     : %d saniye\n", yap->sure_sn);
    printf("Zit Kilit Modu     : %s\n", yap->zit_kilit ? "acik (yapay kilitlenme)" : "kapali");
    printf("Kurtarma           : %s\n", yap->kurtarma ? "acik" : "kapali");
    printf("Tampon Sayisi      : %d\n", yap->tampon_sayisi);
    for (i = 0; i < yap->tampon_sayisi; i++) {
        printf("  - Tampon %s[%d]\n", yap->tamponlar[i].ad, yap->tamponlar[i].kapasite);
    }
    printf("Is Parcaciklari    : %d (Uretici: %d, Tuketici: %d)\n",
           yap->is_parcacigi_sayisi, yap->uretici_sayisi, yap->tuketici_sayisi);
    for (i = 0; i < yap->is_parcacigi_sayisi; i++) {
        const IsParcacigiTanimi *ip = &yap->is_parcaciklari[i];
        if (ip->rol == ROL_URETICI) {
            printf("  - %s > %s (%d ms)\n", ip->ad, ip->hedef_tampon_ad, ip->aralik_ms);
        } else if (ip->zincir_mi) {
            printf("  - %s > %s > %s (%d ms)\n",
                   ip->kaynak_tampon_ad, ip->ad, ip->hedef_tampon_ad, ip->aralik_ms);
        } else {
            printf("  - %s > %s (%d ms)\n", ip->kaynak_tampon_ad, ip->ad, ip->aralik_ms);
        }
    }
    printf("============================================================\n");
}

/* ============================================================================
 * Thread-Safe Loglama Fonksiyonlari
 * ============================================================================ */

const char *log_olay_adi(LogOlayTuru tur) {
    switch (tur) {
        case LOG_BILGI:         return "BILGI";
        case LOG_URETIM:        return "URETIM";
        case LOG_TUKETIM:       return "TUKETIM";
        case LOG_KILIT_ALMA:    return "KILIT_ALMA";
        case LOG_KILIT_BIRAKMA: return "KILIT_BIRAKMA";
        case LOG_BEKLEME:       return "BEKLEME";
        case LOG_KILITLENME:    return "KILITLENME";
        case LOG_KURTARMA:      return "KURTARMA";
        case LOG_HATA:          return "HATA";
        default:                return "BILINMEYEN";
    }
}

int log_baslat(LogYoneticisi *log, const char *dosya_yolu, int ekrana_yaz) {
    if (log == NULL || dosya_yolu == NULL || dosya_yolu[0] == '\0') {
        return SONUC_HATA;
    }

    memset(log, 0, sizeof(LogYoneticisi));

    if (ust_dizin_olustur(dosya_yolu) != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] Log dizini olusturulamadi: '%s'\n", dosya_yolu);
        return SONUC_HATA;
    }

    log->dosya = fopen(dosya_yolu, "w");
    if (log->dosya == NULL) {
        fprintf(stderr, "[HATA] Log dosyasi acilamadi: '%s' (%s)\n",
                dosya_yolu, strerror(errno));
        return SONUC_HATA;
    }

    if (pthread_mutex_init(&log->kilit, NULL) != 0) {
        fclose(log->dosya);
        log->dosya = NULL;
        return SONUC_HATA;
    }

    metin_kopyala(log->dosya_yolu, sizeof(log->dosya_yolu), dosya_yolu);
    log->ekrana_yaz = (ekrana_yaz != 0) ? 1 : 0;
    log->baslangic_sn = zaman_simdi_sn();
    log->baslatildi = 1;

    return SONUC_BASARILI;
}

void log_yaz(LogYoneticisi *log, LogOlayTuru tur, const char *kaynak,
             const char *bicim, ...) {
    char mesaj[MESAJ_UZUNLUK];
    char zaman_metni[32];
    struct timespec duvar_saati;
    struct tm yerel_zaman;
    double gecen_sn;
    const char *kaynak_ad;
    const char *olay_ad;
    va_list argumanlar;

    if (log == NULL || !log->baslatildi || bicim == NULL) {
        return;
    }

    va_start(argumanlar, bicim);
    vsnprintf(mesaj, sizeof(mesaj), bicim, argumanlar);
    va_end(argumanlar);

    /* Duvar saati (HH:MM:SS.mmm) ve monotonic gecen sureyi hazirla */
    if (clock_gettime(CLOCK_REALTIME, &duvar_saati) == 0 &&
        localtime_r(&duvar_saati.tv_sec, &yerel_zaman) != NULL) {
        long ms = duvar_saati.tv_nsec / 1000000L;
        snprintf(zaman_metni, sizeof(zaman_metni), "%02d:%02d:%02d.%03ld",
                 yerel_zaman.tm_hour, yerel_zaman.tm_min, yerel_zaman.tm_sec, ms);
    } else {
        snprintf(zaman_metni, sizeof(zaman_metni), "00:00:00.000");
    }

    gecen_sn = zaman_simdi_sn() - log->baslangic_sn;
    if (gecen_sn < 0.0) {
        gecen_sn = 0.0;
    }

    kaynak_ad = (kaynak != NULL && kaynak[0] != '\0') ? kaynak : "SISTEM";
    olay_ad = log_olay_adi(tur);

    if (pthread_mutex_lock(&log->kilit) != 0) {
        return;
    }

    if (log->dosya != NULL) {
        fprintf(log->dosya, "[%s | +%07.3fs] [%-13s] [%-8s] %s\n",
                zaman_metni, gecen_sn, olay_ad, kaynak_ad, mesaj);
        if (tur == LOG_KILITLENME || tur == LOG_HATA || tur == LOG_BILGI) {
            fflush(log->dosya);
        }
    }

    if (log->ekrana_yaz || tur == LOG_KILITLENME || tur == LOG_HATA) {
        FILE *cikis = (tur == LOG_HATA) ? stderr : stdout;
        fprintf(cikis, "[%s | +%07.3fs] [%-13s] [%-8s] %s\n",
                zaman_metni, gecen_sn, olay_ad, kaynak_ad, mesaj);
        fflush(cikis);
    }

    pthread_mutex_unlock(&log->kilit);
}

void log_kapat(LogYoneticisi *log) {
    if (log == NULL || !log->baslatildi) {
        return;
    }

    if (pthread_mutex_lock(&log->kilit) == 0) {
        if (log->dosya != NULL) {
            fflush(log->dosya);
            fclose(log->dosya);
            log->dosya = NULL;
        }
        log->baslatildi = 0;
        pthread_mutex_unlock(&log->kilit);
    }

    (void)pthread_mutex_destroy(&log->kilit);
}

/* ============================================================================
 * Metrik Hesaplama ve CSV Yazici Fonksiyonlari
 * ============================================================================ */

void metrik_ozeti_hesapla(PerformansOzeti *ozet) {
    if (ozet == NULL) {
        return;
    }

    /* Sifira bolme kontrolleri ile turetilmis metrikleri hesapla */
    if (ozet->gecen_sure_sn > 0.0) {
        ozet->uretim_verimi_sn = (double)ozet->toplam_uretilen / ozet->gecen_sure_sn;
        ozet->tuketim_verimi_sn = (double)ozet->toplam_tuketilen / ozet->gecen_sure_sn;
        ozet->kilitlenme_sikligi_sn = (double)ozet->kilitlenme_sayisi / ozet->gecen_sure_sn;
        ozet->kilitlenme_sikligi_dk =
            ((double)ozet->kilitlenme_sayisi / ozet->gecen_sure_sn) * 60.0;
        ozet->cpu_kullanimi_yuzde = (ozet->cpu_suresi_sn / ozet->gecen_sure_sn) * 100.0;
    } else {
        ozet->uretim_verimi_sn = 0.0;
        ozet->tuketim_verimi_sn = 0.0;
        ozet->kilitlenme_sikligi_sn = 0.0;
        ozet->kilitlenme_sikligi_dk = 0.0;
        ozet->cpu_kullanimi_yuzde = 0.0;
    }

    if (ozet->toplam_bekleme_sayisi > 0UL) {
        ozet->ortalama_bekleme_ms =
            ozet->toplam_bekleme_ms / (double)ozet->toplam_bekleme_sayisi;
    } else {
        ozet->ortalama_bekleme_ms = 0.0;
    }
}

int metrik_ozeti_topla(const TamponListesi *liste, const char *deney_adi,
                       double gecen_sure_sn, unsigned long kilitlenme_sayisi,
                       int bloke_is_parcacigi_sayisi, PerformansOzeti *ozet) {
    int i;

    if (liste == NULL || ozet == NULL) {
        return SONUC_HATA;
    }

    memset(ozet, 0, sizeof(PerformansOzeti));

    if (deney_adi != NULL && deney_adi[0] != '\0') {
        metin_kopyala(ozet->deney_adi, sizeof(ozet->deney_adi), deney_adi);
    } else {
        metin_kopyala(ozet->deney_adi, sizeof(ozet->deney_adi), "bilinmeyen_deney");
    }

    ozet->gecen_sure_sn = (gecen_sure_sn > 0.0) ? gecen_sure_sn : 0.0;
    ozet->kilitlenme_sayisi = kilitlenme_sayisi;
    ozet->bloke_is_parcacigi_sayisi = (bloke_is_parcacigi_sayisi > 0)
                                          ? bloke_is_parcacigi_sayisi
                                          : 0;

    for (i = 0; i < liste->sayisi; i++) {
        Tampon *tampon = liste->tamponlar[i];
        int kilit_alindi;
        unsigned long anlik_cekisme = 0UL;
        double anlik_kilit_bekleme_ms = 0.0;

        if (tampon == NULL) {
            continue;
        }

        /* Kilitlenme durumunda ana is parcaciginin takilmamasi icin trylock kullan */
        kilit_alindi = (pthread_mutex_trylock(&tampon->kilit) == 0);

        ozet->toplam_uretilen += tampon->toplam_uretilen;
        ozet->toplam_tuketilen += tampon->toplam_tuketilen;
        ozet->toplam_kilit_alma += atomic_load_explicit(&tampon->kilit_alma_sayisi,
                                                        memory_order_relaxed);
        ozet->toplam_bekleme_sayisi += tampon->uretici_bekleme_sayisi +
                                       tampon->tuketici_bekleme_sayisi;
        ozet->toplam_bekleme_ms += tampon->toplam_kosul_bekleme_ms;
        ozet->toplam_bloke_suresi_ms += tampon->toplam_kosul_bekleme_ms;

        if (kilit_alindi) {
            pthread_mutex_unlock(&tampon->kilit);
        }

        /* Yaprak kilit sirasini korumak icin metrik_kilidi ayri olarak alinir */
        if (pthread_mutex_lock(&tampon->metrik_kilidi) == 0) {
            anlik_cekisme = tampon->kilit_cekisme_sayisi;
            anlik_kilit_bekleme_ms = tampon->toplam_kilit_bekleme_ms;
            (void)pthread_mutex_unlock(&tampon->metrik_kilidi);
        }

        ozet->toplam_kilit_cekisme += anlik_cekisme;
        ozet->toplam_bekleme_sayisi += anlik_cekisme;
        ozet->toplam_bekleme_ms += anlik_kilit_bekleme_ms;
        /* Kilitlenme durumunda kilit bekleyenlerin suresi de bloke suresine dahildir */
        ozet->toplam_bloke_suresi_ms += anlik_kilit_bekleme_ms;
    }

    metrik_ozeti_hesapla(ozet);
    return SONUC_BASARILI;
}

static void csv_ozet_baslik_yaz(FILE *dosya) {
    if (dosya == NULL) {
        return;
    }

    fprintf(dosya,
            "deney_adi,gecen_sure_sn,toplam_uretilen,toplam_tuketilen,"
            "uretim_verimi_sn,tuketim_verimi_sn,toplam_kilit_alma,"
            "toplam_kilit_cekisme,toplam_bekleme_sayisi,ortalama_bekleme_ms,"
            "toplam_bloke_suresi_ms,kilitlenme_sayisi,kilitlenme_sikligi_sn,"
            "kilitlenme_sikligi_dk,bloke_is_parcacigi_sayisi,cpu_kullanimi_yuzde\n");
}

static void csv_ozet_satir_yaz(FILE *dosya, const PerformansOzeti *ozet) {
    if (dosya == NULL || ozet == NULL) {
        return;
    }

    fprintf(dosya,
            "%s,%.3f,%lu,%lu,%.3f,%.3f,%lu,%lu,%lu,%.4f,%.3f,%lu,%.5f,%.3f,%d,%.3f\n",
            ozet->deney_adi,
            ozet->gecen_sure_sn,
            ozet->toplam_uretilen,
            ozet->toplam_tuketilen,
            ozet->uretim_verimi_sn,
            ozet->tuketim_verimi_sn,
            ozet->toplam_kilit_alma,
            ozet->toplam_kilit_cekisme,
            ozet->toplam_bekleme_sayisi,
            ozet->ortalama_bekleme_ms,
            ozet->toplam_bloke_suresi_ms,
            ozet->kilitlenme_sayisi,
            ozet->kilitlenme_sikligi_sn,
            ozet->kilitlenme_sikligi_dk,
            ozet->bloke_is_parcacigi_sayisi,
            ozet->cpu_kullanimi_yuzde);
}

int csv_deney_yaz(const char *dosya_yolu, const PerformansOzeti *ozet) {
    FILE *dosya;

    if (dosya_yolu == NULL || dosya_yolu[0] == '\0' || ozet == NULL) {
        return SONUC_HATA;
    }

    if (ust_dizin_olustur(dosya_yolu) != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] CSV dizini olusturulamadi: '%s'\n", dosya_yolu);
        return SONUC_HATA;
    }

    dosya = fopen(dosya_yolu, "w");
    if (dosya == NULL) {
        fprintf(stderr, "[HATA] CSV dosyasi acilamadi: '%s' (%s)\n",
                dosya_yolu, strerror(errno));
        return SONUC_HATA;
    }

    csv_ozet_baslik_yaz(dosya);
    csv_ozet_satir_yaz(dosya, ozet);

    if (fclose(dosya) != 0) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

int csv_ozet_ekle(const char *dosya_yolu, const PerformansOzeti *ozet) {
    FILE *dosya;
    struct stat bilgi;
    int baslik_gerekli = 1;

    if (dosya_yolu == NULL || dosya_yolu[0] == '\0' || ozet == NULL) {
        return SONUC_HATA;
    }

    if (ust_dizin_olustur(dosya_yolu) != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] CSV ozet dizini olusturulamadi: '%s'\n", dosya_yolu);
        return SONUC_HATA;
    }

    if (stat(dosya_yolu, &bilgi) == 0 && bilgi.st_size > 0) {
        baslik_gerekli = 0;
    }

    dosya = fopen(dosya_yolu, "a");
    if (dosya == NULL) {
        fprintf(stderr, "[HATA] CSV ozet dosyasi acilamadi: '%s' (%s)\n",
                dosya_yolu, strerror(errno));
        return SONUC_HATA;
    }

    if (baslik_gerekli) {
        csv_ozet_baslik_yaz(dosya);
    }
    csv_ozet_satir_yaz(dosya, ozet);

    if (fclose(dosya) != 0) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

int csv_tampon_detay_yaz(const char *dosya_yolu, const TamponListesi *liste,
                         double gecen_sure_sn) {
    FILE *dosya;
    int i;

    if (dosya_yolu == NULL || dosya_yolu[0] == '\0' || liste == NULL) {
        return SONUC_HATA;
    }

    if (ust_dizin_olustur(dosya_yolu) != SONUC_BASARILI) {
        fprintf(stderr, "[HATA] Tampon CSV dizini olusturulamadi: '%s'\n", dosya_yolu);
        return SONUC_HATA;
    }

    dosya = fopen(dosya_yolu, "w");
    if (dosya == NULL) {
        fprintf(stderr, "[HATA] Tampon CSV dosyasi acilamadi: '%s' (%s)\n",
                dosya_yolu, strerror(errno));
        return SONUC_HATA;
    }

    fprintf(dosya,
            "tampon_adi,kapasite,kalan_oge,toplam_uretilen,toplam_tuketilen,"
            "uretim_verimi_sn,tuketim_verimi_sn,kilit_alma_sayisi,"
            "kilit_cekisme_sayisi,uretici_bekleme_sayisi,tuketici_bekleme_sayisi,"
            "toplam_kilit_bekleme_ms,toplam_kosul_bekleme_ms\n");

    for (i = 0; i < liste->sayisi; i++) {
        Tampon *tampon = liste->tamponlar[i];
        int kilit_alindi;
        int anlik_sayac;
        unsigned long anlik_uretilen;
        unsigned long anlik_tuketilen;
        unsigned long anlik_kilit_alma;
        unsigned long anlik_uretici_bekleme;
        unsigned long anlik_tuketici_bekleme;
        double anlik_kosul_bekleme_ms;
        unsigned long anlik_cekisme = 0UL;
        double anlik_kilit_bekleme_ms = 0.0;
        double uretim_verimi = 0.0;
        double tuketim_verimi = 0.0;

        if (tampon == NULL) {
            continue;
        }

        kilit_alindi = (pthread_mutex_trylock(&tampon->kilit) == 0);

        anlik_sayac = tampon->sayac;
        anlik_uretilen = tampon->toplam_uretilen;
        anlik_tuketilen = tampon->toplam_tuketilen;
        anlik_kilit_alma = atomic_load_explicit(&tampon->kilit_alma_sayisi,
                                                memory_order_relaxed);
        anlik_uretici_bekleme = tampon->uretici_bekleme_sayisi;
        anlik_tuketici_bekleme = tampon->tuketici_bekleme_sayisi;
        anlik_kosul_bekleme_ms = tampon->toplam_kosul_bekleme_ms;

        if (gecen_sure_sn > 0.0) {
            uretim_verimi = (double)anlik_uretilen / gecen_sure_sn;
            tuketim_verimi = (double)anlik_tuketilen / gecen_sure_sn;
        }

        if (kilit_alindi) {
            pthread_mutex_unlock(&tampon->kilit);
        }

        /* Kilit cekisme ve bekleme suresi yaprak kilit altinda tutarli okunur */
        if (pthread_mutex_lock(&tampon->metrik_kilidi) == 0) {
            anlik_cekisme = tampon->kilit_cekisme_sayisi;
            anlik_kilit_bekleme_ms = tampon->toplam_kilit_bekleme_ms;
            (void)pthread_mutex_unlock(&tampon->metrik_kilidi);
        }

        fprintf(dosya,
                "%s,%d,%d,%lu,%lu,%.3f,%.3f,%lu,%lu,%lu,%lu,%.3f,%.3f\n",
                tampon->ad,
                tampon->kapasite,
                anlik_sayac,
                anlik_uretilen,
                anlik_tuketilen,
                uretim_verimi,
                tuketim_verimi,
                anlik_kilit_alma,
                anlik_cekisme,
                anlik_uretici_bekleme,
                anlik_tuketici_bekleme,
                anlik_kilit_bekleme_ms,
                anlik_kosul_bekleme_ms);
    }

    if (fclose(dosya) != 0) {
        return SONUC_HATA;
    }

    return SONUC_BASARILI;
}

void metrik_ozeti_yazdir(const PerformansOzeti *ozet) {
    if (ozet == NULL) {
        return;
    }

    printf("============================================================\n");
    printf("Performans Ozeti          : %s\n", ozet->deney_adi);
    printf("Gecen Sure                : %.3f saniye\n", ozet->gecen_sure_sn);
    printf("Toplam Uretilen Oge       : %lu (Verim: %.2f oge/sn)\n",
           ozet->toplam_uretilen, ozet->uretim_verimi_sn);
    printf("Toplam Tuketilen Oge      : %lu (Verim: %.2f oge/sn)\n",
           ozet->toplam_tuketilen, ozet->tuketim_verimi_sn);
    printf("Kilit Alma / Cekisme      : %lu / %lu\n",
           ozet->toplam_kilit_alma, ozet->toplam_kilit_cekisme);
    printf("Toplam Bekleme Sayisi     : %lu\n", ozet->toplam_bekleme_sayisi);
    printf("Ortalama Bekleme Suresi   : %.4f ms\n", ozet->ortalama_bekleme_ms);
    printf("Toplam Bloke Olma Suresi  : %.3f ms\n", ozet->toplam_bloke_suresi_ms);
    printf("Kilitlenme Sayisi/Sikligi : %lu (%.3f / dk, %.5f / sn)\n",
           ozet->kilitlenme_sayisi, ozet->kilitlenme_sikligi_dk,
           ozet->kilitlenme_sikligi_sn);
    printf("Bloke Is Parcacigi Sayisi : %d\n", ozet->bloke_is_parcacigi_sayisi);
    printf("CPU Kullanimi             : %%%.2f (tek cekirdege gore)\n",
           ozet->cpu_kullanimi_yuzde);
    printf("============================================================\n");
}
