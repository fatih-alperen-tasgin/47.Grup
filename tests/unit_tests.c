/* ============================================================================
 * tests/unit_tests.c
 * Harici paket gerektirmeyen saf C11 (<assert.h>) birim testleri:
 *   1) .cfg yapilandirma ayristirici (normal + sinir/hatali girdiler)
 *   2) Sinirli dairesel tampon ve metrik hesaplari (FIFO, sarma, sifira bolme)
 *   3) Bekleme Grafigi ve DFS dongu tespiti (dongusuz, 2/3 dugumlu, tampon dongusu, hatali)
 *
 * 2026-2027 Guz Isletim Sistemleri Donem Projesi - 47.Grup
 * ============================================================================ */

#include "utils.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GECICI_CFG_YOLU "tests/_tmp_test.cfg"
#define DONGU_METIN_BOYUT 256
#define ONDALIK_TOLERANS 1e-6

/* src/deadlock.c */
extern int bekleme_grafigi_tara(const TamponListesi *tamponlar,
                                const BeklemeKaydi *bekleme_kayitlari,
                                int kayit_sayisi,
                                pthread_mutex_t *bekleme_kilidi,
                                char *dongu_metni_cikti,
                                size_t dongu_metni_boyut,
                                int *bloke_sayisi_cikti);

/* Ek -lm baglantisi gerektirmeyen ondalik karsilastirma yardimcisi */
static int cift_esit_mi(double a, double b, double tolerans) {
    double fark = a - b;
    if (fark < 0.0) {
        fark = -fark;
    }
    return (fark <= tolerans);
}

/* Test icin gecici .cfg dosyasi yazar */
static void gecici_cfg_yaz(const char *yol, const char *icerik) {
    FILE *dosya;
    size_t uzunluk;

    assert(yol != NULL && icerik != NULL);

    dosya = fopen(yol, "w");
    assert(dosya != NULL);

    uzunluk = strlen(icerik);
    if (uzunluk > 0U) {
        assert(fwrite(icerik, 1U, uzunluk, dosya) == uzunluk);
    }
    assert(fclose(dosya) == 0);
}

/* Tek bir hatali .cfg iceriginin SONUC_HATA dondurdugunu dogrular */
static void hatali_cfg_dogrula(const char *icerik) {
    Yapilandirma yap;
    int sonuc;

    gecici_cfg_yaz(GECICI_CFG_YOLU, icerik);
    yapilandirma_baslat(&yap);
    sonuc = yapilandirma_yukle(GECICI_CFG_YOLU, &yap);
    (void)remove(GECICI_CFG_YOLU);

    assert(sonuc == SONUC_HATA);
}

/* Tek bir bekleme kaydini alanlariyla hizlica doldurur */
static void kayit_doldur(BeklemeKaydi *kayit,
                         int id,
                         const char *ad,
                         int tutulan_indis,
                         int beklenen_indis,
                         int bloke_mi) {
    assert(kayit != NULL && ad != NULL);

    memset(kayit, 0, sizeof(BeklemeKaydi));
    kayit->is_parcacigi_id = id;
    snprintf(kayit->ad, sizeof(kayit->ad), "%s", ad);
    kayit->tutulan_tampon_indis = tutulan_indis;
    kayit->beklenen_tampon_indis = beklenen_indis;
    kayit->bekleme_baslangic_ms = (bloke_mi != 0) ? 10.0 : 0.0;
    kayit->bloke_mi = bloke_mi;
    kayit->kaynak_tampon_indis = -1;
    kayit->hedef_tampon_indis = -1;
}

/* Kosul bekleyen zincir/uretici/tuketici kaydi doldurur (kilit tutmaz) */
static void baglanti_doldur(BeklemeKaydi *kayit, int id, const char *ad,
                            int kaynak_indis, int hedef_indis,
                            int beklenen_indis, int bloke_turu) {
    kayit_doldur(kayit, id, ad, -1, beklenen_indis, bloke_turu);
    kayit->kaynak_tampon_indis = kaynak_indis;
    kayit->hedef_tampon_indis = hedef_indis;
}

