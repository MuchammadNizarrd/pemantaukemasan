/**
 * Program Monitoring Produk dalam Kemasan (VERSI DIMODIFIKASI)
 * Menggunakan ESP32, DHT22, MQ-135, OLED Display, dan Telegram Bot
 * 
 * Fungsi: Memantau suhu, kelembapan, dan gas berbahaya dari produk dalam kemasan,
 * menampilkan hasilnya pada layar OLED, dan mengirim notifikasi ke Telegram
 * dengan peningkatan fitur peringatan dan tampilan emoji saat bahaya
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>

// Konfigurasi WiFi - GANTI DENGAN KREDENSIAL ANDA
const char* ssid = "vivo 1807";
const char* password = "limalimalimalimalimalima";

// Konfigurasi Telegram Bot - GANTI DENGAN TOKEN BOT ANDA
#define BOT_TOKEN "8172789036:AAFRD58rmPQIpu5QHU2jtw5ZDpaQLHZDZxY"
// ID Chat Telegram - GANTI DENGAN ID CHAT ANDA
#define CHAT_ID "5980734273"

// Inisialisasi WiFiClientSecure dan Telegram Bot
WiFiClientSecure secured_client;
UniversalTelegramBot bot(BOT_TOKEN, secured_client);

// Definisi pin dan konstanta
#define BUZZER_PIN 12     // Pin untuk buzzer
#define DHT_PIN 4         // Pin DHT22
#define MQ135_PIN 32      // Pin analog untuk MQ-135
#define DHT_TYPE DHT22    // Tipe sensor DHT
#define SDA_PIN 21        // Pin SDA untuk I2C OLED (default untuk ESP32)
#define SCL_PIN 19        // Pin SCL untuk I2C OLED (default untuk ESP32)

// Konfigurasi OLED
#define SCREEN_WIDTH 128  // Lebar OLED dalam pixel
#define SCREEN_HEIGHT 64  // Tinggi OLED dalam pixel
#define OLED_RESET -1     // Reset pin (-1 jika berbagi reset Arduino)
#define SCREEN_ADDRESS 0x3C // Alamat I2C OLED (biasanya 0x3C atau 0x3D)

// Inisialisasi objek
DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// Variabel untuk menyimpan data sensor
float temperature = 0.0;
float humidity = 0.0;
int gasValue = 0;
String gasStatus = "";

// Variabel untuk manajemen waktu
unsigned long lastTelegramUpdate = 0;
unsigned long telegramUpdateInterval = 60000; // Update Telegram setiap 1 menit
unsigned long lastAlertTime = 0;
unsigned long alertCooldown = 300000; // Cooldown alert 5 menit
unsigned long lastBuzzerToggle = 0;
unsigned long buzzerInterval = 500;   // Interval buzzer 500ms (0.5 detik)

// Status kondisi sistem
String lastGasStatus = "";
bool alertSent = false;
bool buzzerState = false;
bool emergencyMode = false;
int warningAnimationState = 0;
unsigned long lastAnimationChange = 0;
unsigned long animationInterval = 300;  // Interval perubahan animasi 300ms

// Konfigurasi untuk deteksi gas berbahaya
#define GAS_NORMAL_THRESHOLD 800    // Batas aman
#define GAS_WARNING_THRESHOLD 1100  // Batas peringatan
#define MAX_WARNING_ANIMATIONS 4    // Jumlah frame animasi peringatan

void setup() {
  Serial.begin(115200);
  
  // Inisialisasi I2C dengan pin SDA dan SCL yang ditentukan
  Wire.begin(SDA_PIN, SCL_PIN);
  
  // Inisialisasi sensor DHT22
  dht.begin();
  
  // Inisialisasi pin MQ-135 dan buzzer
  pinMode(MQ135_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);  // Pastikan buzzer mati saat startup
  
  // Inisialisasi OLED
  if(!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("SSD1306 allocation failed"));
    for(;;); // Jangan lanjutkan jika gagal inisialisasi
  }
  
  // Tampilkan logo startup pada OLED
  displayStartupLogo();
  delay(2000);
  
  // Hubungkan ke WiFi
  setupWiFi();
  
  // Skip certificate verification (Gunakan hanya untuk pengembangan)
  secured_client.setInsecure();
  
  // Kirim pesan awal ke Telegram
  if (WiFi.status() == WL_CONNECTED) {
    bot.sendMessage(CHAT_ID, "✅ Sistem Monitoring Produk Kemasan telah dimulai! Monitoring aktif.", "");
  }
  
  delay(1000);
}

void displayStartupLogo() {
  display.clearDisplay();
  
  // Judul
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(8, 0);
  display.println(F("SISTEM MONITORING"));
  display.setCursor(16, 10);
  display.println(F("PRODUK KEMASAN"));
  
  // Gambar kotak kemasan
  display.drawRect(44, 25, 40, 30, SSD1306_WHITE);
  display.drawLine(44, 25, 54, 20, SSD1306_WHITE);
  display.drawLine(84, 25, 94, 20, SSD1306_WHITE);
  display.drawLine(54, 20, 94, 20, SSD1306_WHITE);
  display.drawLine(84, 25, 94, 20, SSD1306_WHITE);
  
  // Gambar sensor
  display.fillCircle(64, 45, 8, SSD1306_WHITE);
  display.fillCircle(64, 45, 6, SSD1306_BLACK);
  display.drawLine(64, 37, 64, 35, SSD1306_WHITE);
  display.drawLine(72, 45, 74, 45, SSD1306_WHITE);
  display.drawLine(64, 53, 64, 55, SSD1306_WHITE);
  display.drawLine(56, 45, 54, 45, SSD1306_WHITE);
  
  display.display();
}

void setupWiFi() {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println(F("Menghubungkan ke WiFi"));
  display.println(ssid);
  display.display();
  
  Serial.print("Menghubungkan ke WiFi: ");
  Serial.println(ssid);
  
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    display.print(".");
    display.display();
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nTerhubung ke WiFi");
    display.println("\nTerhubung!");
    display.println("IP: " + WiFi.localIP().toString());
    display.display();
    delay(1000);
  } else {
    Serial.println("\nGagal terhubung ke WiFi");
    display.println("\nGagal terhubung!");
    display.println("Melanjutkan tanpa Telegram");
    display.display();
    delay(2000);
  }
}

void loop() {
  // Baca data dari sensor DHT22
  readDHTSensor();
  
  // Baca data dari sensor MQ-135
  readMQ135Sensor();
  
  // Tampilkan data di Serial Monitor untuk debugging
  printToSerial();
  
  // Kelola mode darurat jika terdeteksi kondisi berbahaya
  manageEmergencyMode();
  
  // Tampilkan data di OLED sesuai dengan mode (normal atau darurat)
  if (emergencyMode) {
    updateEmergencyDisplay();
  } else {
    updateNormalDisplay();
  }
  
  // Periksa status WiFi dan kirim update Telegram jika perlu
  if (WiFi.status() == WL_CONNECTED) {
    // Kirim laporan berkala ke Telegram
    if (millis() - lastTelegramUpdate > telegramUpdateInterval) {
      sendTelegramUpdate();
      lastTelegramUpdate = millis();
    }
    
    // Kirim peringatan jika status gas berubah menjadi BAHAYA
    if (gasStatus == "BAHAYA" && (lastGasStatus != "BAHAYA" || (millis() - lastAlertTime > alertCooldown && !alertSent))) {
      sendGasAlert();
      lastAlertTime = millis();
      alertSent = true;
    } else if (gasStatus != "BAHAYA") {
      alertSent = false;
    }
  }
  
  // Simpan status gas saat ini untuk dibandingkan di iterasi berikutnya
  lastGasStatus = gasStatus;
  
  // Tunggu sebelum membaca kembali (lebih responsif dalam mode darurat)
  delay(emergencyMode ? 100 : 1000);
}

void readDHTSensor() {
  // Baca kelembapan dan suhu
  humidity = dht.readHumidity();
  temperature = dht.readTemperature();
  
  // Periksa apakah pembacaan valid
  if (isnan(humidity) || isnan(temperature)) {
    Serial.println(F("Gagal membaca dari sensor DHT!"));
    humidity = 0.0;
    temperature = 0.0;
  }
}

void readMQ135Sensor() {
  // Baca nilai analog dari MQ-135
  gasValue = analogRead(MQ135_PIN);
  
  // Interpretasi nilai gas
  if (gasValue < GAS_NORMAL_THRESHOLD) {
    gasStatus = "BAIK";
  } else if (gasValue < GAS_WARNING_THRESHOLD) {
    gasStatus = "NORMAL";
  } else {
    gasStatus = "BAHAYA";
  }
}

void manageEmergencyMode() {
  // Aktifkan mode darurat jika kondisi berbahaya terdeteksi
  if (gasStatus == "BAHAYA") {
    emergencyMode = true;
    
    // Kelola animasi peringatan
    if (millis() - lastAnimationChange > animationInterval) {
      warningAnimationState = (warningAnimationState + 1) % MAX_WARNING_ANIMATIONS;
      lastAnimationChange = millis();
    }
    
    // Kelola buzzer dengan mode beep
    if (millis() - lastBuzzerToggle > buzzerInterval) {
      buzzerState = !buzzerState;
      digitalWrite(BUZZER_PIN, buzzerState ? HIGH : LOW);
      lastBuzzerToggle = millis();
    }
  } else {
    // Nonaktifkan mode darurat jika kondisi normal
    emergencyMode = false;
    digitalWrite(BUZZER_PIN, LOW);  // Pastikan buzzer mati
    buzzerState = false;
  }
}

void printToSerial() {
  Serial.println(F("==== DATA MONITORING ===="));
  Serial.print(F("Suhu: "));
  Serial.print(temperature);
  Serial.println(F(" C"));
  
  Serial.print(F("Kelembapan: "));
  Serial.print(humidity);
  Serial.println(F(" %"));
  
  Serial.print(F("Gas (MQ-135): "));
  Serial.print(gasValue);
  Serial.print(F(" - Status: "));
  Serial.println(gasStatus);
  
  if (emergencyMode) {
    Serial.println(F("MODE DARURAT AKTIF!"));
  }
  
  Serial.println();
}

void updateNormalDisplay() {
  display.clearDisplay();
  
  // Judul
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println(F("INFO PRODUK KEMASAN"));
  display.drawLine(0, 10, display.width(), 10, SSD1306_WHITE);
  
  // Tampilkan suhu dengan ikon
  display.setCursor(0, 14);
  display.print(F("Suhu: "));
  display.print(temperature, 1);
  display.println(F(" C"));
  drawThermometerIcon(105, 14);
  
  // Tampilkan kelembapan dengan ikon
  display.setCursor(0, 24);
  display.print(F("Kelembapan: "));
  display.print(humidity, 1);
  display.println(F(" %"));
  drawDropIcon(105, 24);
  
  // Tampilkan nilai gas dengan ikon
  display.setCursor(0, 34);
  display.print(F("Gas: "));
  display.println(gasValue);
  drawGasIcon(105, 34);
  
  // Tampilkan status gas
  display.setCursor(0, 46);
  display.print(F("Status: "));
  
  // Tampilkan status dengan warna berbeda berdasarkan kondisi
  if (gasStatus == "BAIK") {
    display.println(gasStatus);
    drawSmileIcon(105, 46);
  } else if (gasStatus == "NORMAL") {
    display.println(gasStatus);
    drawNeutralIcon(105, 46);
  }
  
  // Tampilkan status WiFi di bagian bawah
  display.setCursor(0, 56);
  if (WiFi.status() == WL_CONNECTED) {
    display.print(F("WiFi: "));
    display.print(WiFi.RSSI());
    display.print(F("dBm"));
    drawWifiIcon(105, 56);
  } else {
    display.print(F("WiFi: Disconnected"));
    drawNoWifiIcon(105, 56);
  }
  
  display.display();
}

void updateEmergencyDisplay() {
  display.clearDisplay();
  
  // Tampilkan peringatan besar
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  
  // Kedipkan teks BAHAYA
  if ((millis() / 500) % 2 == 0) {
    display.setCursor(16, 2);
    display.println(F("BAHAYA!"));
  }
  
  // Tampilkan informasi gas dalam ukuran lebih besar
  display.setTextSize(1);
  display.setCursor(10, 25);
  display.print(F("Gas: "));
  display.setTextSize(2);
  display.println(gasValue);
  
  // Tampilkan emoji peringatan yang beranimasi
  drawWarningEmoji();
  
  display.display();
}

void drawWarningEmoji() {
  // Animasi peringatan dengan beberapa frame berbeda
  switch (warningAnimationState) {
    case 0:
      // Frame 1: Kotak peringatan dengan segitiga
      display.fillRect(85, 25, 40, 35, SSD1306_WHITE);
      display.fillTriangle(105, 30, 95, 45, 115, 45, SSD1306_BLACK);
      display.fillRect(104, 34, 2, 8, SSD1306_WHITE);
      display.fillRect(104, 44, 2, 2, SSD1306_WHITE);
      break;
      
    case 1:
      // Frame 2: Wajah sedih ukuran besar
      display.fillCircle(105, 42, 18, SSD1306_WHITE);
      display.fillCircle(105, 42, 16, SSD1306_BLACK);
      
      // Mata X kiri
      display.drawLine(95, 36, 100, 41, SSD1306_WHITE);
      display.drawLine(95, 41, 100, 36, SSD1306_WHITE);
      
      // Mata X kanan
      display.drawLine(110, 36, 115, 41, SSD1306_WHITE);
      display.drawLine(110, 41, 115, 36, SSD1306_WHITE);
      
      // Mulut sedih
      display.fillCircle(105, 50, 8, SSD1306_WHITE);
      display.fillRect(97, 42, 16, 8, SSD1306_BLACK);
      break;
      
    case 2:
      // Frame 3: Tampilkan teks "GAS" yang berkedip
      display.setTextSize(2);
      display.fillRect(85, 25, 40, 35, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
      display.setCursor(88, 35);
      display.print(F("GAS"));
      display.setTextColor(SSD1306_WHITE);
      break;
      
    case 3:
      // Frame 4: Tampilkan simbol tengkorak
      display.drawRoundRect(90, 25, 30, 35, 5, SSD1306_WHITE);
      
      // Gambar tengkorak
      display.fillRoundRect(95, 30, 20, 15, 5, SSD1306_WHITE);
      display.fillCircle(100, 36, 3, SSD1306_BLACK);
      display.fillCircle(110, 36, 3, SSD1306_BLACK);
      
      // Gigi
      for (int i = 0; i < 4; i++) {
        display.drawLine(97 + i*5, 45, 97 + i*5, 50, SSD1306_WHITE);
      }
      display.drawLine(95, 45, 115, 45, SSD1306_WHITE);
      break;
  }
  
  // Tambahkan panah peringatan di bagian bawah layar
  if ((millis() / 200) % 2 == 0) {
    display.fillTriangle(3, 55, 125, 55, 64, 63, SSD1306_WHITE);
    display.fillTriangle(8, 55, 120, 55, 64, 61, SSD1306_BLACK);
  }
}

void drawThermometerIcon(int x, int y) {
  display.drawCircle(x, y+5, 3, SSD1306_WHITE);
  display.drawLine(x, y+2, x, y-4, SSD1306_WHITE);
  display.drawLine(x-1, y-4, x+1, y-4, SSD1306_WHITE);
}

void drawDropIcon(int x, int y) {
  display.drawTriangle(x, y, x-3, y+5, x+3, y+5, SSD1306_WHITE);
  display.drawCircle(x, y+6, 3, SSD1306_WHITE);
}

void drawGasIcon(int x, int y) {
  display.drawRoundRect(x-4, y, 8, 5, 2, SSD1306_WHITE);
  display.drawLine(x, y+5, x, y+7, SSD1306_WHITE);
  display.drawLine(x-3, y+7, x+3, y+7, SSD1306_WHITE);
}

void drawSmileIcon(int x, int y) {
  display.drawCircle(x, y+4, 5, SSD1306_WHITE);
  display.drawPixel(x-2, y+2, SSD1306_WHITE);
  display.drawPixel(x+2, y+2, SSD1306_WHITE);
  
  // Mulut tersenyum
  display.drawPixel(x-2, y+5, SSD1306_WHITE);
  display.drawPixel(x-1, y+6, SSD1306_WHITE);
  display.drawPixel(x, y+6, SSD1306_WHITE);
  display.drawPixel(x+1, y+6, SSD1306_WHITE);
  display.drawPixel(x+2, y+5, SSD1306_WHITE);
}

void drawNeutralIcon(int x, int y) {
  display.drawCircle(x, y+4, 5, SSD1306_WHITE);
  display.drawPixel(x-2, y+2, SSD1306_WHITE);
  display.drawPixel(x+2, y+2, SSD1306_WHITE);
  
  // Mulut netral
  display.drawLine(x-2, y+6, x+2, y+6, SSD1306_WHITE);
}

void drawWifiIcon(int x, int y) {
  display.drawCircle(x, y+3, 6, SSD1306_WHITE);
  display.drawCircle(x, y+3, 4, SSD1306_WHITE);
  display.drawCircle(x, y+3, 2, SSD1306_WHITE);
  display.drawPixel(x, y+3, SSD1306_WHITE);
}

void drawNoWifiIcon(int x, int y) {
  display.drawCircle(x, y+3, 6, SSD1306_WHITE);
  display.drawLine(x-5, y-2, x+5, y+8, SSD1306_WHITE);
}

void sendTelegramUpdate() {
  String message = "📊 *LAPORAN PRODUK KEMASAN*\n\n";
  message += "🌡️ Suhu: " + String(temperature, 1) + " °C\n";
  message += "💧 Kelembapan: " + String(humidity, 1) + " %\n";
  message += "🌫️ Gas: " + String(gasValue) + "\n";
  message += "📝 Status: " + gasStatus;
  
  bot.sendMessage(CHAT_ID, message, "Markdown");
  Serial.println("Laporan dikirim ke Telegram");
}

void sendGasAlert() {
  String alertMessage = "⚠️ *PERINGATAN BAHAYA!* ⚠️\n\n";
  alertMessage += "Terdeteksi gas berbahaya pada produk kemasan!\n";
  alertMessage += "🌡️ Suhu: " + String(temperature, 1) + " °C\n";
  alertMessage += "💧 Kelembapan: " + String(humidity, 1) + " %\n";
  alertMessage += "🌫️ Gas: " + String(gasValue) + " (LEVEL BERBAHAYA!)\n\n";
  alertMessage += "⚠️ SEGERA PERIKSA KONDISI PRODUK! ⚠️";
  
  bot.sendMessage(CHAT_ID, alertMessage, "Markdown");
  Serial.println("Peringatan gas berbahaya dikirim ke Telegram");
}