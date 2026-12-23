# Proyek klasifikasi kesegaran dan prediksi sisa umur susu (IoT)

Struktur: `ml/` (analisis ambang, pelatihan), `api/` (FastAPI untuk Vercel),
`firmware/firmware_susu/` (ESP32), `thingsboard/` (panduan), `backup/` (backup ke server kampus).

Alur: ESP32 membaca sensor, menentukan status SEGAR/MENURUN/BASI di perangkat (ambang dari data, tanpa suhu),
mengirim telemetri ke ThingsBoard lewat MQTT. Rule Chain memanggil `/predict` di Vercel untuk sisa umur.
Server kampus menarik data dari ThingsBoard secara berkala (backup). Bisu alarm dikendalikan dari dashboard.
