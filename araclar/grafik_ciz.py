#!/usr/bin/env python3
"""Deney CSV ve log çıktılarından karşılaştırma grafiklerini üretir.

Kullanım (proje kök dizininde):  python3 araclar/grafik_ciz.py
Gereken paket                 :  pip3 install matplotlib
Girdi                         :  logs/tum_deneyler_ozet.csv ve logs/deney*.log
Çıktı                         :  docs/grafikler/*.png

Not: Bu betik projenin C kodunun parçası değildir, yalnızca ölçümleri görselleştirir.
"""
import csv
import re
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

KOK = Path(__file__).resolve().parent.parent
LOG = KOK / "logs"
CIKTI = KOK / "docs" / "grafikler"

# Deney adı -> (grafikteki etiket, iş parçacığı sayısı)
DENEYLER = {
    "deney1_dusuk_yuk": ("Deney 1\nDüşük yük", 4),
    "deney2_yuksek_yuk": ("Deney 2\nYüksek yük", 20),
    "deney3_kilitlenme": ("Deney 3\nKilitlenme", 9),
    "deney3b_kurtarma": ("Deney 3b\nKurtarmalı", 9),
    "deney4_darbogaz": ("Deney 4\nDarboğaz", 14),
    "deney5_dongusel_bagimlilik": ("Deney 5\nDöngüsel bağ.", 12),
}

MAVI, TURUNCU, YESIL = "#257de0", "#f47230", "#00b894"
YAZI, SOLUK, IZGARA = "#191919", "#666666", "#e6e6e6"

plt.rcParams.update({
    "font.family": "DejaVu Sans", "font.size": 10, "text.color": YAZI,
    "axes.edgecolor": IZGARA, "axes.labelcolor": SOLUK,
    "xtick.color": YAZI, "ytick.color": SOLUK,
    "axes.spines.top": False, "axes.spines.right": False,
    "axes.titlesize": 12, "axes.titleweight": "bold", "axes.titlelocation": "left",
})


def sayi(x, ondalik):
    """Sayıyı Türkçe biçimde yazar (1.234,5); sıfıra yuvarlanacak küçük değerde basamak ekler."""
    if ondalik and 0 < abs(x) < 0.05:
        ondalik = 2
    return f"{x:,.{ondalik}f}".replace(",", "_").replace(".", ",").replace("_", ".")


def ozet_oku():
    """Her deneyin özet CSV'deki SON satırını okur (yeniden koşumlar alta eklenir)."""
    yol = LOG / "tum_deneyler_ozet.csv"
    if not yol.exists():
        sys.exit("logs/tum_deneyler_ozet.csv yok. Önce 'make deneyler deney3b' çalıştırın.")
    satirlar = {}
    with yol.open(encoding="utf-8") as dosya:
        for satir in csv.DictReader(dosya):
            satirlar[satir["deney_adi"]] = satir
    eksik = [ad for ad in DENEYLER if ad not in satirlar]
    if eksik:
        sys.exit("Özet CSV'de eksik deney var: " + ", ".join(eksik))
    return {ad: satirlar[ad] for ad in DENEYLER}


def kaydet(sekil, ad):
    CIKTI.mkdir(parents=True, exist_ok=True)
    sekil.tight_layout()
    sekil.savefig(CIKTI / ad, dpi=160, facecolor="white")
    plt.close(sekil)
    print("yazıldı: docs/grafikler/" + ad)


def cubuk(degerler, baslik, eksen, ad, ondalik=1, tavan=None):
    """Tek serili çubuk grafik: her çubuğun değeri üstünde yazar."""
    sekil, ax = plt.subplots(figsize=(8, 4.2))
    etiketler = [DENEYLER[d][0] for d in degerler]
    y = list(degerler.values())
    ax.bar(etiketler, y, width=0.5, color=MAVI, zorder=2)
    ust = tavan or max(y) * 1.12
    for i, v in enumerate(y):
        ax.text(i, v + ust * 0.015, sayi(v, ondalik), ha="center", va="bottom")
    ax.set_ylim(0, ust)
    ax.set_title(baslik, pad=14)
    ax.set_ylabel(eksen)
    ax.yaxis.set_major_locator(matplotlib.ticker.MaxNLocator(6, integer=True))
    ax.yaxis.set_major_formatter(lambda v, _: sayi(v, 0))
    ax.grid(axis="y", color=IZGARA, zorder=0)
    ax.tick_params(length=0)
    kaydet(sekil, ad)


