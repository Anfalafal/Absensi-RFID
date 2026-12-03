// ============================================================
// ESP32 - Sistem Absensi RFID v3.0 - DATABASE INTEGRATION
// ============================================================

#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

// ── KONFIGURASI ─────────────────────────────────────────────
const char* WIFI_SSID = "AiCI CRD";
const char* WIFI_PASSWORD = "aiciui_2025";

// GANTI URL INI DENGAN URL LARAVEL ANDA!
const char* API_BASE_URL = "http://192.168.0.154:8000/api/v1";  // Ganti dengan IP komputer Anda

const char* NTP_SERVER = "id.pool.ntp.org";
const long GMT_OFFSET = 7 * 3600;
const int DST_OFFSET = 0;

// Mode System
enum Mode {
  MODE_ATTENDANCE,
  MODE_REGISTRATION
};

Mode currentMode = MODE_ATTENDANCE;

// Attendance Settings (akan di-sync dari server)
String checkInStart = "19:45"; // Awal absen masuk
String checkInEnd = "19:55"; // Akhir absen masuk (10 menit)
String checkOutStart = "20:16"; // Awal absen keluar
String checkOutEnd = "20:26"; // Akhir absen keluar (10 menit)
String lateThreshold = "19:50"; // Batas telat (mid‑point)

const unsigned long SCAN_DELAY_MS = 10000;
const unsigned long MODE_CHECK_INTERVAL = 2000;  // Check mode every 2 seconds
const unsigned long SETTINGS_SYNC_INTERVAL = 300000;  // Sync settings every 5 minutes

String lastUID = "";
unsigned long lastScanTime = 0;
unsigned long lastModeCheck = 0;
unsigned long lastSettingsSync = 0;

#define RST_PIN 4
#define SS_PIN 5
#define BUZZER 2

MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ── BUZZER ─────────────────────────────────────────────────
void bunyiBerhasil() {
  tone(BUZZER, 1000, 120); delay(150);
  tone(BUZZER, 1400, 120); delay(150);
  tone(BUZZER, 1800, 200); delay(250);
  noTone(BUZZER);
}

void bunyiGagal() {
  tone(BUZZER, 400, 300); delay(400);
  tone(BUZZER, 400, 300); delay(400);
  noTone(BUZZER);
}

void bunyiWarning() {
  tone(BUZZER, 600, 500); delay(600);
  noTone(BUZZER);
}

// ── LCD ────────────────────────────────────────────────────
void tampilLCD(String baris1, String baris2 = "") {
  lcd.clear();
  lcd.setCursor(0, 0);
  int pad1 = (16 - baris1.length()) / 2;
  for (int i = 0; i < pad1; i++) lcd.print(" ");
  lcd.print(baris1);
  
  if (baris2 != "") {
    lcd.setCursor(0, 1);
    int pad2 = (16 - baris2.length()) / 2;
    for (int i = 0; i < pad2; i++) lcd.print(" ");
    lcd.print(baris2);
  }
}

void tampilJam() {
  struct tm t;
  if (!getLocalTime(&t)) {
    tampilLCD("Sistem Absensi", "NTP Error");
    return;
  }
  
  char buf1[17], buf2[17];
  strftime(buf1, sizeof(buf1), "%d/%m/%Y", &t);
  strftime(buf2, sizeof(buf2), "%H:%M:%S", &t);
  
  lcd.clear();
  lcd.setCursor(0, 0); 
  lcd.print(buf1);
  
  // Show mode indicator
  if (currentMode == MODE_REGISTRATION) {
    lcd.setCursor(14, 0);
    lcd.print("[R]");
  }
  
  lcd.setCursor(0, 1); 
  lcd.print(buf2);
}

// ── RFID ───────────────────────────────────────────────────
String bacaUID() {
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  return uid;
}

String tentukanTipeAbsen(struct tm& t) {
  char jamStr[6];
  strftime(jamStr, sizeof(jamStr), "%H:%M", &t);
  String currentTime = String(jamStr);
  
  if (currentTime >= checkInStart && currentTime <= checkInEnd) {
    return "in";
  } else if (currentTime >= checkOutStart && currentTime <= checkOutEnd) {
    return "out";
  }
  return "blocked";
}