/* 1) .cfg yapilandirma ayristirici testleri */
static void test_yapilandirma_ayristirici(void) {
    Yapilandirma yap;
    int sonuc;
    int c2_indis = -1;
    int p1_indis = -1;
    int c1_indis = -1;
    int i;

    /* Normal senaryo: // ve # yorumlari ile zincir tanimi (B>C2>A) */
    const char *gecerli_cfg =
        "// Cift egik yorum satiri\n"
        "# Diyez yorum satiri\n"
        "\n"
        "A[8] // tampon A\n"
        "B[4] # tampon B\n"
        "t:15\n"
        "P1>A\n"
        "A>C1\n"
        "B>C2>A\n"
        "P1:5\n"
        "C1:10\n"
        "C2:7\n";

    gecici_cfg_yaz(GECICI_CFG_YOLU, gecerli_cfg);
    yapilandirma_baslat(&yap);
    sonuc = yapilandirma_yukle(GECICI_CFG_YOLU, &yap);
    (void)remove(GECICI_CFG_YOLU);

    assert(sonuc == SONUC_BASARILI);
    assert(yap.tampon_sayisi == 2);
    assert(strcmp(yap.tamponlar[0].ad, "A") == 0 && yap.tamponlar[0].kapasite == 8);
    assert(strcmp(yap.tamponlar[1].ad, "B") == 0 && yap.tamponlar[1].kapasite == 4);
    assert(yap.sure_sn == 15);
    assert(yap.is_parcacigi_sayisi == 3);
    assert(yap.uretici_sayisi == 1);
    assert(yap.tuketici_sayisi == 2);

    for (i = 0; i < yap.is_parcacigi_sayisi; i++) {
        if (strcmp(yap.is_parcaciklari[i].ad, "P1") == 0) {
            p1_indis = i;
        } else if (strcmp(yap.is_parcaciklari[i].ad, "C1") == 0) {
            c1_indis = i;
        } else if (strcmp(yap.is_parcaciklari[i].ad, "C2") == 0) {
            c2_indis = i;
        }
    }

    assert(p1_indis >= 0 && c1_indis >= 0 && c2_indis >= 0);
    assert(yap.is_parcaciklari[p1_indis].aralik_ms == 5);
    assert(yap.is_parcaciklari[p1_indis].hedef_tampon_indis == 0);
    assert(yap.is_parcaciklari[c1_indis].aralik_ms == 10);
    assert(yap.is_parcaciklari[c1_indis].kaynak_tampon_indis == 0);
    assert(yap.is_parcaciklari[c1_indis].zincir_mi == 0);
    assert(yap.is_parcaciklari[c2_indis].aralik_ms == 7);
    assert(yap.is_parcaciklari[c2_indis].zincir_mi == 1);
    assert(yap.is_parcaciklari[c2_indis].kaynak_tampon_indis == 1);
    assert(yap.is_parcaciklari[c2_indis].hedef_tampon_indis == 0);

    yapilandirma_yok_et(&yap);

    /* Sinir ve hatali senaryolar */
    /* 1) 3'ten az is parcacigi */
    hatali_cfg_dogrula("A[4]\nt:10\nP1>A\nA>C1\n");

    /* 2) Tanimsiz tampon referansi */
    hatali_cfg_dogrula("A[4]\nt:10\nP1>A\nA>C1\nZ>C2\n");

    /* 3) Gecersiz calisma suresi: t:0 ve t:-5 */
    hatali_cfg_dogrula("A[4]\nt:0\nP1>A\nA>C1\nA>C2\n");
    hatali_cfg_dogrula("A[4]\nt:-5\nP1>A\nA>C1\nA>C2\n");

    /* 4) Negatif aralik */
    hatali_cfg_dogrula("A[4]\nt:10\nP1>A\nA>C1\nA>C2\nP1:-2\n");

    /* 5) Bozuk sozdizimi */
    hatali_cfg_dogrula("A[4]\nt:10\nP1>A\nA>C1\nA>C2\ngecersiz_satir\n");

    /* 6) Yinelenen sure (t:) ve aralik tanimlari */
    hatali_cfg_dogrula("A[4]\nt:10\nt:20\nP1>A\nA>C1\nA>C2\n");
    hatali_cfg_dogrula("A[4]\nt:10\nP1>A\nA>C1\nA>C2\nP1:5\nP1:10\n");

    /* 7) 512 bayti asan fiziksel satir */
    {
        char uzun_satir[600];
        memset(uzun_satir, ' ', 550U);
        memcpy(uzun_satir, "// ", 3U);
        uzun_satir[550] = '\n';
        uzun_satir[551] = '\0';
        hatali_cfg_dogrula(uzun_satir);
    }

    /* Istege bagli zit_kilit/kurtarma anahtarlari: varsayilan 0, yalnizca 0/1 gecerli */
    hatali_cfg_dogrula("A[4]\nt:10\nkurtarma:5\nP1>A\nA>C1\nA>C2\n");
    gecici_cfg_yaz(GECICI_CFG_YOLU, "A[4]\nt:10\nzit_kilit:1\nP1>A\nA>C1\nA>C2\n");
    assert(yapilandirma_yukle(GECICI_CFG_YOLU, &yap) == SONUC_BASARILI);
    (void)remove(GECICI_CFG_YOLU);
    assert(yap.zit_kilit == 1 && yap.kurtarma == 0);
    yapilandirma_yok_et(&yap);

    /* 8) CSV icin guvenli olmayan karakterler iceren deney dosya adi */
    {
        const char *ozel_yol = "tests/_tmp_deney,ad test.cfg";
        gecici_cfg_yaz(ozel_yol, "A[4]\nt:10\nP1>A\nA>C1\nA>C2\n");
        yapilandirma_baslat(&yap);
        sonuc = yapilandirma_yukle(ozel_yol, &yap);
        (void)remove(ozel_yol);

        assert(sonuc == SONUC_BASARILI);
        assert(strchr(yap.deney_adi, ',') == NULL);
        assert(strchr(yap.deney_adi, ' ') == NULL);
        yapilandirma_yok_et(&yap);
    }

    /* 9) Olmayan dosya yolu */
    yapilandirma_baslat(&yap);
    assert(yapilandirma_yukle("tests/_olmayan_dosya_999.cfg", &yap) == SONUC_HATA);

    printf("[BASARILI] test_yapilandirma_ayristirici\n");
}

