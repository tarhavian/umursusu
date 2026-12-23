#pragma once
// Dihasilkan dari ml/ambang.json (analisis_ambang.py). Suhu TIDAK dipakai untuk menentukan status.
const float PH_BASI = 6.22f;          // status BASI jika pH25 <= nilai ini
const float MQ_BASI = 110.0f;         // atau kenaikan MQ135 (mV) >= nilai ini
const float PH_MENURUN = 6.58f;      // status MENURUN jika pH25 <= nilai ini
const float MQ_MENURUN = 50.0f;       // atau kenaikan MQ135 (mV) >= nilai ini
const float KOEF_SUHU_PH = 0.011f;    // koreksi pH ke 25 C (koreksi pengukuran)
