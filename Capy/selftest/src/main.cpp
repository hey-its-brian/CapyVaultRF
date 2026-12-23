// Capy Edition hardware self-test.
//
// Checks, in this order: each wire (shorts, unpowered modules), the radio bus, the touch chip, each
// nRF24 (SPI, then a radio-to-radio link), the CC1101 (SPI, oscillator, both
// GDO wires) and the SD card. The report goes to the screen and to serial at
// 115200 baud, and repeats every few seconds so a wire can be wiggled or
// moved while watching the result change.
//
// Radio activity is limited to a few milliseconds of low-power unmodulated
// carrier on one 2.4 GHz ISM channel, used to prove the CE wires and antennas.

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <driver/adc.h>
#include <esp_adc_cal.h>
#include <stdarg.h>

#if defined(BOARD_CAPY_S3)
#include "BoardCapyS3.h"
#define IS_S3 1
#elif defined(BOARD_CAPY)
#include "BoardCapy.h"
#define IS_S3 0
#else
#error "Build with -DBOARD_CAPY_S3 or -DBOARD_CAPY"
#endif

#ifndef HAS_GPIO_BUTTONS
#define HAS_GPIO_BUTTONS 0
#endif

static constexpr uint32_t kRetestMs    = 6000;
static constexpr uint32_t kRadioSpiHz  = 1000000;  // slow on purpose: jumper wires
static constexpr uint8_t  kRfTestChan  = 76;       // 2476 MHz, inside the ISM band

TFT_eSPI tft;

// ----------------------------------------------------------------- logging
// The S3 board has two USB ports. Print to both so either one works.
#if IS_S3 && ARDUINO_USB_MODE && !ARDUINO_USB_CDC_ON_BOOT
#define HAS_USB_SERIAL 1
#else
#define HAS_USB_SERIAL 0
#endif

static void logWrite(const char* s) {
  Serial.print(s);
#if HAS_USB_SERIAL
  USBSerial.print(s);
#endif
}

static void logf(const char* fmt, ...) {
  char buf[280];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  logWrite(buf);
}

// ----------------------------------------------------------------- results
enum Status : uint8_t { ST_PASS, ST_WARN, ST_FAIL, ST_INFO };

struct Row {
  const char* name;
  Status status;
  char detail[176];  // full text, serial
  char brief[40];    // one screen line
};

enum RowId {
  ROW_SCAN, ROW_BUS, ROW_TOUCH, ROW_NRF1, ROW_NRF2, ROW_NRF3,
  ROW_CC, ROW_GDO, ROW_SD, ROW_COUNT
};

static Row rows[ROW_COUNT] = {
  {"Wiring scan",  ST_INFO, "", ""},
  {"Radio bus",    ST_INFO, "", ""},
  {"Touch chip",   ST_INFO, "", ""},
  {"nRF24 #1",     ST_INFO, "", ""},
  {"nRF24 #2",     ST_INFO, "", ""},
  {"nRF24 #3",     ST_INFO, "", ""},
  {"CC1101",       ST_INFO, "", ""},
  {"CC1101 GDO",   ST_INFO, "", ""},
  {"SD card",      ST_INFO, "", ""},
};

static void setRow(RowId id, Status st, const char* brief, const char* fmt, ...) {
  Row& r = rows[id];
  r.status = st;
  strlcpy(r.brief, brief, sizeof(r.brief));
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(r.detail, sizeof(r.detail), fmt, ap);
  va_end(ap);
}

static const char* statusText(Status s) {
  switch (s) {
    case ST_PASS: return "PASS";
    case ST_WARN: return "WARN";
    case ST_FAIL: return "FAIL";
    default:      return "INFO";
  }
}

static uint16_t statusColor(Status s) {
  switch (s) {
    case ST_PASS: return TFT_GREEN;
    case ST_WARN: return TFT_YELLOW;
    case ST_FAIL: return TFT_RED;
    default:      return TFT_CYAN;
  }
}

// ----------------------------------------------------------------- pins
struct NamedPin { int8_t pin; const char* name; uint8_t group; };   // group: 0 display module, 1 radio bus

// Lines the ESP32 drives. MISO and GDO lines are driven by the modules and
// are checked separately.
static const NamedPin kDrivenPins[] = {
  {TFT_CS,     "TFT CS", 0},
#if IS_S3
  {TFT_DC,     "TFT DC", 0},     // on the 32U this is GPIO 2, which has the board LED on it
#endif
  {TFT_SCLK,   "TFT SCK", 0},
  {TFT_MOSI,   "TFT MOSI", 0},
  {TOUCH_CS,   "T_CS", 0},
  {SD_SCLK,    "bus SCK", 1},
  {SD_MOSI,    "bus MOSI", 1},
  {SD_CS,      "SD_CS", 1},
  {CC1101_CS,  "CC1101 CSN", 1},
  {CE_PIN_1,   "nRF1 CE", 1},
  {CSN_PIN_1,  "nRF1 CSN", 1},
  {CE_PIN_2,   "nRF2 CE", 1},
  {CSN_PIN_2,  "nRF2 CSN", 1},
  {CE_PIN_3,   "nRF3 CE", 1},
  {CSN_PIN_3,  "nRF3 CSN", 1},
};
static constexpr int kDrivenCount = sizeof(kDrivenPins) / sizeof(kDrivenPins[0]);

static const int8_t kNrfCe[3]  = {CE_PIN_1, CE_PIN_2, CE_PIN_3};
static const int8_t kNrfCsn[3] = {CSN_PIN_1, CSN_PIN_2, CSN_PIN_3};

static void deselectRadioBus() {
  const int8_t cs[] = {SD_CS, CC1101_CS, CSN_PIN_1, CSN_PIN_2, CSN_PIN_3};
  for (int8_t p : cs) {
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH);
  }
  for (int8_t p : kNrfCe) {
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
  }
}

