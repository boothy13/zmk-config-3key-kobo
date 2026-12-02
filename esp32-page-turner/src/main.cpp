// Bluetooth LE page turner for a Seeed Studio XIAO ESP32-C3.
//
// It appears to the Kobo (and phones/PCs) as a standard Bluetooth keyboard
// called "Page Turner" and sends arrow keys, which Kobo uses to turn pages.
//
// Wiring: one leg of each key switch to a pin below, the other leg to GND.
//   D1 (GPIO3) = left key, D2 (GPIO4) = middle key, D4 (GPIO6) = right key
//   (Only GPIO0-5 can wake the ESP32-C3 from deep sleep, so the right key on
//   D4 does not wake it; press the left or middle key to wake it.)
// Battery: + through the slide switch to BAT+, - to BAT- (pads on the back).
//
// Behaviour
//   - Each key sends one key press (see KEYS below).
//   - Hold all three keys for 2 seconds: forget all paired devices (to pair
//     with something new).
//   - After IDLE_SLEEP_MS with no key presses it goes into deep sleep. Any key
//     wakes it; that key press is sent as soon as the Kobo has reconnected.

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "driver/gpio.h"
#include "esp_sleep.h"

// ---- Settings you may want to change ---------------------------------------
static const char *DEVICE_NAME = "Page Turner";

// HID keyboard usage codes: 0x50 = Left arrow, 0x4F = Right arrow,
// 0x28 = Enter, 0x4B = Page Up, 0x4E = Page Down, 0x2C = Space.
struct Key {
    uint8_t pin;
    uint8_t usage;
};
static const Key KEYS[] = {
    {3, 0x50}, // D1: left key   -> Left arrow (previous page)
    {4, 0x4F}, // D2: middle key -> Right arrow (next page, second button)
    {6, 0x4F}, // D4: right key  -> Right arrow (next page). Cannot wake from sleep.
};

static const uint32_t IDLE_SLEEP_MS = 10UL * 60UL * 1000UL; // 10 minutes
static const uint32_t CLEAR_BONDS_HOLD_MS = 2000;
static const uint32_t WAKE_KEY_TIMEOUT_MS = 10000; // give up resending after this

// Power/heat: Bluetooth needs at least 80 MHz; 160 MHz is the default.
static const uint32_t CPU_MHZ = 80;
// Radio transmit power. 0 dBm easily reaches an e-reader a metre away.
// Raise to ESP_PWR_LVL_P3 / P6 / P9 if the connection is unreliable.
static const esp_power_level_t TX_POWER = ESP_PWR_LVL_N0;
// -----------------------------------------------------------------------------

static const size_t NUM_KEYS = sizeof(KEYS) / sizeof(KEYS[0]);
static const uint32_t DEBOUNCE_MS = 25;

// Standard keyboard report map with report ID 1 (8-byte input, LED output).
static const uint8_t REPORT_MAP[] = {
    0x05, 0x01,       // Usage Page (Generic Desktop)
    0x09, 0x06,       // Usage (Keyboard)
    0xA1, 0x01,       // Collection (Application)
    0x85, 0x01,       //   Report ID (1)
    0x05, 0x07,       //   Usage Page (Keyboard/Keypad)
    0x19, 0xE0,       //   Usage Minimum (Left Control)
    0x29, 0xE7,       //   Usage Maximum (Right GUI)
    0x15, 0x00,       //   Logical Minimum (0)
    0x25, 0x01,       //   Logical Maximum (1)
    0x75, 0x01,       //   Report Size (1)
    0x95, 0x08,       //   Report Count (8)
    0x81, 0x02,       //   Input (Data, Var, Abs)      ; modifier keys
    0x95, 0x01,       //   Report Count (1)
    0x75, 0x08,       //   Report Size (8)
    0x81, 0x01,       //   Input (Const)               ; reserved byte
    0x95, 0x05,       //   Report Count (5)
    0x75, 0x01,       //   Report Size (1)
    0x05, 0x08,       //   Usage Page (LEDs)
    0x19, 0x01,       //   Usage Minimum (Num Lock)
    0x29, 0x05,       //   Usage Maximum (Kana)
    0x91, 0x02,       //   Output (Data, Var, Abs)     ; LED report
    0x95, 0x01,       //   Report Count (1)
    0x75, 0x03,       //   Report Size (3)
    0x91, 0x01,       //   Output (Const)              ; LED padding
    0x95, 0x06,       //   Report Count (6)
    0x75, 0x08,       //   Report Size (8)
    0x15, 0x00,       //   Logical Minimum (0)
    0x25, 0x65,       //   Logical Maximum (101)
    0x05, 0x07,       //   Usage Page (Keyboard/Keypad)
    0x19, 0x00,       //   Usage Minimum (0)
    0x29, 0x65,       //   Usage Maximum (101)
    0x81, 0x00,       //   Input (Data, Array)         ; key codes
    0xC0,             // End Collection
};

static NimBLEServer *server = nullptr;
static NimBLEHIDDevice *hid = nullptr;
static NimBLECharacteristic *inputReport = nullptr;

static volatile bool connected = false;
static uint32_t lastActivity = 0;

static bool stableState[NUM_KEYS];   // true = pressed
static bool lastReading[NUM_KEYS];
static uint32_t lastChange[NUM_KEYS];

static int pendingWakeKey = -1;      // index into KEYS, or -1
static uint32_t wakeTime = 0;

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *s, ble_gap_conn_desc *desc) override {
        connected = true;
        lastActivity = millis();
        Serial.println("Connected");
    }
    void onDisconnect(NimBLEServer *s) override {
        connected = false;
        lastActivity = millis();
        Serial.println("Disconnected, advertising again");
        // NimBLE restarts advertising automatically (advertiseOnDisconnect).
    }
};

