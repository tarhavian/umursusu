"""Turunkan ambang status dari data (suhu TIDAK dipakai sebagai penentu status).
Aturan:  BASI    jika ph25 <= PH_BASI    atau d_mq >= MQ_BASI
         MENURUN jika ph25 <= PH_MENURUN atau d_mq >= MQ_MENURUN  (dan belum BASI)
Ambang dicari dengan grid search pada periode A (bobot setiap batch sama),
lalu diuji pada periode B."""
import json
import numpy as np
import pandas as pd
from fitur import muat

d = muat()
umur_basi = d[d.status_basi == 1].groupby("batch_id")["umur_jam"].min()
total = d.groupby("batch_id")["sisa_umur_jam"].max()           # sisa umur pada awal = umur basi
d["umur_basi_batch"] = d["batch_id"].map(total)
d["y_basi"] = d["status_basi"] == 1
d["y_menurun_atau_basi"] = d["y_basi"] | (d["sisa_umur_jam"] <= 0.25 * d["umur_basi_batch"])
d["w"] = 1.0 / d.groupby("batch_id")["ph"].transform("size")    # tiap batch berbobot sama


def f1(y, p, w):
    tp = (w * (y & p)).sum(); fp = (w * (~y & p)).sum(); fn = (w * (y & ~p)).sum()
    return 0.0 if tp == 0 else 2 * tp / (2 * tp + fp + fn)


def cari(df, target):
    terbaik = (-1, None, None)
    for a in np.arange(5.4, 6.95, 0.02):
        for b in range(20, 400, 5):
            p = (df["ph25"] <= a) | (df["d_mq"] >= b)
            s = f1(df[target].values, p.values, df["w"].values)
            if s > terbaik[0]:
                terbaik = (s, round(float(a), 2), b)
    return terbaik


A, B = d[d.periode == "A"], d[d.periode == "B"]
s1, ph_basi, mq_basi = cari(A, "y_basi")
s2, ph_men, mq_men = cari(A, "y_menurun_atau_basi")
hasil = {"PH_BASI": ph_basi, "MQ_BASI": mq_basi, "PH_MENURUN": ph_men, "MQ_MENURUN": mq_men,
         "kompensasi_ph_per_C": 0.011, "basis_mq_jam": [0.5, 1.5]}
print(hasil)


def laporan(df, nama):
    pb = (df["ph25"] <= ph_basi) | (df["d_mq"] >= mq_basi)
    pm = (df["ph25"] <= ph_men) | (df["d_mq"] >= mq_men)
    w = df["w"].values
    print(f"{nama}: F1 BASI = {f1(df['y_basi'].values, pb.values, w):.3f} | "
          f"F1 MENURUN-atau-BASI = {f1(df['y_menurun_atau_basi'].values, pm.values, w):.3f}")
    for b, g in df.groupby("batch_id"):
        pbg = (g["ph25"] <= ph_basi) | (g["d_mq"] >= mq_basi)
        if pbg.any():
            terdeteksi = g.loc[pbg, "umur_jam"].iloc[0]
            telat = terdeteksi - g.loc[g.y_basi, "umur_jam"].iloc[0]
            print(f"   {b}: BASI terdeteksi pada jam {terdeteksi:.1f} (selisih terhadap titik basi {telat:+.1f} jam)")
        else:
            print(f"   {b}: BASI tidak terdeteksi")


laporan(A, "Periode A (latih)")
laporan(B, "Periode B (uji)")
json.dump(hasil, open("ambang.json", "w"), indent=2)
