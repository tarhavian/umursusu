/*
  Firmware ESP32: pembacaan sensor (DS18B20, PH-4502C, MQ135), status kesegaran berbasis ambang,
  LED + buzzer, MQTT ke ThingsBoard, tombol bisu alarm dari dashboard, dan log CSV lewat Serial.

  Status ditentukan di perangkat (tanpa cloud) dari pH (dikoreksi ke 25 C) dan kenaikan MQ135.
  Suhu TIDAK menentukan status. Suhu hanya dikirim sebagai data untuk prediksi sisa umur di cloud.
  Library: PubSubClient, ArduinoJson (7.x), OneWire, DallasTemperature.
*/
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include <esp_task_wdt.h>
#include <algorithm>
#include <time.h>
#include "secrets.h"
#include "konfigurasi.h"
#include "ambang.h"

// ---------- objek ----------
WiFiClientSecure jaringan;
PubSubClient mqtt(jaringan);
OneWire oneWire(PIN_DS);
DallasTemperature ds(&oneWire);
Preferences nvs;

// ---------- waktu ----------
const uint32_t BACA_MS = 2000, KIRIM_MS = 10000, RECONNECT_MS = 5000, CSV_MS = 300000;
const float BASIS_MULAI_JAM = 0.5f, BASIS_AKHIR_JAM = 1.5f;
const int MAKS_BASIS = 360;                    // 1 jam data rata-rata 10 detik

enum Status { SEGAR, MENURUN, BASI, GALAT };
const char* NAMA_STATUS[] = {"SEGAR", "MENURUN", "BASI", "ERROR"};

// ---------- keadaan ----------
float sumPh = 0, sumSuhu = 0, sumMq = 0;
int nPh = 0, nSuhu = 0, nMq = 0;                              // jendela 10 detik (per sensor)
float csvPh = 0, csvSuhu = 0, csvMq = 0;
int nCsvPh = 0, nCsvSuhu = 0, nCsvMq = 0;                    // jendela 5 menit (per sensor)
float phAvg = 0, suhuAvg = 0, mqAvg = 0;
bool adaPh = false, adaSuhu = false, adaMq = false;
bool semuaSensorGagal = false; int gagal = 0; String ketGalat = "OK";
Status statusAktif = SEGAR; int cacahBeda = 0; bool belumAdaStatus = true;
bool mute = false; long sesiResetTerakhir = 0;
uint32_t sesiMulai = 0; uint16_t basisBuf[MAKS_BASIS]; int nBasis = 0; float basisMq = -1;
double jumlahSuhuSesi = 0; uint32_t nSuhuSesi = 0;
bool waktuSinkron = false; bool csvHeader = false;
uint32_t tBaca = 0, tKirim = 0, tCsv = 0, tKoneksi = 0;

float umurJam() { return (millis() - sesiMulai) / 3600000.0f; }

void mulaiSesi() {
  sesiMulai = millis(); nBasis = 0; basisMq = -1; jumlahSuhuSesi = 0; nSuhuSesi = 0;
  belumAdaStatus = true; cacahBeda = 0;
  Serial.println("Sesi baru dimulai");
}

float rataADC(int pin) {
  uint32_t s = 0;
  for (int i = 0; i < 16; i++) { s += analogReadMilliVolts(pin); delay(2); }
  return s / 16.0f;
}

void bacaSensor() {
  float suhu = ds.getTempCByIndex(0);          // hasil siklus sebelumnya
  ds.requestTemperatures();                    // mulai siklus berikutnya
  float mvPh = rataADC(PIN_PH);
  float mvMq = rataADC(PIN_MQ);
  float ph = KAL_A * mvPh + KAL_B;

  bool suhuOK = (suhu > -50 && suhu < 120 && suhu != 85.0f);
  bool phOK = (mvPh >= 150 && mvPh <= 2450 && ph >= 0 && ph <= 14);
  bool mqOK = (mvMq >= 50 && mvMq <= 3100);

  // Kumpulkan tiap sensor yang valid secara independen
  if (suhuOK) { sumSuhu += suhu; nSuhu++; csvSuhu += suhu; nCsvSuhu++; }
  if (phOK)   { sumPh += ph;     nPh++;   csvPh += ph;     nCsvPh++; }
  if (mqOK)   { sumMq += mvMq;   nMq++;   csvMq += mvMq;   nCsvMq++; }

  // Catat status diagnostik sensor tanpa memblokir pengiriman data sensor lain
  if (suhuOK && phOK && mqOK) {
    gagal = 0;
    semuaSensorGagal = false;
    ketGalat = "OK";
  } else {
    String err = "";
    if (!suhuOK) err += "ERROR_SUHU;";
    if (!phOK)   err += "ERROR_PH;";
    if (!mqOK)   err += "ERROR_MQ;";
    if (err.endsWith(";")) err.remove(err.length() - 1);
    ketGalat = err;

    if (!suhuOK && !phOK && !mqOK) {
      if (++gagal >= 3) semuaSensorGagal = true;
    } else {
      gagal = 0;
      semuaSensorGagal = false;
    }
  }
}

