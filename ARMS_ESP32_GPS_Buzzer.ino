/*
 * ARMS ESP32 + NEO-6M GPS + passive buzzer
 *
 * Wiring
 *   NEO-6M TX  -> ESP32 GPIO16 (RX2)
 *   NEO-6M RX  -> ESP32 GPIO17 (TX2)
 *   NEO-6M VCC -> ESP32 3V3
 *   NEO-6M GND -> ESP32 GND
 *   Buzzer +   -> ESP32 GPIO26
 *   Buzzer -   -> ESP32 GND
 *
 * Serial output for the ARMS Windows application
 *   DEVICE:ESP32-A1B2C3D4E5F6
 *   DATA:latitude,longitude,speed_kmh,satellites,hdop
 *   SATELLITES:number
 *   NOFIX
 *
 * Buzzer meanings
 *   Two medium beeps: NEO-6M has started communicating
 *   N short beeps: N satellites are visible
 *   One long low beep: zero satellites
 */

#include <TinyGPSPlus.h>
#include <ESP.h>

static const uint8_t GPS_RX_PIN = 16;
static const uint8_t GPS_TX_PIN = 17;
static const uint8_t BUZZER_PIN = 26;

static const uint32_t USB_BAUD = 115200;
static const uint32_t GPS_BAUD = 9600;

static const uint32_t REPORT_INTERVAL_MS = 1000;
static const uint32_t GPS_DISCONNECT_MS = 5000;
static const uint32_t SATELLITE_STABLE_MS = 2000;
static const uint32_t SATELLITE_ANNOUNCE_COOLDOWN_MS = 10000;

TinyGPSPlus gps;
HardwareSerial gpsSerial(2);
char deviceId[24];

struct BuzzerPattern {
  bool active;
  bool toneOn;
  int beepsRemaining;
  uint16_t frequency;
  uint16_t onTimeMs;
  uint16_t offTimeMs;
  uint32_t phaseStartedMs;
};

BuzzerPattern buzzer = {false, false, 0, 0, 0, 0, 0};

bool neoConnected = false;
uint32_t lastGpsByteMs = 0;
uint32_t lastReportMs = 0;

int satelliteCandidate = -1;
int announcedSatellites = -1;
int pendingSatelliteBeeps = -1;
uint32_t satelliteCandidateSinceMs = 0;
uint32_t lastSatelliteAnnouncementMs = 0;

void startBuzzerPattern(int beepCount,
                        uint16_t frequency,
                        uint16_t onTimeMs,
                        uint16_t offTimeMs) {
  if (beepCount <= 0) {
    return;
  }

  buzzer.active = true;
  buzzer.toneOn = true;
  buzzer.beepsRemaining = beepCount;
  buzzer.frequency = frequency;
  buzzer.onTimeMs = onTimeMs;
  buzzer.offTimeMs = offTimeMs;
  buzzer.phaseStartedMs = millis();

  tone(BUZZER_PIN, buzzer.frequency);
}

void updateBuzzer() {
  const uint32_t now = millis();

  if (!buzzer.active) {
    if (pendingSatelliteBeeps >= 0) {
      const int satellites = pendingSatelliteBeeps;
      pendingSatelliteBeeps = -1;

      if (satellites == 0) {
        // A long low beep means that the GPS has no satellite lock yet.
        startBuzzerPattern(1, 350, 700, 0);
      } else {
        // The number of short beeps equals the satellite count.
        startBuzzerPattern(satellites, 2000, 90, 130);
      }
    }
    return;
  }

  if (buzzer.toneOn) {
    if (now - buzzer.phaseStartedMs >= buzzer.onTimeMs) {
      noTone(BUZZER_PIN);
      buzzer.toneOn = false;
      buzzer.beepsRemaining--;
      buzzer.phaseStartedMs = now;

      if (buzzer.beepsRemaining <= 0) {
        buzzer.active = false;
      }
    }
    return;
  }

  if (now - buzzer.phaseStartedMs >= buzzer.offTimeMs) {
    buzzer.toneOn = true;
    buzzer.phaseStartedMs = now;
    tone(BUZZER_PIN, buzzer.frequency);
  }
}