// ----------------------------------------------------------------- 1. wiring scan
// Runs once at boot, before any bus is started. Each line the ESP32 drives is
// probed on its own, with only the weak internal pull-up (about 70 uA) on it
// and every other line released, so the probe cannot feed a module through
// its other pins. What the line settles at says what is on the far end:
//
//   ~3.3 V       nothing loads it: a powered chip's input, or no wire at all
//   0.2 - 2.5 V  the input of a chip with no proper supply: the line is held
//                one diode drop above that chip's (dead or sagging) supply rail
//   0 V          a short to GND, or a dead supply rail soaking up the current

/** Voltage on a pin with only a weak internal pull on it (up or down), or -1
 *  if the pin has no ADC. Leaves the pin as a plain input. */
static int pinMilliVolts(int pin, bool pullUp) {
  const int8_t ch = digitalPinToAnalogChannel(pin);
  if (ch < 0) return -1;
  analogSetPinAttenuation(pin, ADC_11db);
  (void)analogReadMilliVolts(pin);              // switches the pad to the ADC
  if (pullUp) rtc_gpio_pullup_en((gpio_num_t)pin);   // the ADC setup turned the pulls off
  else        rtc_gpio_pulldown_en((gpio_num_t)pin);
  delay(4);
  const adc_bits_width_t width = (adc_bits_width_t)(ADC_WIDTH_MAX - 1);
  const bool unit2 = ch >= SOC_ADC_MAX_CHANNEL_NUM;
  int raw = 0;
  if (unit2) adc2_get_raw((adc2_channel_t)(ch - SOC_ADC_MAX_CHANNEL_NUM), width, &raw);
  else       raw = adc1_get_raw((adc1_channel_t)ch);
  esp_adc_cal_characteristics_t chars;
  esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_12, width, 1100, &chars);
  int mv = (int)esp_adc_cal_raw_to_voltage(raw, &chars);
  if (mv > 3300) mv = 3300;
  rtc_gpio_pullup_dis((gpio_num_t)pin);
  rtc_gpio_pulldown_dis((gpio_num_t)pin);
  rtc_gpio_deinit((gpio_num_t)pin);
  pinMode(pin, INPUT);
  return mv;
}
static int pinMilliVoltsPulledUp(int pin) { return pinMilliVolts(pin, true); }

enum LineState : uint8_t { LINE_FREE, LINE_UNPOWERED, LINE_SHORT, LINE_PULLDOWN, LINE_ODD };

static bool g_groupUnpowered[2] = {false, false};
static int  g_unpoweredLines = 0;
static char g_unpoweredNames[160] = "";

static void releaseAllLines() {
  for (int i = 0; i < kDrivenCount; ++i) pinMode(kDrivenPins[i].pin, INPUT);
}

/** Drive a low line high and watch it. Returns ms until it reads high, or -1. */
static int msUntilHigh(int pin) {
  static const uint16_t waitUs[] = {100, 2900, 17000, 40000};
  static const int      atMs[]   = {0, 3, 20, 60};
  pinMode(pin, OUTPUT);
  digitalWrite(pin, HIGH);
  int result = -1;
  for (int k = 0; k < 4; ++k) {
    if (waitUs[k] > 16000) delay(waitUs[k] / 1000); else delayMicroseconds(waitUs[k]);
    if (digitalRead(pin) == HIGH) { result = atMs[k]; break; }
  }
  digitalWrite(pin, LOW);
  pinMode(pin, INPUT);
  return result;
}

