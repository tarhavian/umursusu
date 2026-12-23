"""Ubah backup SQLite menjadi CSV lebar (satu baris per timestamp). Pemakaian: python ekspor_csv.py backup_susu.sqlite keluaran.csv"""
import sqlite3, sys
import pandas as pd
db = sqlite3.connect(sys.argv[1])
d = pd.read_sql("SELECT ts, kunci, nilai FROM telemetri", db)
w = d.pivot_table(index="ts", columns="kunci", values="nilai", aggfunc="last")
w.index = pd.to_datetime(w.index, unit="ms", utc=True).tz_convert("Asia/Jakarta")
w.to_csv(sys.argv[2])
print("Tersimpan:", sys.argv[2], len(w), "baris")