// ── API CALLS ──────────────────────────────────────────────
void checkMode() {
  if (WiFi.status() != WL_CONNECTED) return;
  
  HTTPClient http;
  String url = String(API_BASE_URL) + "/rfid/mode";
  
  http.begin(url);
  int code = http.GET();
  
  if (code == 200) {
    String payload = http.getString();
    StaticJsonDocument<200> doc;
    DeserializationError error = deserializeJson(doc, payload);
    
    if (!error) {
      String mode = doc["mode"].as<String>(); // Fix ambiguous operator error on ESP32
      
      if (mode == "registration") {
        if (currentMode != MODE_REGISTRATION) {
          currentMode = MODE_REGISTRATION;
          Serial.println(">>> Switching to REGISTRATION mode");
          tampilLCD("Mode Registrasi", "Scan Kartu Baru");
          bunyiWarning();
          delay(2000);
        }
      } else {
        if (currentMode != MODE_ATTENDANCE) {
          currentMode = MODE_ATTENDANCE;
          Serial.println(">>> Switching to ATTENDANCE mode");
        }
      }
    }
  } else {
    Serial.print(">>> checkMode FAIL, code: ");
    Serial.println(code);
  }
  
  http.end();
}

void syncSettings() {
  if (WiFi.status() != WL_CONNECTED) return;
  
  HTTPClient http;
  String url = String(API_BASE_URL) + "/rfid/settings";
  
  http.begin(url);
  int code = http.GET();
  
  if (code == 200) {
    String payload = http.getString();
    StaticJsonDocument<300> doc;
    DeserializationError error = deserializeJson(doc, payload);
    
    if (!error && doc["success"]) {
      checkInStart = doc["check_in_start"].as<String>();
      checkInEnd = doc["check_in_end"].as<String>();
      checkOutStart = doc["check_out_start"].as<String>();
      checkOutEnd = doc["check_out_end"].as<String>();
      lateThreshold = doc["late_threshold"].as<String>();
      
      Serial.println(">>> Settings synced successfully");
    }
  } else {
    Serial.print(">>> syncSettings FAIL, code: ");
    Serial.println(code);
  }
  
  http.end();
}

String kirimRegistrasi(String uid) {
  if (WiFi.status() != WL_CONNECTED) return "NOWIFI";
  
  HTTPClient http;
  String url = String(API_BASE_URL) + "/rfid/register";
  
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  
  StaticJsonDocument<100> doc;
  doc["rfid_uid"] = uid;
  
  String requestBody;
  serializeJson(doc, requestBody);
  
  int code = http.POST(requestBody);
  String resp = "ERROR";
  
  if (code == 200) {
    String payload = http.getString();
    StaticJsonDocument<200> responseDoc;
    DeserializationError error = deserializeJson(responseDoc, payload);
    
    if (!error && responseDoc["success"]) {
      resp = responseDoc["message"].as<String>(); // Fix ambiguous operator error on ESP32
    }
  }
  
  http.end();
  return resp;
}

String kirimAbsensi(String uid, String type) {
  if (WiFi.status() != WL_CONNECTED) return "NOWIFI";
  
  HTTPClient http;
  String url = String(API_BASE_URL) + "/attendance/scan";
  
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  
  StaticJsonDocument<150> doc;
  doc["rfid_uid"] = uid;
  doc["type"] = type;
  
  String requestBody;
  serializeJson(doc, requestBody);
  
  int code = http.POST(requestBody);
  String resp = "ERROR";
  
  if (code == 200 || code == 400 || code == 404) {
    String payload = http.getString();
    StaticJsonDocument<300> responseDoc;
    DeserializationError error = deserializeJson(responseDoc, payload);
    
    if (!error) {
      resp = responseDoc["code"].as<String>(); // Fix ambiguous operator error on ESP32
    }
  } else {
    Serial.print(">>> kirimAbsensi FAIL, HTTP: ");
    Serial.println(code);
  }
  
  http.end();
  return resp;
}

void prosesResponRegistrasi(String resp) {
  Serial.println("RESP: " + resp);
  
  if (resp == "REGISTER_OK") {
    tampilLCD("Kartu Terdaftar", "Assign di Web");
    bunyiBerhasil();
  } else if (resp == "NOWIFI") {
    tampilLCD("No WiFi", "Cek Koneksi");
    bunyiGagal();
  } else {
    tampilLCD("Error", resp);
    bunyiGagal();
  }
  delay(3000);
}