void observeSatelliteCount() {
  if (!neoConnected || !gps.satellites.isValid()) {
    return;
  }

  const uint32_t now = millis();
  const int satellites = (int)gps.satellites.value();

  if (satellites != satelliteCandidate) {
    satelliteCandidate = satellites;
    satelliteCandidateSinceMs = now;
    return;
  }

  const bool stableLongEnough =
      now - satelliteCandidateSinceMs >= SATELLITE_STABLE_MS;
  const bool cooldownFinished =
      announcedSatellites < 0 ||
      now - lastSatelliteAnnouncementMs >=
          SATELLITE_ANNOUNCE_COOLDOWN_MS;

  if (satellites != announcedSatellites &&
      stableLongEnough && cooldownFinished) {
    announcedSatellites = satellites;
    lastSatelliteAnnouncementMs = now;
    pendingSatelliteBeeps = satellites;
  }
}

void sendGpsReport() {
  const uint32_t now = millis();

  if (now - lastReportMs < REPORT_INTERVAL_MS) {
    return;
  }
  lastReportMs = now;

  // ARMS verifies this permanent hardware ID before accepting GPS data.
  Serial.printf("DEVICE:%s\n", deviceId);

  const int satellites =
      gps.satellites.isValid() ? (int)gps.satellites.value() : 0;

  const bool freshPosition =
      gps.location.isValid() && gps.location.age() < 3000;

  if (freshPosition) {
    const double speedKmh =
        gps.speed.isValid() ? gps.speed.kmph() : 0.0;

    if (gps.hdop.isValid() &&
        gps.hdop.hdop() > 0.0 &&
        gps.hdop.hdop() <= 50.0) {
      Serial.printf("DATA:%.6f,%.6f,%.2f,%d,%.2f\n",
                    gps.location.lat(),
                    gps.location.lng(),
                    speedKmh,
                    satellites,
                    gps.hdop.hdop());
    } else {
      Serial.printf("DATA:%.6f,%.6f,%.2f,%d\n",
                    gps.location.lat(),
                    gps.location.lng(),
                    speedKmh,
                    satellites);
    }
  } else {
    Serial.println("NOFIX");
  }

  // Send this after NOFIX so ARMS can still display the visible satellites.
  Serial.printf("SATELLITES:%d\n", satellites);
}

void setup() {
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);

  Serial.begin(USB_BAUD);
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);

  const uint64_t chipId = ESP.getEfuseMac();
  snprintf(deviceId, sizeof(deviceId), "ESP32-%04X%08X",
           (uint16_t)(chipId >> 32), (uint32_t)chipId);

  Serial.println("ARMS GPS BUZZER READY");
  Serial.printf("DEVICE:%s\n", deviceId);
}

void loop() {
  const uint32_t now = millis();

  while (gpsSerial.available() > 0) {
    const char incoming = (char)gpsSerial.read();
    lastGpsByteMs = now;

    if (!neoConnected) {
      neoConnected = true;
      satelliteCandidate = -1;
      announcedSatellites = -1;
      pendingSatelliteBeeps = -1;

      // Two beeps confirm that the NEO-6M is sending serial data.
      startBuzzerPattern(2, 1200, 180, 150);
      Serial.println("STATUS:NEO_CONNECTED");
    }

    gps.encode(incoming);
  }

  if (neoConnected && now - lastGpsByteMs > GPS_DISCONNECT_MS) {
    neoConnected = false;
    satelliteCandidate = -1;
    announcedSatellites = -1;
    pendingSatelliteBeeps = -1;
    Serial.println("STATUS:NEO_DISCONNECTED");
  }

  observeSatelliteCount();
  sendGpsReport();
  updateBuzzer();
}