static void testShorts() {
  g_unpoweredLines = 0;
  g_unpoweredNames[0] = '\0';
  releaseAllLines();
  delay(250);                                   // let any back-fed supply rail drain

  char found[176] = "";
  int hard = 0, soft = 0;
  auto note = [&](const char* text) {
    if (found[0]) strlcat(found, "; ", sizeof(found));
    strlcat(found, text, sizeof(found));
  };
  auto unpowered = [&](const char* name) {
    ++g_unpoweredLines;
    if (g_unpoweredNames[0]) strlcat(g_unpoweredNames, ", ", sizeof(g_unpoweredNames));
    strlcat(g_unpoweredNames, name, sizeof(g_unpoweredNames));
  };

  LineState state[kDrivenCount];
  int mvSeen[kDrivenCount];
  for (int i = 0; i < kDrivenCount; ++i) mvSeen[i] = -1;
  for (int i = 0; i < kDrivenCount; ++i) {
    const int pin = kDrivenPins[i].pin;
    const char* name = kDrivenPins[i].name;
    pinMode(pin, INPUT_PULLUP);
    delay(4);
    const bool low = (digitalRead(pin) == LOW);
    const int mv = pinMilliVoltsPulledUp(pin);  // leaves the pin released
    char one[72];

    if (mv >= 2500 || (mv < 0 && !low)) {
      state[i] = LINE_FREE;
      if (mv >= 0) logf("    GPIO %2d %-10s ok, %d mV\n", pin, name, mv);
      else         logf("    GPIO %2d %-10s reads high (pin has no ADC, level not measured)\n", pin, name);
      continue;
    }
    if (mv >= 200) {
      state[i] = LINE_UNPOWERED;
      mvSeen[i] = mv;
      ++soft;
      unpowered(name);
      snprintf(one, sizeof(one), "%s only reaches %d mV (its chip has no proper supply)", name, mv);
    } else {
      // At 0 V, or no ADC on this pin: see whether it can be driven high.
      const int ms = msUntilHigh(pin);
      delay(250);                               // drain the rail we may have charged
      if (ms < 0) {
        state[i] = LINE_SHORT;
        ++hard;
        snprintf(one, sizeof(one), "%s shorted to GND", name);
      } else if (ms == 0) {
        state[i] = LINE_PULLDOWN;
        ++soft;
        snprintf(one, sizeof(one), "%s pulled down", name);
      } else {
        state[i] = LINE_UNPOWERED;
        ++soft;
        unpowered(name);
        snprintf(one, sizeof(one), "%s rises after %d ms (feeds an unpowered rail)", name, ms);
      }
    }
    note(one);
    logf("  ! GPIO %2d %s\n", pin, one);
  }

  // Cross-check: if two suspect lines hang on the same dead supply rail, then
  // driving one of them high charges that rail and the other line rises too.
  static const char* const groupName[2] = {"display module", "radio modules"};
  for (int g = 0; g < 2; ++g) {
    int a = -1, b = -1;
    for (int i = 0; i < kDrivenCount; ++i) {
      if (kDrivenPins[i].group != g || state[i] != LINE_UNPOWERED) continue;
      if (a < 0) a = i;
      else if (mvSeen[i] >= 0) b = i;
    }
    if (a < 0 || b < 0) continue;
    releaseAllLines();
    delay(250);
    const int before = pinMilliVoltsPulledUp(kDrivenPins[b].pin);
    pinMode(kDrivenPins[a].pin, OUTPUT);
    digitalWrite(kDrivenPins[a].pin, HIGH);
    delay(80);
    const int after = pinMilliVoltsPulledUp(kDrivenPins[b].pin);
    digitalWrite(kDrivenPins[a].pin, LOW);
    pinMode(kDrivenPins[a].pin, INPUT);
    const bool lifted = (after - before) > 500;
    logf("    %s: driving %s high moves %s from %d to %d mV: %s\n", groupName[g],
         kDrivenPins[a].name, kDrivenPins[b].name, before, after,
         lifted ? "CONFIRMED, they share a supply rail that is not powered" : "no shared-rail effect seen");
    if (lifted) g_groupUnpowered[g] = true;
  }
  releaseAllLines();
  delay(100);

  // Joined wires, among the lines that are free to move.
  for (int i = 0; i < kDrivenCount; ++i) {
    if (state[i] == LINE_FREE) pinMode(kDrivenPins[i].pin, INPUT_PULLUP);
  }
  delay(4);
  for (int i = 0; i < kDrivenCount; ++i) {
    if (state[i] != LINE_FREE) continue;
    pinMode(kDrivenPins[i].pin, OUTPUT);
    digitalWrite(kDrivenPins[i].pin, LOW);
    delayMicroseconds(400);
    for (int j = i + 1; j < kDrivenCount; ++j) {
      if (state[j] == LINE_FREE && digitalRead(kDrivenPins[j].pin) == LOW) {
        char one[72];
        snprintf(one, sizeof(one), "%s joined to %s", kDrivenPins[i].name, kDrivenPins[j].name);
        ++hard;
        note(one);
        logf("  ! %s\n", one);
      }
    }
    pinMode(kDrivenPins[i].pin, INPUT_PULLUP);
    delayMicroseconds(400);
  }

  char b[40];
  if (hard == 0 && soft == 0) {
    snprintf(b, sizeof(b), "all %d lines look right", kDrivenCount);
    setRow(ROW_SCAN, ST_PASS, b,
           "none of the %d driven lines is stuck low, joined to another, or on an unpowered chip", kDrivenCount);
  } else if (hard == 0 && g_unpoweredLines > 0) {
    snprintf(b, sizeof(b), "%d lines on UNPOWERED chips", g_unpoweredLines);
    setRow(ROW_SCAN, ST_FAIL, b, "%d of %d lines never reach 3.3 V (chip without supply): %s",
           g_unpoweredLines, kDrivenCount, g_unpoweredNames);
  } else if (hard == 0) {
    snprintf(b, sizeof(b), "%d lines pulled low (see serial)", soft);
    setRow(ROW_SCAN, ST_WARN, b, "%s", found);
  } else {
    snprintf(b, sizeof(b), "%d shorted, %d other faults", hard, soft);
    setRow(ROW_SCAN, ST_FAIL, b, "%s", found);
  }
}

// ----------------------------------------------------------------- 2. MISO probe
// MISO is the one wire every radio shares for talking back, so it gets its
// own check. Idle (every chip deselected) nothing may drive it, so it has to
// follow a weak pull in both directions. Then each chip is selected on its
// own, with no clock: a living nRF24 or CC1101 pulls MISO low straight away.
struct BusChip { int8_t cs; const char* name; bool answersLow; };
static const BusChip kBusChips[] = {
  {CSN_PIN_1, "nRF24 #1", true},
  {CSN_PIN_2, "nRF24 #2", true},
  {CSN_PIN_3, "nRF24 #3", true},
  {CC1101_CS, "CC1101",   true},
};
// Other pins a module's MISO wire could have ended up on.
static const int8_t kStrayPins[] = {
  SD_MOSI, SD_SCLK,
#if IS_S3
  SUBGHZ_TX_PIN, SUBGHZ_RX_PIN, PN532_SS, GPS_UART_RX, IR_RX_PIN, IR_TX_PIN,
  BTN_GPIO_SELECT, BTN_GPIO_UP, BTN_GPIO_DOWN, BTN_GPIO_LEFT, BTN_GPIO_RIGHT,
#endif
};
static constexpr int kStrayCount = sizeof(kStrayPins) / sizeof(kStrayPins[0]);
static int8_t g_misoFoundOn[4] = {-1, -1, -1, -1};

static uint32_t strayLowMask() {
  uint32_t mask = 0;
  for (int k = 0; k < kStrayCount; ++k) {
    pinMode(kStrayPins[k], INPUT_PULLUP);
    delayMicroseconds(300);
    if (digitalRead(kStrayPins[k]) == LOW) mask |= (1u << k);
  }
  return mask;
}

static bool g_misoHeldHigh = false;
static bool g_chipPullsMiso[4] = {false, false, false, false};

static void misoLevels(int& up, int& down) {
  pinMode(SD_MISO, INPUT_PULLUP);   delay(2); up   = digitalRead(SD_MISO);
  pinMode(SD_MISO, INPUT_PULLDOWN); delay(2); down = digitalRead(SD_MISO);
}