void prosesResponAbsensi(String resp) {
  Serial.println("RESP: " + resp);
  
  if (resp == "BERHASIL_MASUK") {
    tampilLCD("Selamat Datang", "Absen Masuk OK");
    bunyiBerhasil();
  } else if (resp == "BERHASIL_PULANG") {
    tampilLCD("Sampai Jumpa", "Absen Pulang OK");
    bunyiBerhasil();
  } else if (resp == "SUDAH_MASUK") {
    tampilLCD("Sudah Absen", "Masuk Hari Ini");
    bunyiWarning();
  } else if (resp == "SUDAH_PULANG") {
    tampilLCD("Sudah Absen", "Pulang Hari Ini");
    bunyiWarning();
  } else if (resp == "BELUM_MASUK") {
    tampilLCD("Belum Masuk", "Absen Masuk Dulu");
    bunyiGagal();
  } else if (resp == "NOTREGISTER") {
    tampilLCD("Kartu", "Tidak Terdaftar");
    bunyiGagal();
  } else if (resp == "NOWIFI") {
    tampilLCD("No WiFi", "Cek Koneksi");
    bunyiGagal();
  } else {
    tampilLCD("Error", resp);
    bunyiGagal();
  }
  delay(3000);
}

void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("WiFi: ");
  int i = 0;
  while (WiFi.status() != WL_CONNECTED && i < 20) {
    delay(500);
    Serial.print(".");
    i++;
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi OK: " + WiFi.localIP().toString());
  } else {
    Serial.println("WiFi GAGAL");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("=== ABSENSI v3.0 DATABASE ===");
  
  SPI.begin();
  rfid.PCD_Init();
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  pinMode(BUZZER, OUTPUT);
  
  tampilLCD("Booting", "v3.0");
  delay(1000);
  
  connectWiFi();
  
  // NTP
  configTime(GMT_OFFSET, DST_OFFSET, "id.pool.ntp.org", "pool.ntp.org");
  delay(3000);
  
  struct tm t;
  if (getLocalTime(&t)) {
    Serial.printf("NTP OK: %02d/%02d/%04d %02d:%02d:%02d\n", 
      t.tm_mday, t.tm_mon+1, t.tm_year+1900, t.tm_hour, t.tm_min, t.tm_sec);
  }
  
  // Sync settings
  // syncSettings(); // MATIKAN SEMENTARA UNTUK TESTING
  
  Serial.println("=== SIAP ===");
}

void loop() {
  unsigned long now = millis();
  
  // Check mode periodically
  if (now - lastModeCheck >= MODE_CHECK_INTERVAL) {
    checkMode();
    lastModeCheck = now;
  }
  
  // Sync settings periodically
  // if (now - lastSettingsSync >= SETTINGS_SYNC_INTERVAL) {
  //   syncSettings();
  //   lastSettingsSync = now;
  // }
  
  tampilJam();
  
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) {
    delay(200);
    return;
  }
  
  String uid = bacaUID();
  
  if (uid == lastUID && (now - lastScanTime) < SCAN_DELAY_MS) {
    tampilLCD("Tunggu", "10 Detik");
    bunyiWarning();
    delay(2000);
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
    return;
  }
  
  lastUID = uid;
  lastScanTime = now;
  
  Serial.println("UID: " + uid);
  Serial.println("Mode: " + String(currentMode == MODE_REGISTRATION ? "REGISTRATION" : "ATTENDANCE"));
  
  // MODE REGISTRASI
  if (currentMode == MODE_REGISTRATION) {
    tampilLCD("Proses", uid);
    String resp = kirimRegistrasi(uid);
    prosesResponRegistrasi(resp);
    
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    return;
  }
  
  // MODE ABSENSI
  struct tm t;
  if (!getLocalTime(&t)) {
    tampilLCD("NTP Error", "Restart");
    delay(3000);
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
    return;
  }
  
  String type = tentukanTipeAbsen(t);
  
  if (type == "blocked") {
    char jamStr[9];
    strftime(jamStr, sizeof(jamStr), "%H:%M:%S", &t);
    tampilLCD("Luar Jam", jamStr);
    bunyiGagal();
    delay(3000);
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1();
    return;
  }
  
  Serial.println("Type: " + type);
  
  tampilLCD("Proses", uid);
  String resp = kirimAbsensi(uid, type);
  prosesResponAbsensi(resp);
  
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}