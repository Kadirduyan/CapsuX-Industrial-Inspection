#include <Servo.h>

const int sensorPin  = 2;   // TCRT5000 D0 pini
const int servoPin   = 9;   // SG90 Turuncu/Sarı sinyal pini

const int ACIK_ACI   = 90;  // Sağlam / Normal Konum: Kol HAVADA AÇIK (İlaç düz geçer)
const int KAPALI_ACI = 0;   // Hatalı / Red Konumu: Videodakinin TAM TERSİ yöne 90° iner (90° -> 0°, yolu kapatır)

volatile bool kapsulAlgilandiBayrak = false;
volatile unsigned long sonTetikMs = 0;      // Son geçerli tetiğin zamanı (ISR içinde güncellenir)
const unsigned long TETIK_KILIT_MS = 600;   // Tek ilacın çift tetik üretmesini engelleyen kilit süresi
bool sistemAktif = true;
Servo ayiriciMotor;
String gelenSatir = "";

void komutIsle(String satir) {
  satir.trim();
  if (satir.length() == 0) {
    return;
  }

  // İnce ayar gerekirse canlı açı testi ("A:120" gibi)
  if (satir.startsWith("A:")) {
    int aci = constrain(satir.substring(2).toInt(), 0, 180);
    ayiriciMotor.write(aci);
    Serial.print("DURUM: SERVO_ACI=");
    Serial.println(aci);
    return;
  }

  char cmd = satir.charAt(0);
  if (cmd == 'S') {
    sistemAktif = true;
    ayiriciMotor.write(ACIK_ACI);
    Serial.println("DURUM: SISTEM_AKTIF");
  }
  else if (cmd == 'E') {
    sistemAktif = false;
    ayiriciMotor.write(ACIK_ACI);
    Serial.println("DURUM: ACIL_DURDURULDU");
  }
  else if (cmd == 'C') {
    ayiriciMotor.write(ACIK_ACI);
    Serial.println("DURUM: KALIBRE_EDILDI");
  }
  else if (cmd == 'G') {
    // Sağlam ilaç: Kol yukarıda açık kalır
    ayiriciMotor.write(ACIK_ACI);
    Serial.println("KABUL");
  }
  else if (cmd == 'R') {
    // Hatalı ilaç: Kol aşağı iner (90°), ilacı Kırmızı Kutuya saptırır, tekrar yukarı (180°) kalkar
    ayiriciMotor.write(KAPALI_ACI);
    delay(650);
    ayiriciMotor.write(ACIK_ACI);
    Serial.println("RED");
  }
}

void setup() {
  Serial.begin(9600);
  pinMode(sensorPin, INPUT);

  // Başlangıçta kolu YUKARI AÇIK (180°) konuma kaldır
  ayiriciMotor.attach(servoPin);
  ayiriciMotor.write(ACIK_ACI);

  attachInterrupt(digitalPinToInterrupt(sensorPin), kapsulGordu, FALLING);

  Serial.println("SISTEM_BASLATILDI");
}

void loop() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (gelenSatir.length() > 0) {
        komutIsle(gelenSatir);
        gelenSatir = "";
      }
    } else if (gelenSatir.length() < 32) {
      gelenSatir += c;
    }
  }

  if (kapsulAlgilandiBayrak) {
    if (sistemAktif) {
      Serial.println("KAPSUL_GELDI");
    }
    kapsulAlgilandiBayrak = false;
  }
}

void kapsulGordu() {
  // Aynı ilaç sensörden geçerken birden fazla FALLING kenar üretebilir (ölçüm: ~253 ms arayla 2 tetik).
  // Son geçerli tetikten 600 ms geçmeden gelen kenarlar yok sayılır.
  unsigned long simdi = millis();
  if (simdi - sonTetikMs >= TETIK_KILIT_MS) {
    sonTetikMs = simdi;
    kapsulAlgilandiBayrak = true;
  }
}