static void testBusIdle() {
  SPI.end();
  deselectRadioBus();
  int up, down;
  misoLevels(up, down);
  const int mvDown = pinMilliVolts(SD_MISO, false);   // against the weak pull-down
  g_misoHeldHigh = (up == HIGH && down == HIGH);

  logf("    MISO idle: reads %s with pull-up, %s with pull-down", up ? "HIGH" : "LOW", down ? "HIGH" : "LOW");
  if (mvDown >= 0) logf(" (%d mV against the pull-down)", mvDown);
  logf("\n");

  const uint32_t strayIdle = strayLowMask();
  for (int i = 0; i < 4; ++i) {
    int cu, cd;
    digitalWrite(kBusChips[i].cs, LOW);
    delay(3);
    misoLevels(cu, cd);
    const uint32_t strayNow = strayLowMask();
    digitalWrite(kBusChips[i].cs, HIGH);
    g_chipPullsMiso[i] = (cu == LOW && cd == LOW);
    g_misoFoundOn[i] = -1;
    for (int k = 0; k < kStrayCount; ++k) {
      if ((strayNow & (1u << k)) && !(strayIdle & (1u << k))) g_misoFoundOn[i] = kStrayPins[k];
    }
    if (g_misoFoundOn[i] >= 0) {
      logf("  ! %-8s selected: GPIO %d went LOW instead. That is where this chip's MISO wire is.\n",
           kBusChips[i].name, g_misoFoundOn[i]);
    }
    logf("    %-8s selected (GPIO %2d low): MISO %s\n", kBusChips[i].name, kBusChips[i].cs,
         g_chipPullsMiso[i] ? "pulled LOW, so this chip is alive and its CSN + MISO wires are right"
         : (cu == HIGH && cd == HIGH) ? "stays HIGH"
         : (cu == HIGH && cd == LOW)  ? "does not react (floats)"
                                      : "odd (low only with pull-up)");
  }
  pinMode(SD_MISO, INPUT_PULLUP);

  if (up == HIGH && down == LOW) {
    setRow(ROW_BUS, ST_PASS, "MISO free when idle", "MISO floats with all chips deselected (correct)");
  } else if (g_misoHeldHigh && mvDown >= 3000) {
    setRow(ROW_BUS, ST_FAIL, "MISO held hard at 3.3 V",
           "MISO (GPIO %d) is held hard at 3.3 V with every chip deselected: its wire is on a supply pin, or on an output such as an nRF24 IRQ pin",
           SD_MISO);
  } else if (g_misoHeldHigh) {
    setRow(ROW_BUS, ST_INFO, "MISO has a pull-up",
           "MISO idles HIGH through a resistor (%d mV against the pull-down): a pull-up on the SD slot is normal", mvDown);
  } else {
    setRow(ROW_BUS, ST_FAIL, "MISO stuck LOW when idle",
           "MISO stuck LOW with all chips deselected: a CSN wire is missing or MISO is shorted to GND");
  }
}

// ----------------------------------------------------------------- radio SPI
static void busBegin() {
  SPI.end();                        // the MISO probe re-used the pin: attach it afresh
  SPI.begin(SD_SCLK, SD_MISO, SD_MOSI, -1);
  // Weak pull-up so a missing chip reads a steady 0xFF, not noise.
  gpio_pullup_en((gpio_num_t)SD_MISO);
}