void evaluasi() {                               // dipanggil tiap 10 detik
  adaPh = (nPh > 0);
  adaSuhu = (nSuhu > 0);
  adaMq = (nMq > 0);

  if (adaPh)   phAvg = sumPh / nPh;
  if (adaSuhu) {
    suhuAvg = sumSuhu / nSuhu;
    jumlahSuhuSesi += suhuAvg;
    nSuhuSesi++;
  }
  if (adaMq) {
    mqAvg = sumMq / nMq;
    float u = umurJam();
    if (u >= BASIS_MULAI_JAM && u <= BASIS_AKHIR_JAM && nBasis < MAKS_BASIS) basisBuf[nBasis++] = (uint16_t)mqAvg;
    if (u > BASIS_AKHIR_JAM && basisMq < 0 && nBasis >= 12) {
      uint16_t tmp[MAKS_BASIS]; memcpy(tmp, basisBuf, nBasis * sizeof(uint16_t));
      std::nth_element(tmp, tmp + nBasis / 2, tmp + nBasis);
      basisMq = tmp[nBasis / 2];
    }
  }

  Status kandidat;
  if (semuaSensorGagal || (!adaPh && !adaSuhu && !adaMq)) {
    kandidat = GALAT;
  } else {
    // Gunakan suhu rata-rata jika tersedia, jika tidak fallback ke 25 C agar koreksi pH tetap aman
    float suhuKoreksi = adaSuhu ? suhuAvg : 25.0f;
    float ph25 = adaPh ? (phAvg - KOEF_SUHU_PH * (25.0f - suhuKoreksi)) : 7.0f;
    float dMq = (adaMq && basisMq >= 0) ? (mqAvg - basisMq) : 0.0f;

    if ((adaPh && ph25 <= PH_BASI) || (adaMq && dMq >= MQ_BASI)) kandidat = BASI;
    else if ((adaPh && ph25 <= PH_MENURUN) || (adaMq && dMq >= MQ_MENURUN)) kandidat = MENURUN;
    else kandidat = SEGAR;
  }

  // peredam: status baru harus muncul 3 kali berturut (30 detik), kecuali galat atau status pertama
  if (belumAdaStatus || kandidat == GALAT || statusAktif == GALAT) { statusAktif = kandidat; cacahBeda = 0; belumAdaStatus = false; }
  else if (kandidat == statusAktif) cacahBeda = 0;
  else if (++cacahBeda >= 3) { statusAktif = kandidat; cacahBeda = 0; }
}

void kirimTelemetri() {
  JsonDocument doc;
  doc["status"] = NAMA_STATUS[statusAktif];
  doc["sensor_status"] = ketGalat;
  doc["buzzer_mute"] = mute;
  doc["rssi"] = WiFi.RSSI();
  doc["umur_jam"] = roundf(umurJam() * 1000) / 1000;

  // Kirim masing-masing key telemetri selama sensornya terbaca valid
  if (adaPh)   doc["ph"] = roundf(phAvg * 100) / 100;
  if (adaSuhu) doc["suhu"] = roundf(suhuAvg * 100) / 100;
  if (adaMq)   doc["mq135_mv"] = (int)roundf(mqAvg);

  if (basisMq >= 0) doc["mq135_basis_mv"] = (int)basisMq;
  if (nSuhuSesi > 0) doc["suhu_rata2"] = roundf((jumlahSuhuSesi / nSuhuSesi) * 100) / 100;

  char buf[450];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  if (mqtt.connected()) mqtt.publish("v1/devices/me/telemetry", (const uint8_t*)buf, n, false);
  Serial.println(buf);
}

void catatCsv() {
#if LOG_CSV
  if (!csvHeader) { Serial.println("CSV,timestamp,periode,batch_id,penyimpanan,umur_jam,suhu,ph,mq135_mv,sensor_status,status_basi,sisa_umur_jam"); csvHeader = true; }
  char waktu[24] = "0000-00-00 00:00:00";
  time_t now = time(nullptr);
  if (now > 1700000000) { struct tm t; localtime_r(&now, &t); strftime(waktu, sizeof(waktu), "%Y-%m-%d %H:%M:%S", &t); }
  if (nCsvSuhu > 0 || nCsvPh > 0 || nCsvMq > 0) {
    String sSuhu = (nCsvSuhu > 0) ? String(csvSuhu / nCsvSuhu, 2) : "";
    String sPh   = (nCsvPh > 0)   ? String(csvPh / nCsvPh, 2)     : "";
    String sMq   = (nCsvMq > 0)   ? String((int)(csvMq / nCsvMq)) : "";
    Serial.printf("CSV,%s,,%s,%s,%.3f,%s,%s,%s,%s,,\n", waktu, ID_SESI, PENYIMPANAN, umurJam(),
                  sSuhu.c_str(), sPh.c_str(), sMq.c_str(), ketGalat.c_str());
  }
  csvPh = csvSuhu = csvMq = 0;
  nCsvPh = nCsvSuhu = nCsvMq = 0;
#endif
}

