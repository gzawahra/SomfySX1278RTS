// This example will allow you to pair and control your blinds using Serial
// working example
// 12:21:58.639 -> sending rts
// 12:21:58.639 -> Frame         : A7 10 00 79 12 13 00
// 12:21:58.682 -> With checksum : A7 13 00 79 12 13 00
// 12:21:58.682 -> Obfuscated    : A7 B4 B4 CD DF CC CC
// 12:21:58.682 -> Rolling Code  : 121
// 12:21:58.682 ->
// 12:21:59.048 ->  _EEPROM_address : 0

#include <Arduino.h>
#include <EEPROM.h>
#include <RadioLib.h>
#include <SomfySX1278RTS.h>

// -------------------- Hardware pins (RA-02 / SX1278) --------------------
static const int PIN_CS = 10;       // NSS (CS)
static const int PIN_DIO0 = 6;      // DIO0 (not used here, but OK to wire)
static const int PIN_RST = 8;       // RESET (optional; RadioLib will try soft reset)
static const int PIN_DIO2_OUT = 9;  // MCU -> RA-02 DIO2  (direct OOK data in)

// -------------------- Radio & Somfy objects --------------------
SX1278 ra02 = new Module(PIN_CS, PIN_DIO0, PIN_RST, RADIOLIB_NC);

// We’re using the library’s “SX1278 direct OOK” path (TSR_AM because we bit-bang the DATA pin).
SomfySX1278RTS myRTS(PIN_DIO2_OUT, TSR_AM);

// Optional: choose which virtual remote number to use (added to base address in the lib)
static const uint8_t SOMFY_VRN = 5;

// -------------------- Helpers --------------------
static inline void drive(bool on) {
  // HIGH = carrier ON, LOW = carrier OFF (idle low)
  digitalWrite(PIN_DIO2_OUT, on ? HIGH : LOW);
}

static void die(const __FlashStringHelper* why, int err = 0) {
  Serial.print(F("[FATAL] "));
  Serial.print(why);
  if (err) {
    Serial.print(F(" (err="));
    Serial.print(err);
    Serial.print(')');
  }
  Serial.println();
  while (true) delay(1000);
}

// -------------------- Setup --------------------
void setup() {
  Serial.begin(115200);
  delay(50);

#if defined(ESP8266) || defined(ESP32)
  // Needed on ESP targets; harmless on ESP8266 too
  EEPROM.begin(64);  // make sure rolling code persists
#endif

#if defined(ESP32)
  // Nice to have; won’t compile on non-ESP32 so keep guarded
  Serial.print(F("Reset reason: "));
  Serial.println((int)esp_reset_reason());
#endif

  // --- Bring up RA-02 (SX1278) in OOK direct TX mode ---
  int st = ra02.beginFSK();  // switch to FSK/OOK register bank
  if (st != RADIOLIB_ERR_NONE) die(F("beginFSK failed"), st);

  // Radio parameters for Somfy RTS:
  //  - Center frequency 433.420 MHz (Somfy spec). If your motor likes ~433.460, adjust here.
  //  - OOK on, no shaping, set output power, and direct transmit so DIO2 is the data pin.
  st = ra02.setFrequency(433.420);  // in MHz
  if (st != RADIOLIB_ERR_NONE) die(F("setFrequency failed"), st);

  st = ra02.setOOK(true);
  if (st != RADIOLIB_ERR_NONE) die(F("setOOK failed"), st);

  // No data shaping → fastest on/off envelope
  st = ra02.setDataShaping(0.0);
  if (st != RADIOLIB_ERR_NONE) die(F("setDataShaping failed"), st);

  // Power: RA-02 is PA_BOOST; 18 dBm is a typical safe value
  st = ra02.setOutputPower(18);
  if (st != RADIOLIB_ERR_NONE) die(F("setOutputPower failed"), st);

  // Direct TX: SX1278 will key the RF with DIO2 level
  st = ra02.transmitDirect();
  if (st != RADIOLIB_ERR_NONE) die(F("transmitDirect failed"), st);

  pinMode(PIN_DIO2_OUT, OUTPUT);
  drive(false);  // idle low = carrier OFF

  // If you want to force a specific Somfy base address (24-bit), set it once here:
  // myRTS.configRTS(/*EEPROM base*/ 0, /*24-bit address*/ 0x001213);

  Serial.println(F("SX1278 OOK direct TX ready. Type U/D/S/P"));
}

// -------------------- Main loop --------------------
static void sendSomfyCommand(uint8_t vrn, uint8_t cmd, const __FlashStringHelper* label) {
  Serial.print(label);
  Serial.println(F("…"));
  myRTS.sendSomfy(vrn, cmd);  // builds+transmits full RTS burst, updates rolling code
  drive(false);               // be sure to end idle low (carrier OFF)
  Serial.println(F("done."));
}

void loop() {
  if (Serial.available()) {
    const char c = (char)Serial.read();
    switch (c) {
      case 'P':
      case 'p': sendSomfyCommand(SOMFY_VRN, PROG, F("PROG")); break;
      case 'U':
      case 'u': sendSomfyCommand(SOMFY_VRN, UP, F("UP")); break;
      case 'D':
      case 'd': sendSomfyCommand(SOMFY_VRN, DOWN, F("DOWN")); break;
      case 'S':
      case 's': sendSomfyCommand(SOMFY_VRN, STOP, F("STOP")); break;
      default: break;
    }
  }
  delay(300);  // small idle; not timing-critical since TX happens inside sendSomfy
}