static uint8_t xfer2(int8_t cs, uint8_t a, uint8_t b, uint8_t* first = nullptr) {
  SPI.beginTransaction(SPISettings(kRadioSpiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(cs, LOW);
  const uint8_t s = SPI.transfer(a);
  const uint8_t v = SPI.transfer(b);
  digitalWrite(cs, HIGH);
  SPI.endTransaction();
  if (first) *first = s;
  return v;
}

// ----------------------------------------------------------------- 3. nRF24
namespace nrf {
constexpr uint8_t CONFIG = 0x00, EN_AA = 0x01, RF_CH = 0x05, RF_SETUP = 0x06,
                  STATUS = 0x07, RPD = 0x09;

static uint8_t rd(int i, uint8_t reg, uint8_t* status = nullptr) {
  return xfer2(kNrfCsn[i], reg & 0x1F, 0xFF, status);
}
static void wr(int i, uint8_t reg, uint8_t val) {
  xfer2(kNrfCsn[i], 0x20 | (reg & 0x1F), val);
}
static void ce(int i, bool on) { digitalWrite(kNrfCe[i], on ? HIGH : LOW); }

static bool    spiOk[3];
static uint8_t statusByte[3];
static char    spiNote[3][40];

static void testSpi(int i) {
  ce(i, false);
  uint8_t st = 0;
  wr(i, CONFIG, 0x08);            // power down, known state
  wr(i, RF_CH, 0x55);
  const uint8_t a = rd(i, RF_CH, &st);
  wr(i, RF_CH, 0x2A);
  const uint8_t b = rd(i, RF_CH);
  statusByte[i] = st;

  spiOk[i] = (a == 0x55 && b == 0x2A && !(st & 0x80));
  if (spiOk[i]) {
    snprintf(spiNote[i], sizeof(spiNote[i]), "SPI ok (status 0x%02X)", st);
  } else if (a == 0xFF && b == 0xFF && st == 0xFF) {
    strlcpy(spiNote[i], "no answer (reads 0xFF)", sizeof(spiNote[i]));
  } else if (a == 0x00 && b == 0x00 && st == 0x00) {
    strlcpy(spiNote[i], "no answer (reads 0x00)", sizeof(spiNote[i]));
  } else {
    snprintf(spiNote[i], sizeof(spiNote[i]), "bad data st=%02X got %02X/%02X", st, a, b);
  }
}

// Each module gets its own channel number; reading them all back catches a
// module that answers on another module's CSN line.
static int crossTalk() {
  const uint8_t marks[3] = {11, 22, 33};
  for (int i = 0; i < 3; ++i) if (spiOk[i]) wr(i, RF_CH, marks[i]);
  for (int i = 0; i < 3; ++i) {
    if (spiOk[i] && rd(i, RF_CH) != marks[i]) return i;
  }
  return -1;
}

static void rxOn(int i) {
  wr(i, EN_AA, 0x00);
  wr(i, RF_CH, kRfTestChan);
  wr(i, RF_SETUP, 0x06);          // 1 Mbps
  wr(i, CONFIG, 0x03);            // PWR_UP + PRIM_RX
}
static void txCarrierOn(int i) {
  wr(i, EN_AA, 0x00);
  wr(i, RF_CH, kRfTestChan);
  wr(i, RF_SETUP, 0x90);          // CONT_WAVE + PLL_LOCK, lowest power (-18 dBm)
  wr(i, CONFIG, 0x02);            // PWR_UP, transmitter
}
static void off(int i) {
  ce(i, false);
  wr(i, RF_SETUP, 0x0F);
  wr(i, RF_CH, 0x02);
  wr(i, CONFIG, 0x08);
}

/** How many of 10 samples report a carrier above about -64 dBm. */
static int rpdCount(int i) {
  int hits = 0;
  for (int n = 0; n < 10; ++n) {
    ce(i, true);
    delayMicroseconds(500);
    if (rd(i, RPD) & 0x01) ++hits;
    ce(i, false);
    delayMicroseconds(150);
  }
  return hits;
}

static bool heard[3][3];   // [transmitter][receiver]
static bool noisy;

static void testLinks() {
  memset(heard, 0, sizeof(heard));
  noisy = false;
  for (int t = 0; t < 3; ++t) {
    for (int r = 0; r < 3; ++r) {
      if (t == r || !spiOk[t] || !spiOk[r]) continue;
      rxOn(r);
      delay(5);                               // crystal start-up
      const int quiet = rpdCount(r);
      txCarrierOn(t);
      delay(5);
      ce(t, true);
      delayMicroseconds(400);
      const int loud = rpdCount(r);
      off(t);
      off(r);
      if (quiet > 3) noisy = true;
      heard[t][r] = (loud >= 7 && quiet <= 3);
      logf("    link nRF%d -> nRF%d: carrier seen %d/10, idle %d/10 %s\n",
           t + 1, r + 1, loud, quiet, heard[t][r] ? "ok" : "--");
    }
  }
}

static void run() {
  for (int i = 0; i < 3; ++i) testSpi(i);
  const int clash = crossTalk();
  int working = 0;
  for (int i = 0; i < 3; ++i) working += spiOk[i] ? 1 : 0;
  if (working >= 2) testLinks();

  for (int i = 0; i < 3; ++i) {
    const RowId id = (RowId)(ROW_NRF1 + i);
    if (!spiOk[i]) {
      setRow(id, ST_FAIL, spiNote[i],
             "%s: check CSN=GPIO %d, SCK/MOSI/MISO, 3.3 V and GND", spiNote[i], kNrfCsn[i]);
      continue;
    }
    if (clash == i) {
      setRow(id, ST_FAIL, "answers on another CSN",
             "another module answers with it: CSN GPIO %d is joined to, or floating next to, another CSN", kNrfCsn[i]);
      continue;
    }
    if (working < 2) {
      setRow(id, ST_PASS, "SPI ok, link test skipped",
             "%s. RF link test needs two working modules", spiNote[i]);
      continue;
    }
    bool tx = false, rx = false;
    for (int k = 0; k < 3; ++k) { tx |= heard[i][k]; rx |= heard[k][i]; }
    if (tx && rx) {
      setRow(id, ST_PASS, "SPI ok, transmits + receives",
             "%s, CE=GPIO %d works, transmits and receives", spiNote[i], kNrfCe[i]);
    } else if (noisy && !tx && !rx) {
      setRow(id, ST_WARN, "SPI ok, air too busy to test",
             "%s. RF link test inconclusive: channel was busy", spiNote[i]);
    } else {
      char b[40];
      snprintf(b, sizeof(b), "SPI ok, RF: tx %s rx %s", tx ? "ok" : "NO", rx ? "ok" : "NO");
      setRow(id, ST_WARN, b,
             "%s but RF tx %s / rx %s: check CE=GPIO %d, the antenna, and a capacitor across the module's 3.3 V",
             spiNote[i], tx ? "ok" : "FAILED", rx ? "ok" : "FAILED", kNrfCe[i]);
    }
  }
}
}  // namespace nrf

// ----------------------------------------------------------------- 4. CC1101
namespace cc {
constexpr uint8_t IOCFG2 = 0x00, IOCFG0 = 0x02, SYNC1 = 0x04, MCSM0 = 0x18, FSCAL1 = 0x25;
constexpr uint8_t SRES = 0x30, SRX = 0x34, SIDLE = 0x36, SPWD = 0x39, SFRX = 0x3A;
constexpr uint8_t PARTNUM = 0x30, VERSION = 0x31, MARCSTATE = 0x35;

/** CSN low, then wait for the chip to pull MISO low (its "ready" signal). */
static bool select() {
  digitalWrite(CC1101_CS, LOW);
  const uint32_t t0 = millis();
  while (digitalRead(SD_MISO) == HIGH) {
    if (millis() - t0 > 60) return false;
  }
  return true;
}
static void release() { digitalWrite(CC1101_CS, HIGH); }

static bool strobe(uint8_t cmd) {
  SPI.beginTransaction(SPISettings(kRadioSpiHz, MSBFIRST, SPI_MODE0));
  const bool ok = select();
  SPI.transfer(cmd);
  release();
  SPI.endTransaction();
  return ok;
}
static uint8_t rd(uint8_t header) {
  SPI.beginTransaction(SPISettings(kRadioSpiHz, MSBFIRST, SPI_MODE0));
  select();
  SPI.transfer(header);
  const uint8_t v = SPI.transfer(0x00);
  release();
  SPI.endTransaction();
  return v;
}
static uint8_t rdReg(uint8_t reg)    { return rd(reg | 0x80); }
static uint8_t rdStatus(uint8_t reg) { return rd(reg | 0xC0); }
static void wrReg(uint8_t reg, uint8_t val) {
  SPI.beginTransaction(SPISettings(kRadioSpiHz, MSBFIRST, SPI_MODE0));
  select();
  SPI.transfer(reg);
  SPI.transfer(val);
  release();
  SPI.endTransaction();
}

static void run() {
  // Manual reset sequence from the datasheet.
  digitalWrite(CC1101_CS, HIGH); delayMicroseconds(50);
  digitalWrite(CC1101_CS, LOW);  delayMicroseconds(50);
  digitalWrite(CC1101_CS, HIGH); delayMicroseconds(100);
  const bool ready = strobe(SRES);
  delay(2);

  const uint8_t part = rdStatus(PARTNUM);
  const uint8_t ver  = rdStatus(VERSION);
  wrReg(SYNC1, 0xA5);
  const uint8_t echo = rdReg(SYNC1);
  wrReg(SYNC1, 0xD3);

  const bool present = ready && part == 0x00 && ver != 0x00 && ver != 0xFF && echo == 0xA5;
  if (!present) {
    // It does not answer. Look for signs of life that do not need MISO:
    // after a reset the chip puts a 135 kHz clock on GDO0 by itself, and it
    // can be told to hold GDO0 / GDO2 high or low with write-only commands.
    const int g0 = SUBGHZ_TX_PIN, g2 = SUBGHZ_RX_PIN;
    const bool pulls = IS_S3 || (g0 < 34 && g2 < 34);
    pinMode(g0, pulls ? INPUT_PULLDOWN : INPUT);
    int edges = 0, last = digitalRead(g0);
    for (int n = 0; n < 4000; ++n) {
      const int v = digitalRead(g0);
      if (v != last) { ++edges; last = v; }
    }
    wrReg(IOCFG0, 0x6F); wrReg(IOCFG2, 0x6F); delay(1);          // ask for both HIGH
    pinMode(g0, pulls ? INPUT_PULLDOWN : INPUT); pinMode(g2, pulls ? INPUT_PULLDOWN : INPUT);
    delayMicroseconds(300);
    const int h0 = digitalRead(g0), h2 = digitalRead(g2);
    wrReg(IOCFG0, 0x2F); wrReg(IOCFG2, 0x2F); delay(1);          // ask for both LOW
    pinMode(g0, pulls ? INPUT_PULLUP : INPUT); pinMode(g2, pulls ? INPUT_PULLUP : INPUT);
    delayMicroseconds(300);
    const int l0 = digitalRead(g0), l2 = digitalRead(g2);
    wrReg(IOCFG0, 0x2E); wrReg(IOCFG2, 0x2E);
    const bool obeys0 = (h0 == 1 && l0 == 0), obeys2 = (h2 == 1 && l2 == 0);
    logf("    CC1101 without MISO: GDO0 clock edges %d, GDO0 %s commands, GDO2 %s commands\n", edges,
         obeys0 ? "follows" : "ignores", obeys2 ? "follows" : "ignores");

    if (obeys0 || obeys2) {
      setRow(ROW_CC, ST_FAIL, "obeys, but MISO wire is wrong",
             "the chip is alive and obeys commands (so power, CSN, SCK and MOSI are right) but nothing comes back: only its MISO wire is wrong. Module pin GDO1/SO must go to GPIO %d",
             SD_MISO);
    } else if (edges > 20) {
      setRow(ROW_CC, ST_FAIL, "alive, but ignores commands",
             "the chip is alive (its clock is on GDO0) but ignores commands: check CSN=GPIO %d, SCK=GPIO %d, MOSI=GPIO %d",
             CC1101_CS, SD_SCLK, SD_MOSI);
    } else {
      char b[40];
      if (!ready)            strlcpy(b, "no sign of life", sizeof(b));
      else if (ver == 0xFF)  strlcpy(b, "no answer (reads 0xFF)", sizeof(b));
      else                   snprintf(b, sizeof(b), "bad data p=%02X v=%02X e=%02X", part, ver, echo);
      setRow(ROW_CC, ST_FAIL, b,
             "%s, and nothing on GDO0/GDO2 either: check 3.3 V and GND at the module, CSN=GPIO %d, SCK, MOSI, and MISO on the module's GDO1/SO pin",
             b, CC1101_CS);
    }
    setRow(ROW_GDO, ST_INFO, "skipped (no CC1101 answer)", "skipped: CC1101 did not answer");
    return;
  }

  // Oscillator + synthesiser: calibrate into receive mode (no transmission)
  // and check that the PLL locked. FSCAL1 reads 0x3F when it did not.
  wrReg(MCSM0, 0x14);
  strobe(SRX);
  delay(5);
  const uint8_t marc = rdStatus(MARCSTATE) & 0x1F;
  const uint8_t fscal1 = rdReg(FSCAL1);
  strobe(SIDLE);
  strobe(SFRX);
  const bool rxOk = (marc == 0x0D || marc == 0x0E || marc == 0x0F || marc == 0x11) && fscal1 != 0x3F;
  if (rxOk) {
    char b[40];
    snprintf(b, sizeof(b), "SPI ok, radio runs (v0x%02X)", ver);
    setRow(ROW_CC, ST_PASS, b, "SPI ok, chip version 0x%02X, oscillator and synthesiser run", ver);
  } else {
    setRow(ROW_CC, ST_WARN, "SPI ok, radio will not start",
           "SPI ok (version 0x%02X) but receive mode not reached (state 0x%02X): crystal or supply problem", ver, marc);
  }

  // GDO wires: make the chip hold each pin low/high and read it here.
  const int g0 = SUBGHZ_TX_PIN, g2 = SUBGHZ_RX_PIN;
  pinMode(g0, IS_S3 || g0 < 34 ? INPUT_PULLUP : INPUT);
  pinMode(g2, IS_S3 || g2 < 34 ? INPUT_PULLUP : INPUT);
  wrReg(IOCFG0, 0x6F); wrReg(IOCFG2, 0x2F); delay(1);   // GDO0 high, GDO2 low
  const int a0 = digitalRead(g0), a2 = digitalRead(g2);
  wrReg(IOCFG0, 0x2F); wrReg(IOCFG2, 0x6F); delay(1);   // GDO0 low, GDO2 high
  const int b0 = digitalRead(g0), b2 = digitalRead(g2);
  wrReg(IOCFG0, 0x2E); wrReg(IOCFG2, 0x2E);             // both high impedance
  strobe(SPWD);

  const bool ok0 = (a0 == 1 && b0 == 0), ok2 = (a2 == 0 && b2 == 1);
  if (ok0 && ok2) {
    setRow(ROW_GDO, ST_PASS, "GDO0 + GDO2 wires ok",
           "GDO0 on GPIO %d and GDO2 on GPIO %d both follow the chip", g0, g2);
  } else if (a0 == 0 && b0 == 1 && a2 == 1 && b2 == 0) {
    setRow(ROW_GDO, ST_FAIL, "GDO0 and GDO2 are swapped",
           "GDO0 and GDO2 are swapped: GDO0 belongs on GPIO %d, GDO2 on GPIO %d", g0, g2);
  } else {
    char b[40];
    snprintf(b, sizeof(b), "GDO0 %s, GDO2 %s", ok0 ? "ok" : "NO", ok2 ? "ok" : "NO");
    setRow(ROW_GDO, ST_FAIL, b, "GDO0 (GPIO %d) %s, GDO2 (GPIO %d) %s", g0,
           ok0 ? "ok" : "does not follow the chip", g2, ok2 ? "ok" : "does not follow the chip");
  }
}
}  // namespace cc

// ----------------------------------------------------------------- 5. SD
static void testSd() {
  deselectRadioBus();
  if (!SD.begin(SD_CS, SPI, 4000000)) {
    SD.end();
    setRow(ROW_SD, ST_WARN, "no card found",
           "no card answered: fine if the slot is empty, otherwise check SD_CS=GPIO %d and the SD header wires", SD_CS);
    return;
  }
  const uint8_t type = SD.cardType();
  const char* tn = type == CARD_MMC ? "MMC" : type == CARD_SD ? "SD" : type == CARD_SDHC ? "SDHC" : "unknown";
  const uint32_t mb = (uint32_t)(SD.cardSize() / (1024ULL * 1024ULL));
  char b[40];
  snprintf(b, sizeof(b), "%s card, %lu MB", tn, (unsigned long)mb);
  setRow(ROW_SD, ST_PASS, b, "%s card mounted, %lu MB", tn, (unsigned long)mb);
  SD.end();
}

// ----------------------------------------------------------------- 6. touch
static uint16_t touchReadChannel(uint8_t control) {
  SPIClass& spi = TFT_eSPI::getSPIinstance();
  spi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(TOUCH_CS, LOW);
  spi.transfer(control);
  const uint8_t hi = spi.transfer(0x00);
  const uint8_t lo = spi.transfer(0x00);
  digitalWrite(TOUCH_CS, HIGH);
  spi.endTransaction();
  return (uint16_t)(((hi << 8) | lo) >> 3) & 0x0FFF;
}

// The XPT2046 has an internal temperature diode. It always reads a mid-scale
// value, so it proves the chip is there without anyone touching the screen.
static void testTouchChip() {
  if (TFT_MISO < 34 || IS_S3) gpio_pullup_en((gpio_num_t)TFT_MISO);
  uint16_t v[4];
  for (int i = 0; i < 6; ++i) {           // first reads let the reference settle
    const uint16_t t = touchReadChannel(0x87);
    if (i >= 2) v[i - 2] = t;
    delay(3);
  }
  touchReadChannel(0x80);                  // reference off again
  const uint16_t t = v[3];
  bool allRail = true;
  for (int i = 0; i < 4; ++i) {
    if (v[i] != 0 && v[i] != 4095) allRail = false;
  }
  if (allRail) {
    setRow(ROW_TOUCH, ST_FAIL, t ? "no answer (reads 4095)" : "no answer (reads 0)",
           "no answer from the XPT2046 (reads %u): check T_CS=GPIO %d, T_DO=GPIO %d, T_CLK, T_DIN, or the chip is not fitted",
           t, TOUCH_CS, TFT_MISO);
  } else {
    char b[40];
    snprintf(b, sizeof(b), "chip answers (temp %u)", t);
    setRow(ROW_TOUCH, ST_PASS, b, "XPT2046 answers (temperature channel reads %u). Touch the screen to see live values", t);
  }
}

// ----------------------------------------------------------------- screen
static constexpr int kRowTop = 52, kRowH = 26, kLiveTop = 288;

static void drawFrame() {
  tft.fillScreen(TFT_BLACK);
  const uint16_t bar[4] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE};
  const char* lab[4] = {"RED", "GREEN", "BLUE", "WHITE"};
  for (int i = 0; i < 4; ++i) {
    tft.fillRect(i * 60, 0, 60, 26, bar[i]);
    tft.setTextColor(i == 3 || i == 1 ? TFT_BLACK : TFT_WHITE);
    tft.drawCentreString(lab[i], i * 60 + 30, 5, 2);
  }
  tft.drawRect(0, 0, 240, 320, TFT_WHITE);     // should touch all four edges
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(IS_S3 ? "Capy self-test: ESP32-S3" : "Capy self-test: ESP32-U", 6, 31, 2);
}

static void drawRows(uint32_t cycle) {
  for (int i = 0; i < ROW_COUNT; ++i) {
    const int y = kRowTop + i * kRowH;
    tft.fillRect(2, y, 236, kRowH, TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(rows[i].name, 6, y, 2);
    tft.setTextColor(statusColor(rows[i].status), TFT_BLACK);
    tft.drawRightString(statusText(rows[i].status), 234, y, 2);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString(rows[i].brief, 6, y + 16, 1);
  }
  char b[24];
  snprintf(b, sizeof(b), "run %lu", (unsigned long)cycle);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawRightString(b, 234, 36, 1);
}

static void printReport(uint32_t cycle) {
  int fails = 0, warns = 0;
  logf("\n=== Capy self-test, run %lu ===\n", (unsigned long)cycle);
  logf("  %-12s %s  screen cannot check itself: look for 4 colour bars and a white border\n", "Display", "LOOK");
  for (int i = 0; i < ROW_COUNT; ++i) {
    logf("  %-12s %s  %s\n", rows[i].name, statusText(rows[i].status), rows[i].detail);
    if (rows[i].status == ST_FAIL) ++fails;
    if (rows[i].status == ST_WARN) ++warns;
  }
  logf("  => %d failed, %d warnings\n", fails, warns);
  const bool radiosSilent = rows[ROW_NRF1].status == ST_FAIL && rows[ROW_NRF2].status == ST_FAIL &&
                            rows[ROW_NRF3].status == ST_FAIL && rows[ROW_CC].status == ST_FAIL;
  if (g_unpoweredLines > 0) {
    logf("  HINT: POWER PROBLEM. These lines behave like inputs of chips with no supply voltage:\n"
         "        %s.\n", g_unpoweredNames);
    if (g_groupUnpowered[0]) logf("        Display module: confirmed, its VCC pin is not getting power.\n");
    if (g_groupUnpowered[1]) logf("        Radio modules: confirmed, their 3.3 V rail is not powered.\n");
    logf("        Measure VCC to GND at the modules with a multimeter. On two-port S3 boards the\n"
         "        5V pin is often dead on USB power until the IN-OUT solder pads are bridged.\n");
  } else if (radiosSilent) {
    logf("  HINT: no radio shows any sign of life, on any pin. Check with a multimeter, on the\n"
         "        pins of one nRF24 and of the CC1101 themselves:\n"
         "        1. VCC to GND reads 3.3 V. 0 V means no power or no ground at the module.\n"
         "           5 V means it is on the wrong supply, which can destroy these modules.\n"
         "        2. The MISO wire: GPIO %d must reach nRF24 pin 7 (next to IRQ) and the\n"
         "           CC1101 pin marked GDO1 / SO / MISO.\n", SD_MISO);
  }
 else if (radiosSilent) {
    logf("  HINT: no radio answers at all. Look at what they share: the 3.3 V supply, GND,\n"
         "        and the SCK / MOSI / MISO wires on GPIO %d / %d / %d.\n", SD_SCLK, SD_MOSI, SD_MISO);
  }
}

// ----------------------------------------------------------------- live part
static void pollLive() {
  static uint32_t lastDraw = 0;
  static bool wasDown = false;
  if (millis() - lastDraw < 60) return;
  lastDraw = millis();

  const uint16_t z = tft.getTouchRawZ();
  const bool down = z > 350;
  uint16_t x = 0, y = 0;
  if (down) tft.getTouchRaw(&x, &y);

  char btn[8] = "";
#if HAS_GPIO_BUTTONS
  const int8_t bp[5] = {BTN_GPIO_LEFT, BTN_GPIO_DOWN, BTN_GPIO_SELECT, BTN_GPIO_UP, BTN_GPIO_RIGHT};
  const char   bc[5] = {'L', 'D', 'S', 'U', 'R'};
  for (int i = 0; i < 5; ++i) btn[i] = digitalRead(bp[i]) == LOW ? bc[i] : '-';
  btn[5] = '\0';
#endif

  char line[48];
  if (down) snprintf(line, sizeof(line), "TOUCH x=%4u y=%4u z=%4u   ", x, y, z);
  else      snprintf(line, sizeof(line), "touch the screen...  z=%4u   ", z);
  tft.setTextColor(down ? TFT_GREEN : TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString(line, 6, kLiveTop, 2);
#if HAS_GPIO_BUTTONS
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  char bl[24];
  snprintf(bl, sizeof(bl), "buttons %s", btn);
  tft.drawString(bl, 6, kLiveTop + 18, 1);
#endif

  if (down != wasDown) {
    if (down) logf("  touch down: raw x=%u y=%u z=%u\n", x, y, z);
    else      logf("  touch up\n");
    wasDown = down;
  }
}

// ----------------------------------------------------------------- main
static uint32_t cycle = 0;

static void runCycle() {
  ++cycle;
  logf("\n-- testing --\n");
  testBusIdle();
  busBegin();
  testTouchChip();
  nrf::run();
  cc::run();
  testSd();
  deselectRadioBus();
  printReport(cycle);
  drawRows(cycle);
}

void setup() {
  Serial.begin(115200);
#if HAS_USB_SERIAL
  USBSerial.begin(115200);
#endif
  delay(300);
  logf("\n\n##### Capy hardware self-test (%s) #####\n", IS_S3 ? "ESP32-S3" : "ESP32-WROOM-32U");
  logf("display  SCK %d  MOSI %d  CS %d  DC %d   touch CS %d  T_DO %d\n",
       TFT_SCLK, TFT_MOSI, TFT_CS, TFT_DC, TOUCH_CS, TFT_MISO);
  logf("radios   SCK %d  MOSI %d  MISO %d   SD_CS %d\n", SD_SCLK, SD_MOSI, SD_MISO, SD_CS);
  logf("nRF24    #1 CE %d CSN %d   #2 CE %d CSN %d   #3 CE %d CSN %d\n",
       CE_PIN_1, CSN_PIN_1, CE_PIN_2, CSN_PIN_2, CE_PIN_3, CSN_PIN_3);
  logf("CC1101   CSN %d  GDO0 %d  GDO2 %d\n", CC1101_CS, SUBGHZ_TX_PIN, SUBGHZ_RX_PIN);

  logf("\n-- wiring scan (one line at a time) --\n");
  testShorts();
  deselectRadioBus();

#if HAS_GPIO_BUTTONS
  const int8_t bp[5] = {BTN_GPIO_LEFT, BTN_GPIO_DOWN, BTN_GPIO_SELECT, BTN_GPIO_UP, BTN_GPIO_RIGHT};
  for (int8_t p : bp) pinMode(p, INPUT_PULLUP);
#endif

  pinMode(TOUCH_CS, OUTPUT);
  digitalWrite(TOUCH_CS, HIGH);
  tft.init();
  tft.setRotation(0);
  const uint16_t flash[3] = {TFT_RED, TFT_GREEN, TFT_BLUE};
  for (uint16_t c : flash) { tft.fillScreen(c); delay(350); }
  drawFrame();
  logf("display started: it should have flashed red, green, blue\n");

  runCycle();
}

void loop() {
  static uint32_t last = millis();
  pollLive();
  if (millis() - last >= kRetestMs) {
    runCycle();
    last = millis();
  }
  delay(5);
}
