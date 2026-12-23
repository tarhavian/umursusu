"""Rekam data nyata dari ESP32 lewat Serial ke CSV (baris berawalan 'CSV,').
Pemakaian: python tangkap_serial.py COM5 data_nyata.csv      (pip install pyserial)
Kolom status_basi dan sisa_umur_jam dikosongkan; isi sendiri setelah sampel benar-benar basi (uji bau, rasa, atau didih)."""
import sys, serial
port, keluar = sys.argv[1], sys.argv[2]
with serial.Serial(port, 115200, timeout=5) as s, open(keluar, "a", encoding="utf-8") as f:
    while True:
        baris = s.readline().decode("utf-8", "ignore").strip()
        if baris.startswith("CSV,"):
            f.write(baris[4:] + "\n"); f.flush(); print(baris[4:])