/* 2) Sinirli dairesel tampon ve metrik hesabi testleri */
static void test_tampon_ve_metrikler(void) {
    TamponListesi liste;
    Tampon *tampon;
    PerformansOzeti ozet;
    int indis;
    int deger = 0;

    assert(tampon_listesi_baslat(&liste, 2) == SONUC_BASARILI);
    indis = tampon_listesi_ekle(&liste, "A", 3);
    assert(indis == 0);

    tampon = tampon_listesi_al(&liste, indis);
    assert(tampon != NULL);

    /* Bos tampondan cikarma -> SONUC_BOS */
    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BOS);

    /* Normal ekleme ve dolu tampon siniri -> SONUC_DOLU */
    assert(tampon_ekle_kilitsiz(tampon, 10) == SONUC_BASARILI);
    assert(tampon_ekle_kilitsiz(tampon, 20) == SONUC_BASARILI);
    assert(tampon_ekle_kilitsiz(tampon, 30) == SONUC_BASARILI);
    assert(tampon_ekle_kilitsiz(tampon, 40) == SONUC_DOLU);
    assert(tampon->sayac == 3);

    /* FIFO sirasini dogrula (10, 20) ve dairesel indis sarmasini test et */
    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BASARILI && deger == 10);
    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BASARILI && deger == 20);

    assert(tampon_ekle_kilitsiz(tampon, 40) == SONUC_BASARILI);
    assert(tampon_ekle_kilitsiz(tampon, 50) == SONUC_BASARILI);
    assert(tampon->sayac == 3);

    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BASARILI && deger == 30);
    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BASARILI && deger == 40);
    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BASARILI && deger == 50);
    assert(tampon_cikar_kilitsiz(tampon, &deger) == SONUC_BOS);
    assert(tampon->toplam_uretilen == 5UL);
    assert(tampon->toplam_tuketilen == 5UL);

    /* Negatif bekleme suresi 0.0 olarak kirpilmali */
    tampon_kilit_bekleme_kaydet(tampon, -5.0);
    tampon_kilit_bekleme_kaydet(tampon, 12.5);
    assert(tampon->kilit_cekisme_sayisi == 2UL);
    assert(cift_esit_mi(tampon->toplam_kilit_bekleme_ms, 12.5, ONDALIK_TOLERANS));

    /* Sifira bolme korumasi: sure ve bekleme sayisi 0 iken 0.0 uretilmeli */
    memset(&ozet, 0, sizeof(ozet));
    ozet.gecen_sure_sn = 0.0;
    ozet.toplam_uretilen = 100UL;
    ozet.toplam_tuketilen = 90UL;
    ozet.kilitlenme_sayisi = 2UL;
    ozet.toplam_bekleme_sayisi = 0UL;
    ozet.toplam_bekleme_ms = 50.0;
    metrik_ozeti_hesapla(&ozet);

    assert(cift_esit_mi(ozet.uretim_verimi_sn, 0.0, ONDALIK_TOLERANS));
    assert(cift_esit_mi(ozet.tuketim_verimi_sn, 0.0, ONDALIK_TOLERANS));
    assert(cift_esit_mi(ozet.kilitlenme_sikligi_sn, 0.0, ONDALIK_TOLERANS));
    assert(cift_esit_mi(ozet.kilitlenme_sikligi_dk, 0.0, ONDALIK_TOLERANS));
    assert(cift_esit_mi(ozet.ortalama_bekleme_ms, 0.0, ONDALIK_TOLERANS));

    tampon_listesi_yok_et(&liste);
    printf("[BASARILI] test_tampon_ve_metrikler\n");
}

