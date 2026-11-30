#include <WiFi.h>
#include <WiFiUdp.h>

const bool HOST = false;  // ESP32 A: true, ESP32 B: false

const char WIFI_NAME[] = "PongTest";
const char WIFI_PASSWORD[] = "PongTest123";
const int UDP_PORT = 4210;

const IPAddress IP_A(192, 168, 4, 1);
const IPAddress IP_B(192, 168, 4, 50);
const IPAddress MASK(255, 255, 255, 0);

WiFiUDP udp;
bool ready = false;
bool firstSent = false;
bool firstReceived = false;

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, 16, 17);  // GPIO16 = RX, GPIO17 = TX
  Serial2.setTimeout(30);

  if (HOST) {
    WiFi.mode(WIFI_AP);

    if (!WiFi.softAPConfig(IP_A, IP_A, MASK) ||
        !WiFi.softAP(WIFI_NAME, WIFI_PASSWORD)) {
      Serial.println("Nepavyko sukurti PongTest tinklo");
      return;
    }

    Serial.println("ESP32 A sukure PongTest tinkla");
  } else {
    WiFi.mode(WIFI_STA);

    if (!WiFi.config(IP_B, IP_A, MASK)) {
      Serial.println("Nepavyko nustatyti ESP32 B IP adreso");
      return;
    }

    WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
    Serial.println("ESP32 B jungiasi prie PongTest");

    while (WiFi.status() != WL_CONNECTED) {
      delay(250);
    }

    Serial.println("ESP32 B prisijunge prie PongTest");
  }

  ready = udp.begin(UDP_PORT);
  Serial.println(ready ? "UDP paruostas" : "Nepavyko paleisti UDP");
}

void loop() {
  if (!ready) {
    delay(100);
    return;
  }

  // Uno -> ESP32 -> Wi-Fi
  if (Serial2.available()) {
    String line = Serial2.readStringUntil('\n');
    line.trim();

    const char* expected = HOST ? "S " : "I ";
    IPAddress target = HOST ? IP_B : IP_A;

    if (line.startsWith(expected) && udp.beginPacket(target, UDP_PORT)) {
      udp.print(line);

      if (udp.endPacket() && !firstSent) {
        Serial.print("Is Uno gauta ir per Wi-Fi issiusta: ");
        Serial.println(line);
        firstSent = true;
      }
    }
  }

  // Wi-Fi -> ESP32 -> Uno
  if (udp.parsePacket() > 0) {
    char packet[32];
    int length = udp.read(packet, sizeof(packet) - 1);

    if (length > 0) {
      packet[length] = '\0';
      Serial2.println(packet);

      if (!firstReceived) {
        Serial.print("Per Wi-Fi gauta ir perduota Uno: ");
        Serial.println(packet);
        firstReceived = true;
      }
    }
  }
}