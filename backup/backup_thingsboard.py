"""Backup telemetri ThingsBoard ke SQLite di server kampus (tarik lewat REST API, hanya butuh koneksi keluar).
Jalankan berkala (cron): */10 * * * * /usr/bin/python3 /opt/susu/backup_thingsboard.py
Variabel lingkungan: TB_URL, TB_USER, TB_PASS, TB_DEVICE_ID, DB_PATH (opsional), HARI_AWAL (opsional)."""
import os
import sqlite3
import sys
import time

import requests

TB_URL = os.environ.get("TB_URL", "https://thingsboard.cloud").rstrip("/")
USER, PASS, DEVICE = os.environ["TB_USER"], os.environ["TB_PASS"], os.environ["TB_DEVICE_ID"]
DB_PATH = os.environ.get("DB_PATH", "backup_susu.sqlite")
HARI_AWAL = int(os.environ.get("HARI_AWAL", "30"))
KUNCI = ["ph", "suhu", "mq135_mv", "mq135_basis_mv", "umur_jam", "suhu_rata2", "status", "sensor_status",
         "buzzer_mute", "rssi", "status_api", "sisa_umur_jam", "sisa_umur_hari", "ph25", "d_mq"]
POTONG_MS = 6 * 3600 * 1000


def masuk():
    r = requests.post(f"{TB_URL}/api/auth/login", json={"username": USER, "password": PASS}, timeout=30)
    r.raise_for_status()
    return {"X-Authorization": f"Bearer {r.json()['token']}"}


def main():
    db = sqlite3.connect(DB_PATH)
    db.execute("CREATE TABLE IF NOT EXISTS telemetri (ts INTEGER, kunci TEXT, nilai TEXT, PRIMARY KEY (ts, kunci))")
    sekarang = int(time.time() * 1000)
    terakhir = db.execute("SELECT MAX(ts) FROM telemetri").fetchone()[0]
    mulai = (terakhir - 60_000) if terakhir else sekarang - HARI_AWAL * 86_400_000
    header = masuk()
    baru = 0
    while mulai < sekarang:
        akhir = min(mulai + POTONG_MS, sekarang)
        r = requests.get(f"{TB_URL}/api/plugins/telemetry/DEVICE/{DEVICE}/values/timeseries",
                         params={"keys": ",".join(KUNCI), "startTs": mulai, "endTs": akhir,
                                 "limit": 100000, "agg": "NONE", "orderBy": "ASC"},
                         headers=header, timeout=60)
        r.raise_for_status()
        for kunci, deret in r.json().items():
            for p in deret:
                cur = db.execute("INSERT OR IGNORE INTO telemetri VALUES (?,?,?)", (p["ts"], kunci, str(p["value"])))
                baru += cur.rowcount
        db.commit()
        mulai = akhir
    print(f"{time.strftime('%F %T')} baris baru: {baru}")


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        print("GAGAL:", e, file=sys.stderr)
        sys.exit(1)
