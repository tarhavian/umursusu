# Panduan ThingsBoard (Rule Chain, dashboard, kontrol bisu alarm)

Nama node dan menu dapat sedikit berbeda antarversi. Sesuaikan dengan UI yang Anda lihat.

## 1. Perangkat
1. Entities > Devices > tambah `milk-sensor-01`. Buka detail, salin **Access token** (untuk `secrets.h`).
2. Tab Attributes > Shared attributes > tambah `alarm_mute` (Boolean) = false dan `sesi_reset` (Integer) = 0.

## 2. Rule Chain (buat `milk-chain`, jadikan rule chain device profile)
Post telemetry > **Save Timeseries** (data sensor)
Post telemetry > **Check Existence Fields** (`ph`, `suhu`, `mq135_mv`; Check all keys) > True >
**REST API Call**: POST `https://NAMA-PROYEK.vercel.app/predict`, header `X-API-Key` = kunci API,
read timeout 30000 ms >
- Success > **Delete Key-Value Pairs** (`kelas_ts`) > **Save Timeseries** (hasil: `status_api`, `sisa_umur_jam`, `sisa_umur_hari`, `ph25`, `d_mq`)
- Failure > **Script Transform** `return {msg: {api_status: "ERROR"}, metadata: metadata, msgType: msgType};` > **Save Timeseries**

Alarm (berdasarkan status dari ESP32, jadi tetap jalan walau API gagal):
Post telemetry > **Script Filter** `return msg.status === 'BASI';` >
True > **Create Alarm** (type `Susu Basi`, severity Critical) ; False > **Clear Alarm** (type `Susu Basi`).
Alarm tetap tampil di dashboard walau suara dibisukan: bisu hanya mematikan buzzer.

## 3. Dashboard "Monitoring Susu"
Widget (Latest values / Cards): `status` (hijau SEGAR, kuning MENURUN, merah BASI), `sisa_umur_jam`, `ph`, `suhu`, `mq135_mv`, `sensor_status`, `rssi`.
Grafik (Time series): `ph`+`suhu`; `mq135_mv`; `sisa_umur_jam`. Widget Alarms: filter type `Susu Basi`.
**Kontrol bisu alarm**: widget *Switch control* (Input/Control widgets), target device `milk-sensor-01`,
atur agar menulis **shared attribute** `alarm_mute` (nilai true/false). Tampilkan juga `buzzer_mute` (telemetri) agar terlihat kondisi sebenarnya di perangkat.
**Mulai sampel baru**: widget *Update integer attribute*, shared attribute `sesi_reset`; isi angka baru setiap kali memulai sampel
(ESP32 mereset basis MQ135, umur sesi, dan rata-rata suhu bila angkanya berubah).
Jika akun operator (customer) tidak bisa menulis atribut, uji dengan akun admin atau berikan hak tulis atribut pada customer.

## 4. Akun operator
Customers > tambah `Operator`, tambah satu user, assign dashboard dan perangkat. Jangan jadikan dashboard publik.
