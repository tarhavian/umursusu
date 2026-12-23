#pragma once

// pH = KAL_A * mV_di_GPIO34 + KAL_B
const float KAL_A = -0.008128f;
const float KAL_B = 19.92161472f;

// ===== Untuk pencatatan CSV lewat Serial (data nyata) =====
#define LOG_CSV 1
#define PENYIMPANAN "suhu_ruang"      // "kulkas" atau "suhu_ruang"
#define ID_SESI "SESI01"          // ganti setiap sampel baru

// ===== Pin (sesuai Template 3, MQ135 ditambahkan di GPIO35) =====
const int PIN_PH = 34, PIN_MQ = 35, PIN_DS = 4;
const int LED_HIJAU = 25, LED_KUNING = 26, LED_MERAH = 27, PIN_BUZZER = 33;