def bekleme_grafigi(ozet):
    """Değerler 0,01 ms ile 60.000 ms arasında olduğu için logaritmik nokta grafik."""
    sekil, ax = plt.subplots(figsize=(8, 4.2))
    adlar = list(ozet)[::-1]
    for i, d in enumerate(adlar):
        v = float(ozet[d]["ortalama_bekleme_ms"])
        ax.plot(v, i, "o", ms=10, color=MAVI, zorder=3)
        ax.annotate(sayi(v, 2 if v < 10 else 0) + " ms", (v, i), xytext=(10, 0),
                    textcoords="offset points", va="center")
    ax.set_xscale("log")
    ax.set_xlim(0.01, 1_000_000)
    ax.set_ylim(-0.6, len(adlar) - 0.4)
    ax.set_yticks(range(len(adlar)), [DENEYLER[d][0].replace("\n", " – ") for d in adlar])
    ax.tick_params(axis="y", colors=YAZI, length=0)
    ax.xaxis.set_major_formatter(lambda v, _: sayi(v, 2 if v < 0.1 else 1 if v < 1 else 0))
    ax.xaxis.set_minor_locator(matplotlib.ticker.NullLocator())
    ax.set_xlabel("Bekleme başına ortalama süre (ms, logaritmik eksen)")
    ax.set_title("Ortalama bekleme süresi", pad=14)
    ax.grid(axis="x", color=IZGARA, zorder=0)
    kaydet(sekil, "2_ortalama_bekleme.png")


def ilerleme_grafigi():
    """Loglardaki TUKETIM kayıtlarından zamana göre toplam tüketimi çizer."""
    seriler = [("deney3b_kurtarma", "Deney 3b (kurtarmalı)", TURUNCU),
               ("deney5_dongusel_bagimlilik", "Deney 5 (döngüsel bağımlılık)", YESIL),
               ("deney3_kilitlenme", "Deney 3 (kilitlenme)", MAVI)]
    kalip = re.compile(r"\+(\d+\.\d+)s\] \[TUKETIM")
    sekil, ax = plt.subplots(figsize=(8, 4.2))
    for ad, etiket, renk in seriler:
        yol = LOG / f"{ad}.log"
        if not yol.exists():
            plt.close(sekil)
            print(f"atlandı: ilerleme grafiği ({yol.name} yok)")
            return
        with yol.open(encoding="utf-8", errors="replace") as dosya:
            anlar = [float(m[1]) for m in map(kalip.search, dosya) if m]
        x = [0.0] + anlar + [60.0]
        y = list(range(len(anlar) + 1)) + [len(anlar)]
        ax.plot(x, y, color=renk, lw=2, zorder=3, solid_capstyle="round")
        ax.annotate(f"{etiket}\n{sayi(len(anlar), 0)} öğe", (60, len(anlar)), xytext=(8, 0),
                    textcoords="offset points", va="center", annotation_clip=False)
    ax.set_xlim(0, 60)
    ax.set_ylim(bottom=0)
    ax.set_xlabel("Geçen süre (sn)")
    ax.set_ylabel("Tüketilen toplam öğe")
    ax.yaxis.set_major_formatter(lambda v, _: sayi(v, 0))
    ax.set_title("Sistem ilerliyor mu? Zamana göre toplam tüketim", pad=14)
    ax.grid(axis="y", color=IZGARA, zorder=0)
    ax.tick_params(length=0)
    kaydet(sekil, "4_ilerleme.png")


def main():
    ozet = ozet_oku()

    cubuk({d: float(s["tuketim_verimi_sn"]) for d, s in ozet.items()},
          "Verim: saniyede tüketilen öğe", "öğe / sn", "1_verim.png")
    bekleme_grafigi(ozet)
    # Bloke oranı = toplam bloke süresi / (iş parçacığı sayısı x deney süresi)
    cubuk({d: 100.0 * float(s["toplam_bloke_suresi_ms"])
              / (DENEYLER[d][1] * float(s["gecen_sure_sn"]) * 1000.0)
           for d, s in ozet.items()},
          "İş parçacıkları sürenin yüzde kaçında bloke?", "bloke süre oranı (%)",
          "3_bloke_orani.png", tavan=112)
    ilerleme_grafigi()
    cubuk({d: float(s["kilitlenme_sikligi_dk"]) for d, s in ozet.items()},
          "Kilitlenme sıklığı", "kilitlenme / dakika", "5_kilitlenme_sikligi.png", ondalik=0)
    cubuk({d: float(s["cpu_kullanimi_yuzde"]) for d, s in ozet.items()},
          "CPU kullanımı", "% (tek çekirdeğe göre)", "6_cpu_kullanimi.png", ondalik=2)


if __name__ == "__main__":
    main()
