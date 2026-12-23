"""Fungsi fitur bersama untuk analisis, pelatihan, dan API."""
import numpy as np
import pandas as pd

KOEF_SUHU_PH = 0.011      # kompensasi pH ke 25 C (koreksi pengukuran, bukan penentu status)
BASIS_MULAI_JAM = 0.5     # basis MQ135 = median bacaan pada jam 0,5 sampai 1,5 sesi
BASIS_AKHIR_JAM = 1.5


def ph25(ph, suhu):
    return ph - KOEF_SUHU_PH * (25.0 - suhu)


def muat(path="data/dataset_susu.csv"):
    d = pd.read_csv(path, parse_dates=["timestamp"])
    d = d[d["sensor_status"] == "OK"].copy()
    d["ph25"] = ph25(d["ph"], d["suhu"])
    basis = (d[(d["umur_jam"] >= BASIS_MULAI_JAM) & (d["umur_jam"] <= BASIS_AKHIR_JAM)]
             .groupby("batch_id")["mq135_mv"].median())
    d["mq_basis"] = d["batch_id"].map(basis)
    d["d_mq"] = np.where(d["umur_jam"] > BASIS_AKHIR_JAM, d["mq135_mv"] - d["mq_basis"], 0.0)
    return d


FITUR = ["suhu", "ph25", "d_mq", "umur_jam", "suhu_rata2"]


def tambah_riwayat(d):
    """suhu_rata2 = rata-rata suhu sejak sesi dimulai (dihitung juga oleh firmware)."""
    d = d.sort_values(["batch_id", "timestamp"]).copy()
    d["suhu_rata2"] = d.groupby("batch_id")["suhu"].transform(lambda s: s.expanding().mean())
    return d