void setMute(bool v) {
  mute = v; nvs.putBool("mute", v);
  Serial.printf("Alarm suara %s\n", v ? "DIBISUKAN" : "AKTIF");
}

void onPesan(char* topik, byte* data, unsigned int len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return;
  JsonObject o = doc["shared"].is<JsonObject>() ? doc["shared"].as<JsonObject>() : doc.as<JsonObject>();
  if (o["alarm_mute"].is<bool>()) setMute(o["alarm_mute"].as<bool>());
  if (o["sesi_reset"].is<long>()) {
    long v = o["sesi_reset"].as<long>();
    if (v != sesiResetTerakhir) { sesiResetTerakhir = v; nvs.putLong("reset", v); mulaiSesi(); }
  }
}

void jagaKoneksi() {
  if (millis() - tKoneksi < RECONNECT_MS) return;
  tKoneksi = millis();
  if (WiFi.status() != WL_CONNECTED) { WiFi.reconnect(); return; }
  if (!mqtt.connected()) {
    String id = "esp32-susu-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    if (mqtt.connect(id.c_str(), TB_TOKEN, nullptr)) {
      mqtt.subscribe("v1/devices/me/attributes");
      mqtt.subscribe("v1/devices/me/attributes/response/+");
      mqtt.publish("v1/devices/me/attributes/request/1", "{\"sharedKeys\":\"alarm_mute,sesi_reset\"}");
      Serial.println("MQTT tersambung");
    }
  }
}

void perbaruiIndikator() {
  uint32_t t = millis(); bool kedip = ((t / 500) % 2) == 0;
  bool hijau = false, kuning = false, merah = false, bunyi = false;
  switch (statusAktif) {
    case SEGAR: hijau = true; break;
    case MENURUN: kuning = true; break;
    case BASI: merah = true; bunyi = !mute; break;       // mute hanya mematikan suara
    case GALAT: kuning = kedip; break;
  }
  digitalWrite(LED_HIJAU, hijau); digitalWrite(LED_KUNING, kuning); digitalWrite(LED_MERAH, merah);
  digitalWrite(PIN_BUZZER, bunyi && kedip);
}

void setup() {
  Serial.begin(115200);
  int keluaran[] = {LED_HIJAU, LED_KUNING, LED_MERAH, PIN_BUZZER};
  for (int p : keluaran) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_PH, ADC_11db);
  analogSetPinAttenuation(PIN_MQ, ADC_11db);
  ds.begin(); ds.setResolution(12); ds.setWaitForConversion(false); ds.requestTemperatures();
  if (KAL_A == 0.0f) Serial.println("PERINGATAN: KAL_A masih 0, isi konfigurasi.h dengan hasil kalibrasi pH");
  nvs.begin("susu", false); mute = nvs.getBool("mute", false); sesiResetTerakhir = nvs.getLong("reset", 0);
  mulaiSesi();
#ifdef TB_CA_CERT
  jaringan.setCACert(TB_CA_CERT);
#else
  jaringan.setInsecure();       // prototipe: sertifikat server tidak divalidasi
#endif
  mqtt.setServer(TB_HOST, TB_PORT); mqtt.setCallback(onPesan);
  mqtt.setBufferSize(512); mqtt.setSocketTimeout(5);
  WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true); WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTime(7 * 3600, 0, "pool.ntp.org", "time.google.com");      // WIB
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {.timeout_ms = 20000, .idle_core_mask = 0, .trigger_panic = true};
  esp_task_wdt_reconfigure(&cfg);
#else
  esp_task_wdt_init(20, true);
#endif
  esp_task_wdt_add(NULL);
}

void loop() {
  esp_task_wdt_reset();
  jagaKoneksi();
  if (mqtt.connected()) mqtt.loop();
  uint32_t t = millis();
  if (t - tBaca >= BACA_MS) { tBaca = t; bacaSensor(); }
  if (t - tKirim >= KIRIM_MS) {
    tKirim = t;
    evaluasi();
    kirimTelemetri();
    sumPh = sumSuhu = sumMq = 0;
    nPh = nSuhu = nMq = 0;
  }
  if (t - tCsv >= CSV_MS) { tCsv = t; catatCsv(); }
  perbaruiIndikator();
}