/* 3) Bekleme Grafigi (Wait-for Graph) ve DFS dongu tespit testleri */
static void test_bekleme_grafigi(void) {
    TamponListesi liste;
    pthread_mutex_t bekleme_kilidi;
    BeklemeKaydi kayitlar[3];
    char dongu_metni[DONGU_METIN_BOYUT];
    int bloke_sayisi = -1;
    int sonuc;

    assert(tampon_listesi_baslat(&liste, 3) == SONUC_BASARILI);
    assert(tampon_listesi_ekle(&liste, "A", 4) == 0);
    assert(tampon_listesi_ekle(&liste, "B", 4) == 1);
    assert(tampon_listesi_ekle(&liste, "C", 4) == 2);
    assert(pthread_mutex_init(&bekleme_kilidi, NULL) == 0);

    /* Normal (dongu yok): T0 -> T1 -> T2 */
    kayit_doldur(&kayitlar[0], 0, "T0", 0, 1, 1);
    kayit_doldur(&kayitlar[1], 1, "T1", 1, 2, 1);
    kayit_doldur(&kayitlar[2], 2, "T2", 2, -1, 0);
    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 3, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == 0);
    assert(bloke_sayisi == 2);

    /* 2 dugumlu kilitlenme: C1(A->B) -> C4(B->A) */
    kayit_doldur(&kayitlar[0], 1, "C1", 0, 1, 1);
    kayit_doldur(&kayitlar[1], 4, "C4", 1, 0, 1);
    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 2, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == 1);
    assert(bloke_sayisi == 2);
    assert(dongu_metni[0] != '\0');

    /* 3 dugumlu kilitlenme: T0(A->B) -> T1(B->C) -> T2(C->A) */
    kayit_doldur(&kayitlar[0], 0, "T0", 0, 1, 1);
    kayit_doldur(&kayitlar[1], 1, "T1", 1, 2, 1);
    kayit_doldur(&kayitlar[2], 2, "T2", 2, 0, 1);
    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 3, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == 1);
    assert(bloke_sayisi == 3);
    assert(dongu_metni[0] != '\0');

    /* Tampon dongusu, cikis yok: A ve B dolu, C1(A->B) ile C2(B->A) bos yer bekliyor */
    baglanti_doldur(&kayitlar[0], 0, "C1", 0, 1, 1, BLOKE_DOLU);
    baglanti_doldur(&kayitlar[1], 1, "C2", 1, 0, 0, BLOKE_DOLU);
    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 2, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == 1);

    /* Ayni dongu, ama calisan C3 A'yi bosaltiyor (Deney 5): kilitlenme degil */
    baglanti_doldur(&kayitlar[2], 2, "C3", 0, -1, -1, BLOKE_YOK);
    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 3, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == 0);

    /* Tuketiciler bos tampon bekliyor, uretici uykuda (Deney 4): kilitlenme degil */
    baglanti_doldur(&kayitlar[0], 0, "P1", -1, 0, -1, BLOKE_YOK);
    baglanti_doldur(&kayitlar[1], 1, "C1", 0, -1, 0, BLOKE_BOS);
    baglanti_doldur(&kayitlar[2], 2, "C2", 0, -1, 0, BLOKE_BOS);
    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 3, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == 0);
    assert(bloke_sayisi == 2);

    /* Sinir/hatali girdiler: NULL dizi veya kayit_sayisi <= 0 */
    sonuc = bekleme_grafigi_tara(&liste, NULL, 2, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == SONUC_HATA);

    sonuc = bekleme_grafigi_tara(&liste, kayitlar, 0, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == SONUC_HATA);

    sonuc = bekleme_grafigi_tara(&liste, kayitlar, -3, &bekleme_kilidi,
                                 dongu_metni, sizeof(dongu_metni), &bloke_sayisi);
    assert(sonuc == SONUC_HATA);

    assert(pthread_mutex_destroy(&bekleme_kilidi) == 0);
    tampon_listesi_yok_et(&liste);
    printf("[BASARILI] test_bekleme_grafigi\n");
}

int main(void) {
    test_yapilandirma_ayristirici();
    test_tampon_ve_metrikler();
    test_bekleme_grafigi();
    printf("Tum birim testler basariyla gecti.\n");
    return EXIT_SUCCESS;
}
