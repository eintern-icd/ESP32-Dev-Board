#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

#define SENSOR_NAME "ACD-TEMP-SENS"

const unsigned long NEW_BURST_GAP = 3000;     // ms of silence = new wake cycle
const unsigned long STALE_AFTER   = 700000;   // ms with no reading = warn (cycle is ~306 s)

BLEScan* pScan;

// Shared between the BLE callback and loop()
volatile bool     newData = false;
volatile int16_t  gTemp   = 0;
volatile uint16_t gHum    = 0;
volatile int      gRssi   = 0;

unsigned long lastSeen    = 0;   // last packet from the sensor (any packet)
unsigned long lastReading = 0;   // last accepted reading

class MyCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    // Filter early: ignore everything that isn't our sensor
    if (!dev.haveName() || dev.getName() != SENSOR_NAME) return;

    // Only the first packet of each advertising burst
    unsigned long now = millis();
    bool firstOfBurst = (lastSeen == 0) || (now - lastSeen > NEW_BURST_GAP);
    lastSeen = now;
    if (!firstOfBurst) return;

    auto sd = dev.getServiceData();           // read by length, binary-safe
    if (sd.length() < 4) return;

    const uint8_t* d = (const uint8_t*)sd.c_str();
    int16_t  t = (int16_t)(d[0] | (d[1] << 8));     // temp x100, int16 LE
    uint16_t h = (uint16_t)(d[2] | (d[3] << 8));    // hum  x100, uint16 LE

    // Sanity check (AHT20 range: -40..85 C, 0..100 %)
    if (t < -4000 || t > 8500 || h > 10000) return;

    gTemp = t;
    gHum  = h;
    gRssi = dev.getRSSI();
    lastReading = now;
    newData = true;                           // printing is done in loop()
  }
};

void setup() {
  Serial.begin(115200);
  delay(1000);

  BLEDevice::init("");
  pScan = BLEDevice::getScan();
  pScan->setAdvertisedDeviceCallbacks(new MyCallbacks(), true);  // true = report every packet
  pScan->setActiveScan(false);     // passive: data is inside the advertisement
  pScan->setInterval(100);
  pScan->setWindow(99);            // listen almost 100% of the time
  pScan->start(0, nullptr);        // 0 = scan forever, no restart gaps

  Serial.println("Scanning for " SENSOR_NAME "...");
}

void loop() {
  if (newData) {
    int16_t  t = gTemp;
    uint16_t h = gHum;
    int      r = gRssi;
    newData = false;
    Serial.printf("Temperature: %.2f C   Humidity: %.2f %%   RSSI: %d dBm\n",
                  t / 100.0, h / 100.0, r);
  }

  // Warn if the sensor has been silent for too long
  static bool warned = false;
  if (lastReading != 0 && millis() - lastReading > STALE_AFTER) {
    if (!warned) { Serial.println("Warning: no reading from sensor for a long time"); warned = true; }
  } else {
    warned = false;
  }

  // Keep the scan buffer empty so memory never grows
  static unsigned long lastClear = 0;
  if (millis() - lastClear > 5000) {
    lastClear = millis();
    pScan->clearResults();
  }

  delay(20);
}