static bool hostReady() {
    return connected && inputReport != nullptr && inputReport->getSubscribedCount() > 0;
}

static void sendKey(uint8_t usage) {
    uint8_t report[8] = {0, 0, usage, 0, 0, 0, 0, 0};
    inputReport->setValue(report, sizeof(report));
    inputReport->notify();
    delay(15);
    uint8_t release[8] = {0};
    inputReport->setValue(release, sizeof(release));
    inputReport->notify();
}

static bool keyDown(size_t i) { return digitalRead(KEYS[i].pin) == LOW; }

static void goToSleep() {
    Serial.println("Idle: entering deep sleep");
    Serial.flush();

    // Don't sleep while a key is held, or it would wake up straight away.
    bool anyDown;
    do {
        anyDown = false;
        for (size_t i = 0; i < NUM_KEYS; i++) anyDown |= keyDown(i);
        delay(10);
    } while (anyDown);

    uint64_t mask = 0;
    for (size_t i = 0; i < NUM_KEYS; i++) {
        gpio_config_t cfg = {};
        cfg.pin_bit_mask = 1ULL << KEYS[i].pin;
        cfg.mode = GPIO_MODE_INPUT;
        cfg.pull_up_en = GPIO_PULLUP_ENABLE;
        cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
        gpio_config(&cfg);
        // Only GPIO0-5 can wake the ESP32-C3 from deep sleep; adding any other
        // pin would make the whole wake-up setup fail.
        if (KEYS[i].pin <= 5) mask |= 1ULL << KEYS[i].pin;
    }
    esp_deep_sleep_enable_gpio_wakeup(mask, ESP_GPIO_WAKEUP_GPIO_LOW);
    esp_deep_sleep_start();
}

static void clearBonds() {
    Serial.println("Clearing all bonds");
    NimBLEDevice::deleteAllBonds();
    if (server != nullptr) {
        for (auto handle : server->getPeerDevices()) server->disconnect(handle);
    }
    delay(200);
    NimBLEDevice::startAdvertising();
}

void setup() {
    setCpuFrequencyMhz(CPU_MHZ); // less heat and battery drain
    Serial.begin(115200);

    for (size_t i = 0; i < NUM_KEYS; i++) {
        pinMode(KEYS[i].pin, INPUT_PULLUP);
        lastReading[i] = stableState[i] = false;
        lastChange[i] = 0;
    }

    // If a key woke us from deep sleep, remember it and send it once the
    // Kobo has reconnected.
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO) {
        uint64_t status = esp_sleep_get_gpio_wakeup_status();
        for (size_t i = 0; i < NUM_KEYS; i++) {
            if (status & (1ULL << KEYS[i].pin)) {
                pendingWakeKey = i;
                // Treat it as already pressed so it isn't sent twice.
                lastReading[i] = stableState[i] = true;
                break;
            }
        }
        wakeTime = millis();
    }

    NimBLEDevice::init(DEVICE_NAME);
    NimBLEDevice::setPower(TX_POWER, ESP_BLE_PWR_TYPE_DEFAULT);
    NimBLEDevice::setPower(TX_POWER, ESP_BLE_PWR_TYPE_ADV);
    // Bond, no MITM, no Secure Connections requirement: "Just Works" pairing,
    // which is the most widely compatible.
    NimBLEDevice::setSecurityAuth(true, false, false);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

    server = NimBLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks());

    hid = new NimBLEHIDDevice(server);
    inputReport = hid->inputReport(1);
    hid->outputReport(1);
    hid->manufacturer()->setValue("DIY");
    hid->pnp(0x02, 0x05AC, 0x820A, 0x0210); // USB vendor-ID source, generic keyboard IDs
    hid->hidInfo(0x00, 0x02);               // country 0, normally connectable
    hid->reportMap((uint8_t *)REPORT_MAP, sizeof(REPORT_MAP));
    hid->startServices();
    hid->setBatteryLevel(100);

    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(HID_KEYBOARD);
    adv->addServiceUUID(hid->hidService()->getUUID());
    adv->setScanResponse(true);
    adv->start();

    lastActivity = millis();
    Serial.println("Advertising as Page Turner");
}

void loop() {
    uint32_t now = millis();

    // Debounce and detect presses.
    for (size_t i = 0; i < NUM_KEYS; i++) {
        bool reading = keyDown(i);
        if (reading != lastReading[i]) {
            lastReading[i] = reading;
            lastChange[i] = now;
        }
        if (reading != stableState[i] && now - lastChange[i] >= DEBOUNCE_MS) {
            stableState[i] = reading;
            if (reading) {
                lastActivity = now;
                if (hostReady()) sendKey(KEYS[i].usage);
            }
        }
    }

    // All three keys held: clear bonds.
    static uint32_t allHeldSince = 0;
    static bool clearedThisHold = false;
    bool allHeld = true;
    for (size_t i = 0; i < NUM_KEYS; i++) allHeld &= stableState[i];
    if (allHeld) {
        if (allHeldSince == 0) allHeldSince = now;
        if (!clearedThisHold && now - allHeldSince >= CLEAR_BONDS_HOLD_MS) {
            clearBonds();
            clearedThisHold = true;
        }
    } else {
        allHeldSince = 0;
        clearedThisHold = false;
    }

    // Send the key that woke us, once the Kobo is ready again.
    if (pendingWakeKey >= 0) {
        if (hostReady()) {
            delay(300); // let the host finish setting up the connection
            sendKey(KEYS[pendingWakeKey].usage);
            pendingWakeKey = -1;
        } else if (now - wakeTime > WAKE_KEY_TIMEOUT_MS) {
            pendingWakeKey = -1;
        }
    }

    if (now - lastActivity > IDLE_SLEEP_MS) goToSleep();

    delay(5);
}
