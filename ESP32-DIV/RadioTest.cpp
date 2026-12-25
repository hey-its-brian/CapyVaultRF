#include "RadioTest.h"

#include <Arduino.h>
#include <HardwareSerial.h>
#include <SPI.h>
#include <stdarg.h>

#include "Touchscreen.h"
#include "VaultTFT.h"
#include "VaultUI.h"
#include "gps.h"
#include "rfid.h"
#include "shared.h"
#include "utils.h"

extern VaultTFT tft;
extern bool feature_exit_requested;

/* Every test here is written from the chips' datasheets (CC1101, nRF24L01+,
 * PN532) and from NMEA 0183. None of them goes through the radio libraries:
 * those wait without limit for a chip that is not there, and a test has to
 * come back with an answer either way. */

// The radios and the SD card are one bus on every board. The tests name its
// lines by the CC1101's defines.
static_assert(CC1101_SCK == NRF24_SPI_SCK && CC1101_MISO == NRF24_SPI_MISO &&
              CC1101_MOSI == NRF24_SPI_MOSI,
              "Radio Test expects the CC1101 and the nRF24s on one SPI bus");

#ifndef GPS_UART_NUM
#define GPS_UART_NUM 2
#endif
#ifndef GPS_UART_BAUD
#define GPS_UART_BAUD 9600
#endif

namespace RadioTest {
namespace {

enum class Verdict : uint8_t { Untested, Pass, Fail };
enum class Kind : uint8_t { Cc1101, Nrf24, Pn532, Gps };

struct Row {
  Kind kind;
  int8_t ce;    // nRF24 only
  int8_t csn;   // nRF24 only
  char name[12];
  char pins[40];
  Verdict verdict;
  char brief[26];
  char detail[240];
};

constexpr int MAX_ROWS = 6;
Row s_rows[MAX_ROWS];
int s_rowCount = 0;
int s_sel = 0;
FeatureUI::Button s_foot[2];

constexpr int BUS_Y    = 33;
constexpr int LIST_TOP = 46;
constexpr int ROW_H    = 26;
constexpr int BTN_W    = 50;
constexpr int BTN_H    = 20;

// Each test finds its chip at a speed that poor wiring still carries, then
// steps up to the speed the tools use. A bus that only works slowly is a
// different fault from one that does not work.
constexpr uint32_t PROBE_HZ = 100000;
constexpr uint32_t MID_HZ   = 1000000;
constexpr uint32_t CC_HZ    = 4000000;    // the SubGHz tools
constexpr uint32_t NRF_HZ   = 10000000;   // the 2.4 GHz tools
const SPISettings kSlow(PROBE_HZ, MSBFIRST, SPI_MODE0);

void setResult(Row& r, Verdict v, const char* brief, const char* fmt, ...) {
  r.verdict = v;
  snprintf(r.brief, sizeof(r.brief), "%s", brief);
  va_list args;
  va_start(args, fmt);
  vsnprintf(r.detail, sizeof(r.detail), fmt, args);
  va_end(args);
}

/*──────────────────────── The shared bus ────────────────────────*/

// Every chip select high, the bus restarted on its own pins, every CE low.
void prepareBus() {
  reclaimSharedSpiBus();
  // A pull-up on MISO for as long as the tests run. A chip that answers
  // overrides it; with no chip the line reads all ones, not whatever an open
  // wire happens to pick up, which can pass for an answer.
  pinMode(CC1101_MISO, INPUT_PULLUP);
  // An SD card lets go of MISO only once it has been clocked while
  // deselected.
  SPI.beginTransaction(kSlow);
  SPI.transfer(0xFF);
  SPI.endTransaction();
  const int cePins[] = {CE_PIN_1, CE_PIN_2, CE_PIN_3};
  for (int pin : cePins) {
    if (pin >= 0) {
      pinMode(pin, OUTPUT);
      digitalWrite(pin, LOW);
    }
  }
}

// With nothing selected no chip drives MISO, so the pull-up takes it high.
// One that stays low is being held there.
bool misoRestsHigh() {
  delay(2);
  return digitalRead(CC1101_MISO);
}

void failBusHeld(Row& r) {
  setResult(r, Verdict::Fail, "FAIL  bus held low",
            "MISO (GPIO %d) is low with no chip selected. A module whose chip "
            "select wire is off is holding the bus, or MISO is shorted to GND. "
            "Unplug modules one at a time to find it.",
            (int)CC1101_MISO);
}

// Whether a pin follows a level some chip drives onto it. The pull works
// against the level looked for, so an open wire does not pass by luck (it
// still can on GPIO 34 to 39 of a classic ESP32, which have no pulls: the
// caller asks more than once).
bool pinReads(int pin, bool level) {
  pinMode(pin, level ? INPUT_PULLDOWN : INPUT_PULLUP);
  delay(1);
  const bool ok = (digitalRead(pin) == (level ? HIGH : LOW));
  pinMode(pin, INPUT);
  return ok;
}

void failAtSpeed(Row& r, uint32_t hz, uint32_t toolsHz, int wrong) {
  char brief[26];
  snprintf(brief, sizeof(brief), "FAIL  bad at %lu MHz", (unsigned long)(hz / 1000000));
  setResult(r, Verdict::Fail, brief,
            "Answers at 100 kHz, but %d of 32 transfers went wrong at %lu MHz "
            "and the tools run at %lu. Slow edges on the bus: long or thin "
            "wires, a poor joint, or a module with no GND wire of its own.",
            wrong, (unsigned long)(hz / 1000000), (unsigned long)(toolsHz / 1000000));
}

/*──────────────────────── CC1101 ────────────────────────*/

constexpr uint8_t CC_IOCFG2 = 0x00, CC_IOCFG0 = 0x02, CC_SYNC1 = 0x04, CC_MCSM0 = 0x18;
constexpr uint8_t CC_SRES = 0x30, CC_SRX = 0x34, CC_SIDLE = 0x36, CC_SPWD = 0x39;
constexpr uint8_t CC_PARTNUM = 0x30, CC_VERSION = 0x31, CC_MARCSTATE = 0x35;  // status registers
constexpr uint8_t CC_GDO_HIGH_Z = 0x2E, CC_GDO_LOW = 0x2F, CC_GDO_HIGH = 0x6F;

// Selected, the chip holds MISO high until its crystal is running.
bool ccWaitReady(uint32_t maxMs) {
  const uint32_t start = millis();
  while (digitalRead(CC1101_MISO)) {
    if (millis() - start > maxMs) return false;
  }
  return true;
}

uint8_t ccTransfer(uint8_t header, uint8_t value, const SPISettings& speed) {
  SPI.beginTransaction(speed);
  digitalWrite(CC1101_CS, LOW);
  ccWaitReady(20);
  SPI.transfer(header);
  const uint8_t reply = SPI.transfer(value);
  digitalWrite(CC1101_CS, HIGH);
  SPI.endTransaction();
  return reply;
}

void ccStrobe(uint8_t strobe) {
  SPI.beginTransaction(kSlow);
  digitalWrite(CC1101_CS, LOW);
  ccWaitReady(20);
  SPI.transfer(strobe);
  digitalWrite(CC1101_CS, HIGH);
  SPI.endTransaction();
}

void ccWrite(uint8_t reg, uint8_t value, const SPISettings& speed = kSlow) {
  ccTransfer(reg, value, speed);
}
uint8_t ccRead(uint8_t reg, const SPISettings& speed = kSlow) {
  return ccTransfer(reg | 0x80, 0, speed);
}
uint8_t ccStatus(uint8_t reg) { return ccTransfer(reg | 0xC0, 0, kSlow); }

// Has the chip drive a GDO pin low then high, and watches the ESP32's end.
bool ccGdoFollows(uint8_t iocfg, int pin) {
  bool follows = true;
  for (int i = 0; i < 4 && follows; ++i) {
    ccWrite(iocfg, CC_GDO_LOW);
    follows = pinReads(pin, false);
    ccWrite(iocfg, CC_GDO_HIGH);
    follows = follows && pinReads(pin, true);
  }
  ccWrite(iocfg, CC_GDO_HIGH_Z);
  return follows;
}

void testCc1101(Row& r) {
  prepareBus();
  if (!misoRestsHigh()) {
    failBusHeld(r);
    return;
  }
  // The tools drive GDO0 from the ESP32. Here the chip drives it.
  pinMode(CC1101_GDO0, INPUT);
  pinMode(CC1101_GDO2, INPUT);

  // Reset. Twice the chip must pull MISO low: when selected, and again once
  // its crystal is back up.
  SPI.beginTransaction(kSlow);
  digitalWrite(CC1101_CS, LOW);
  bool ready = ccWaitReady(50);
  if (ready) {
    SPI.transfer(CC_SRES);
    delayMicroseconds(100);
    ready = ccWaitReady(50);
  }
  digitalWrite(CC1101_CS, HIGH);
  SPI.endTransaction();
  if (!ready) {
    setResult(r, Verdict::Fail, "FAIL  no answer",
              "MISO never dropped when the chip was selected. Check 3V3 and "
              "GND at the module, then CS (GPIO %d) and MISO (GPIO %d).",
              (int)CC1101_CS, (int)CC1101_MISO);
    return;
  }

  const uint8_t part = ccStatus(CC_PARTNUM);
  const uint8_t version = ccStatus(CC_VERSION);
  Serial.printf("[radiotest] cc1101 part 0x%02X version 0x%02X\n", part, version);
  if (version == 0x00 || version == 0xFF) {
    setResult(r, Verdict::Fail, "FAIL  no chip ID",
              "The chip ID reads 0x%02X: something answers the chip select but "
              "no data comes back. Check SCK (GPIO %d), MOSI (GPIO %d) and "
              "MISO (GPIO %d).",
              version, (int)CC1101_SCK, (int)CC1101_MOSI, (int)CC1101_MISO);
    return;
  }
  if (part != 0x00) {
    setResult(r, Verdict::Fail, "FAIL  garbled ID",
              "Part 0x%02X, version 0x%02X; a CC1101 gives part 0x00. A loose "
              "SPI wire, or a second chip answering at the same time.",
              part, version);
    return;
  }

  static const uint8_t kPatterns[] = {0xA5, 0x5A, 0x0F, 0xF0};
  for (uint8_t pattern : kPatterns) {
    ccWrite(CC_SYNC1, pattern);
    if (ccRead(CC_SYNC1) != pattern) {
      setResult(r, Verdict::Fail, "FAIL  no write",
                "The chip gives its ID but a register does not keep what is "
                "written to it. Check MOSI (GPIO %d) and SCK (GPIO %d).",
                (int)CC1101_MOSI, (int)CC1101_SCK);
      return;
    }
  }

  for (uint32_t hz : {MID_HZ, CC_HZ}) {
    const SPISettings speed(hz, MSBFIRST, SPI_MODE0);
    int wrong = 0;
    for (int i = 0; i < 32; ++i) {
      const uint8_t pattern = (uint8_t)(i * 37 + 11);
      ccWrite(CC_SYNC1, pattern, speed);
      if (ccRead(CC_SYNC1, speed) != pattern) ++wrong;
    }
    if (wrong) {
      failAtSpeed(r, hz, CC_HZ, wrong);
      return;
    }
  }

  // Receive mode, with a calibration on the way in.
  ccWrite(CC_MCSM0, 0x18);
  ccStrobe(CC_SIDLE);
  ccStrobe(CC_SRX);
  uint8_t state = 0;
  const uint32_t start = millis();
  do {
    state = ccStatus(CC_MARCSTATE) & 0x1F;
  } while ((state < 0x0D || state > 0x0F) && millis() - start < 30);
  ccStrobe(CC_SIDLE);
  if (state < 0x0D || state > 0x0F) {
    setResult(r, Verdict::Fail, "FAIL  no receive",
              "The registers work, but the radio stays in state 0x%02X and "
              "never reaches receive. That points at the module, not the wiring.",
              state);
    return;
  }

  const bool gdo0 = ccGdoFollows(CC_IOCFG0, CC1101_GDO0);
  const bool gdo2 = ccGdoFollows(CC_IOCFG2, CC1101_GDO2);
  ccStrobe(CC_SPWD);  // asleep until a tool resets it

  if (!gdo0 && !gdo2) {
    setResult(r, Verdict::Fail, "FAIL  GDO0, GDO2",
              "SPI is fine, but neither GDO0 (GPIO %d) nor GDO2 (GPIO %d) "
              "follows the chip. Nothing can be sent or received until those "
              "two wires are right.",
              (int)CC1101_GDO0, (int)CC1101_GDO2);
  } else if (!gdo0) {
    setResult(r, Verdict::Fail, "FAIL  GDO0",
              "SPI is fine, but GDO0 (GPIO %d) does not follow the chip. It "
              "carries data into the radio: sending and replay will not work.",
              (int)CC1101_GDO0);
  } else if (!gdo2) {
    setResult(r, Verdict::Fail, "FAIL  GDO2",
              "SPI is fine, but GDO2 (GPIO %d) does not follow the chip. It "
              "carries data out of the radio: receiving will not work.",
              (int)CC1101_GDO2);
  } else {
    char brief[26];
    snprintf(brief, sizeof(brief), "PASS  version 0x%02X", version);
    setResult(r, Verdict::Pass, brief,
              "CC1101 answering. Registers, the bus at 4 MHz, receive mode, "
              "GDO0 and GDO2 all check out.%s",
              version == 0x14 ? "" : " The version is not the usual 0x14: a "
                                     "clone or a close relative, usually fine.");
  }
}

/*──────────────────────── nRF24L01 ────────────────────────*/

constexpr uint8_t NRF_CONFIG = 0x00, NRF_EN_AA = 0x01, NRF_SETUP_AW = 0x03, NRF_SETUP_RETR = 0x04;
constexpr uint8_t NRF_RF_CH = 0x05, NRF_RF_SETUP = 0x06, NRF_STATUS = 0x07, NRF_FIFO_STATUS = 0x17;
constexpr uint8_t NRF_W_REGISTER = 0x20, NRF_W_TX_PAYLOAD = 0xA0, NRF_FLUSH_TX = 0xE1;
constexpr uint8_t NRF_FLUSH_RX = 0xE2, NRF_NOP = 0xFF;
constexpr uint8_t NRF_CONFIG_TX = 0x0E;   // powered up, transmitter, 2-byte CRC
constexpr uint8_t NRF_CONFIG_OFF = 0x08;  // the reset value: powered down
constexpr uint8_t NRF_TX_DS = 0x20;

// Sends a command and n bytes after it; returns the status byte.
uint8_t nrfCommand(int csn, uint8_t command, const uint8_t* out, uint8_t* in, uint8_t n,
                   const SPISettings& speed = kSlow) {
  SPI.beginTransaction(speed);
  digitalWrite(csn, LOW);
  delayMicroseconds(5);  // the status byte's first bit is already on MISO
  const uint8_t status = SPI.transfer(command);
  for (uint8_t i = 0; i < n; ++i) {
    const uint8_t b = SPI.transfer(out ? out[i] : NRF_NOP);
    if (in) in[i] = b;
  }
  digitalWrite(csn, HIGH);
  SPI.endTransaction();
  return status;
}

uint8_t nrfRead(int csn, uint8_t reg, const SPISettings& speed = kSlow) {
  uint8_t value = 0;
  nrfCommand(csn, reg, nullptr, &value, 1, speed);
  return value;
}
void nrfWrite(int csn, uint8_t reg, uint8_t value, const SPISettings& speed = kSlow) {
  nrfCommand(csn, NRF_W_REGISTER | reg, &value, nullptr, 1, speed);
}

// Sends one 4-byte packet, unacknowledged. A packet leaves only while CE is
// high, so "sent" also says the CE wire is there.
bool nrfSendsPacket(int ce, int csn, uint8_t rfSetup) {
  static const uint8_t kPayload[4] = {'V', 'R', 'F', '?'};
  nrfWrite(csn, NRF_RF_SETUP, rfSetup);
  nrfWrite(csn, NRF_STATUS, 0x70);
  nrfCommand(csn, NRF_FLUSH_TX, nullptr, nullptr, 0);
  nrfCommand(csn, NRF_W_TX_PAYLOAD, kPayload, nullptr, sizeof(kPayload));

  bool sent = false;
  digitalWrite(ce, HIGH);
  const uint32_t start = millis();
  do {
    sent = nrfCommand(csn, NRF_NOP, nullptr, nullptr, 0) & NRF_TX_DS;
  } while (!sent && millis() - start < 20);
  digitalWrite(ce, LOW);
  return sent;
}

void nrfPowerDown(int csn) {
  nrfWrite(csn, NRF_CONFIG, NRF_CONFIG_OFF);
  nrfCommand(csn, NRF_FLUSH_TX, nullptr, nullptr, 0);
  nrfCommand(csn, NRF_FLUSH_RX, nullptr, nullptr, 0);
  nrfWrite(csn, NRF_STATUS, 0x70);
}

void testNrf24(Row& r) {
  const int ce = r.ce;
  const int csn = r.csn;
  prepareBus();
  if (!misoRestsHigh()) {
    failBusHeld(r);
    return;
  }
  pinMode(csn, OUTPUT);
  digitalWrite(csn, HIGH);
  delay(5);  // power-on reset, in case the module has just been plugged in

  // Address width is 1 to 3 on a real chip, and status has its top bit clear.
  const uint8_t status = nrfCommand(csn, NRF_NOP, nullptr, nullptr, 0);
  bool statusSteady = !(status & 0x80) && status != 0x00;
  for (int i = 0; i < 3; ++i) {
    statusSteady = statusSteady && (nrfCommand(csn, NRF_NOP, nullptr, nullptr, 0) == status);
  }
  const uint8_t width = nrfRead(csn, NRF_SETUP_AW);
  const uint8_t config = nrfRead(csn, NRF_CONFIG);
  const uint8_t rfSetup = nrfRead(csn, NRF_RF_SETUP);
  Serial.printf("[radiotest] nrf24 csn %d status 0x%02X config 0x%02X width 0x%02X rf 0x%02X\n",
                csn, status, config, width, rfSetup);
  if (statusSteady && (width < 1 || width > 3)) {
    // A chip sends its status whatever it is asked, so a steady status says
    // the chip, its power, CSN, SCK and MISO are there. Registers that read
    // wrong on top of that mean it is not being asked what was sent.
    setResult(r, Verdict::Fail, "FAIL  MOSI",
              "The chip sends a steady status (0x%02X) but its registers read "
              "wrong (config 0x%02X, address width 0x%02X): commands are not "
              "getting to it. Check MOSI (GPIO %d) at this module.",
              status, config, width, (int)CC1101_MOSI);
    return;
  }
  if ((status & 0x80) || width < 1 || width > 3) {
    const bool high = (status == 0xFF && width == 0xFF);
    const bool low = (status == 0x00 && width == 0x00);
    setResult(r, Verdict::Fail, "FAIL  no answer",
              "%s Check 3V3 and GND at the module, then CSN (GPIO %d), MISO "
              "(GPIO %d) and SCK (GPIO %d).",
              high ? "Every read comes back 0xFF: nothing is driving MISO."
                   : low ? "Every read comes back 0x00: MISO stays low."
                         : "The answer is garbled, as from a loose wire.",
              csn, (int)CC1101_MISO, (int)CC1101_SCK);
    return;
  }

  static const uint8_t kChannels[] = {0x2A, 0x55, 0x00, 0x7F};
  for (uint8_t channel : kChannels) {
    nrfWrite(csn, NRF_RF_CH, channel);
    if (nrfRead(csn, NRF_RF_CH) != channel) {
      setResult(r, Verdict::Fail, "FAIL  no write",
                "The chip answers but a register does not keep what is written "
                "to it. Check MOSI (GPIO %d). If the wires are right, the 3V3 "
                "supply may be sagging.",
                (int)CC1101_MOSI);
      return;
    }
  }

  for (uint32_t hz : {MID_HZ, NRF_HZ}) {
    const SPISettings speed(hz, MSBFIRST, SPI_MODE0);
    int wrong = 0;
    for (int i = 0; i < 32; ++i) {
      const uint8_t channel = (uint8_t)((i * 37 + 11) & 0x7F);
      nrfWrite(csn, NRF_RF_CH, channel, speed);
      if (nrfRead(csn, NRF_RF_CH, speed) != channel) ++wrong;
    }
    if (wrong) {
      failAtSpeed(r, hz, NRF_HZ, wrong);
      return;
    }
  }

  // Only the + chip has the 250 kbps bit.
  nrfWrite(csn, NRF_RF_SETUP, 0x20);
  const bool plus = nrfRead(csn, NRF_RF_SETUP) & 0x20;

  // One packet at the lowest power, then one at the highest, where the
  // module draws the most. Channel 76 is in the band everywhere.
  nrfWrite(csn, NRF_EN_AA, 0x00);
  nrfWrite(csn, NRF_SETUP_RETR, 0x00);
  nrfWrite(csn, NRF_RF_CH, 76);
  nrfWrite(csn, NRF_CONFIG, NRF_CONFIG_TX);
  delay(5);
  const bool sentLow = nrfSendsPacket(ce, csn, 0x00);
  const bool waiting = !(nrfRead(csn, NRF_FIFO_STATUS) & 0x10);
  const bool sentHigh = sentLow && nrfSendsPacket(ce, csn, 0x06);
  const bool resetItself = (nrfRead(csn, NRF_CONFIG) != NRF_CONFIG_TX);
  nrfPowerDown(csn);

  if (resetItself) {
    setResult(r, Verdict::Fail, "FAIL  power",
              "The module lost its settings while transmitting: its 3V3 supply "
              "dips under load. Solder a 10 uF capacitor across VCC and GND at "
              "the module, and keep the power wires short.");
  } else if (!sentLow && waiting) {
    setResult(r, Verdict::Fail, "FAIL  CE",
              "SPI is fine, but a packet loaded for sending never left: CE "
              "(GPIO %d) is not reaching the module. Scanning and sending both "
              "need it.",
              ce);
  } else if (!sentLow) {
    setResult(r, Verdict::Fail, "FAIL  no transmit",
              "SPI is fine and CE (GPIO %d) was raised, but the chip did not "
              "report the packet as sent. That points at the module.",
              ce);
  } else if (!sentHigh) {
    setResult(r, Verdict::Fail, "FAIL  power",
              "Sends at the lowest power but not at full power: the 3V3 supply "
              "cannot keep up. Solder a 10 uF capacitor across VCC and GND at "
              "the module.");
  } else {
    setResult(r, Verdict::Pass, plus ? "PASS  nRF24L01+" : "PASS  nRF24L01",
              "Answering. Registers, the bus at 10 MHz, CE and a test packet "
              "at low and full power all check out.%s",
              plus ? "" : " This is the older chip without the +: it has no "
                          "250 kbps mode.");
  }
}

/*──────────────────────── PN532 ────────────────────────*/

void testPn532(Row& r) {
  prepareBus();
  // The PN532 driver toggles the bus pins itself, so the SPI peripheral has
  // to let go of them first.
  SPI.end();
  const uint32_t version = RfidNfc::probeVersion();
  Serial.printf("[radiotest] pn532 version 0x%08lX\n", (unsigned long)version);
  prepareBus();

  if ((version >> 24) == 0x32) {
    char brief[26];
    snprintf(brief, sizeof(brief), "PASS  firmware %u.%u",
             (unsigned)((version >> 16) & 0xFF), (unsigned)((version >> 8) & 0xFF));
    setResult(r, Verdict::Pass, brief, "PN532 answering over SPI.");
  } else if (version) {
    setResult(r, Verdict::Fail, "FAIL  wrong chip",
              "Something answers, but as chip 0x%02X, not a PN532 (0x32). "
              "A loose wire, or another module on these pins.",
              (unsigned)(version >> 24));
  } else {
    setResult(r, Verdict::Fail, "FAIL  no answer",
              "No answer. Check 3V3 and GND, SS (GPIO %d), and that the "
              "board's mode switches select SPI. MOSI (GPIO %d) and MISO "
              "(GPIO %d) swapped is the usual mistake.",
              (int)PN532_SS, (int)PN532_MOSI, (int)PN532_MISO);
  }
}

/*──────────────────────── GPS ────────────────────────*/

struct GpsHeard {
  int bytes;
  int sentences;  // NMEA lines whose checksum is right
  bool fix;
};

// "$....*hh": the two hex digits are the XOR of everything between $ and *.
bool nmeaChecksumOk(const char* line, int len) {
  if (len < 9 || line[0] != '$') return false;
  uint8_t sum = 0;
  int i = 1;
  for (; i < len && line[i] != '*'; ++i) sum ^= (uint8_t)line[i];
  if (i + 2 >= len) return false;
  return strtol(line + i + 1, nullptr, 16) == sum;
}

// GGA carries the fix quality in its sixth field: 0 is no fix.
bool nmeaGgaHasFix(const char* line) {
  if (strncmp(line + 3, "GGA", 3) != 0) return false;
  int field = 0;
  for (const char* p = line; *p; ++p) {
    if (*p == ',' && ++field == 6) return p[1] >= '1' && p[1] <= '9';
  }
  return false;
}

GpsHeard gpsListen(uint32_t baud, uint32_t forMs) {
  GpsHeard heard = {0, 0, false};
  HardwareSerial port(GPS_UART_NUM);
  port.begin(baud, SERIAL_8N1, GPS_UART_RX, -1);
  char line[100];
  int len = 0;
  const uint32_t start = millis();
  while (millis() - start < forMs) {
    while (port.available()) {
      const char c = (char)port.read();
      ++heard.bytes;
      if (c == '$') len = 0;
      if (c == '\r' || c == '\n') {
        line[len] = '\0';
        if (nmeaChecksumOk(line, len)) {
          ++heard.sentences;
          heard.fix = heard.fix || nmeaGgaHasFix(line);
        }
        len = 0;
      } else if (len < (int)sizeof(line) - 1) {
        line[len++] = c;
      }
    }
    delay(5);
  }
  port.end();
  return heard;
}

void testGps(Row& r) {
  if (GpsWardriver::statusBarGpsIconActive()) {
    setResult(r, Verdict::Pass, "PASS  in use",
              "The wardriver is running in the background and has the GPS, so "
              "it is left alone. Stop the wardriver for a full test.");
    return;
  }

  GpsHeard heard = gpsListen(GPS_UART_BAUD, 2500);
  Serial.printf("[radiotest] gps %d bytes, %d sentences\n", heard.bytes, heard.sentences);
  if (heard.sentences) {
    char brief[26];
    snprintf(brief, sizeof(brief), "PASS  %s", heard.fix ? "has a fix" : "no fix yet");
    setResult(r, Verdict::Pass, brief,
              "%d good NMEA sentences in 2.5 s at %d baud. %s",
              heard.sentences, (int)GPS_UART_BAUD,
              heard.fix ? "The module has a position fix."
                        : "No position fix yet, which is normal indoors and for "
                          "the first minutes after power-up.");
    return;
  }
  // A module sends hundreds of bytes a second, at any speed. A stray byte
  // or two is an open pin.
  if (heard.bytes < 16) {
    setResult(r, Verdict::Fail, "FAIL  silent",
              "Nothing received in 2.5 s. Check the module's power, and that "
              "its TX pin goes to GPIO %d. Most modules blink an LED once they "
              "have a fix, but send data from power-up.",
              (int)GPS_UART_RX);
    return;
  }

  static const uint32_t kOtherBauds[] = {38400, 115200, 4800, 57600};
  for (uint32_t baud : kOtherBauds) {
    if (baud == GPS_UART_BAUD) continue;
    if (gpsListen(baud, 1300).sentences) {
      setResult(r, Verdict::Fail, "FAIL  wrong baud",
                "The module is talking at %lu baud and the firmware listens at "
                "%d. Set the module to %d, or use one that ships at that speed.",
                (unsigned long)baud, (int)GPS_UART_BAUD, (int)GPS_UART_BAUD);
      return;
    }
  }
  setResult(r, Verdict::Fail, "FAIL  not NMEA",
            "%d bytes arrived on GPIO %d but none of it is NMEA at any common "
            "speed. Noise on an open pin, or a module that is not sending NMEA.",
            heard.bytes, (int)GPS_UART_RX);
}

/*──────────────────────── Screen ────────────────────────*/

int footerTop() { return tft.height() - FeatureUI::FOOTER_H; }
int rowY(int i) { return LIST_TOP + i * ROW_H; }
int panelTop() { return LIST_TOP + s_rowCount * ROW_H + 4; }

void rowButtonRect(int i, int& x, int& y) {
  x = tft.width() - BTN_W - 6;
  y = rowY(i) + (ROW_H - BTN_H) / 2 - 1;
}

uint16_t verdictInk(Verdict v) {
  switch (v) {
    case Verdict::Pass: return V_BRIGHT;
    case Verdict::Fail: return V_ALERT;
    default:            return V_DIM;
  }
}

void drawRow(int i, const char* busy = nullptr) {
  const Row& r = s_rows[i];
  const int y = rowY(i);
  const int w = tft.width();
  const bool selected = (i == s_sel);

  tft.fillRect(0, y, w, ROW_H - 1, V_BG);
  tft.drawFastHLine(0, y + ROW_H - 1, w, V_FAINT);
  if (selected) tft.fillRect(0, y, 3, ROW_H - 1, V_BRIGHT);

  tft.setTextSize(1);
  tft.setTextFont(2);
  tft.setTextColor(selected ? V_BRIGHT : V_MID, V_BG);
  tft.setCursor(8, y);
  tft.print(r.name);

  tft.setTextFont(1);
  tft.setTextColor(busy ? V_WARN : verdictInk(r.verdict), V_BG);
  tft.setCursor(8, y + 16);
  tft.print(busy ? busy : r.brief);

  int bx, by;
  rowButtonRect(i, bx, by);
  tft.drawRect(bx, by, BTN_W, BTN_H, busy ? V_DIM : V_MID);
  tft.setTextColor(busy ? V_DIM : V_BRIGHT, V_BG);
  tft.setCursor(bx + (BTN_W - tft.textWidth("TEST")) / 2, by + 6);
  tft.print("TEST");
}

// Prints text broken at spaces; stops after maxLines.
void drawWrapped(const char* text, int x, int y, int columns, int maxLines, uint16_t ink) {
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(ink, V_BG);
  char line[48];
  if (columns > (int)sizeof(line) - 1) columns = sizeof(line) - 1;
  for (int n = 0; n < maxLines; ++n) {
    while (*text == ' ') ++text;
    if (!*text) break;
    int take = strlen(text);
    if (take > columns) {
      take = columns;
      while (take > 0 && text[take] != ' ') --take;
      if (take == 0) take = columns;
    }
    memcpy(line, text, take);
    line[take] = '\0';
    tft.setCursor(x, y + n * 10);
    tft.print(line);
    text += take;
  }
}

// The highlighted row's pins, and what its last test found.
void drawPanel() {
  const int top = panelTop();
  const int w = tft.width();
  tft.fillRect(0, top, w, footerTop() - top, V_BG);
  if (s_rowCount == 0) {
    drawWrapped("This board's pin map has no radio modules on it.", 8, top, (w - 16) / 6, 2, V_MID);
    return;
  }
  const Row& r = s_rows[s_sel];
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(V_MID, V_BG);
  tft.setCursor(8, top);
  tft.print(r.pins);
  const int lines = (footerTop() - top - 14) / 10;
  drawWrapped(r.detail, 8, top + 12, (w - 16) / 6, lines,
              r.verdict == Verdict::Untested ? V_DIM : V_BRIGHT);
}

void drawFooter(int pressed = -1) {
  FeatureUI::drawFooterBg();
  FeatureUI::layoutFooter2(s_foot, "Back", FeatureUI::ButtonStyle::Secondary,
                           "Test all", FeatureUI::ButtonStyle::Primary,
                           false, s_rowCount == 0);
  FeatureUI::drawButton(s_foot[0], pressed == 0);
  FeatureUI::drawButton(s_foot[1], pressed == 1);
}

void drawAll() {
  tft.fillRect(0, 20, tft.width(), tft.height() - 20, V_BG);
  drawStatusBar(currentBatteryVoltage, true);
  vaultDrawHeader("RADIO TEST");

  char bus[40];
  snprintf(bus, sizeof(bus), "BUS  SCK %d  MISO %d  MOSI %d", (int)CC1101_SCK,
           (int)CC1101_MISO, (int)CC1101_MOSI);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextColor(V_DIM, V_BG);
  tft.setCursor(10, BUS_Y);
  tft.print(bus);

  for (int i = 0; i < s_rowCount; ++i) drawRow(i);
  drawPanel();
  drawFooter();
}

/*──────────────────────── Rows ────────────────────────*/

Row& addRow(Kind kind, const char* name) {
  Row& r = s_rows[s_rowCount++];
  r.kind = kind;
  r.ce = r.csn = -1;
  snprintf(r.name, sizeof(r.name), "%s", name);
  r.pins[0] = '\0';
  setResult(r, Verdict::Untested, "not tested", "Tap TEST to check this module and its wiring.");
  return r;
}

void buildRows() {
  s_rowCount = 0;
  s_sel = 0;

  if (CC1101_CS >= 0) {
    Row& r = addRow(Kind::Cc1101, "CC1101");
    snprintf(r.pins, sizeof(r.pins), "CS %d  GDO0 %d  GDO2 %d", (int)CC1101_CS,
             (int)CC1101_GDO0, (int)CC1101_GDO2);
  }

  // Boards with fewer than three nRF24s point the spare radios at pins that
  // are already listed: one row for each module, not for each radio number.
  const int8_t nrf[3][2] = {{CE_PIN_1, CSN_PIN_1}, {CE_PIN_2, CSN_PIN_2}, {CE_PIN_3, CSN_PIN_3}};
  int modules = 0;
  for (int i = 0; i < 3; ++i) {
    bool listed = (nrf[i][0] < 0 || nrf[i][1] < 0);
    for (int j = 0; j < i && !listed; ++j) {
      listed = (nrf[j][0] == nrf[i][0] && nrf[j][1] == nrf[i][1]);
    }
    if (listed) continue;
    char name[12];
    snprintf(name, sizeof(name), "nRF24 #%d", ++modules);
    Row& r = addRow(Kind::Nrf24, name);
    r.ce = nrf[i][0];
    r.csn = nrf[i][1];
    snprintf(r.pins, sizeof(r.pins), "CE %d  CSN %d", (int)r.ce, (int)r.csn);
  }

  if (PN532_SS >= 0) {
    Row& r = addRow(Kind::Pn532, "PN532");
    snprintf(r.pins, sizeof(r.pins), "SS %d  SCK %d  MISO %d  MOSI %d", (int)PN532_SS,
             (int)PN532_SCK, (int)PN532_MISO, (int)PN532_MOSI);
  }

  if (GPS_UART_RX >= 0) {
    Row& r = addRow(Kind::Gps, "GPS");
    snprintf(r.pins, sizeof(r.pins), "module TX to GPIO %d, %d baud", (int)GPS_UART_RX,
             (int)GPS_UART_BAUD);
  }
}

void select(int i) {
  if (s_rowCount == 0) return;
  i = (i + s_rowCount) % s_rowCount;
  if (i == s_sel) return;
  const int previous = s_sel;
  s_sel = i;
  drawRow(previous);
  drawRow(s_sel);
  drawPanel();
}

void runTest(int i) {
  select(i);
  Row& r = s_rows[i];
  drawRow(i, "testing...");
  switch (r.kind) {
    case Kind::Cc1101: testCc1101(r); break;
    case Kind::Nrf24:  testNrf24(r);  break;
    case Kind::Pn532:  testPn532(r);  break;
    case Kind::Gps:    testGps(r);    break;
  }
  Serial.printf("[radiotest] %s: %s | %s\n", r.name, r.brief, r.detail);
  drawRow(i);
  drawPanel();
}

void runAll() {
  for (int i = 0; i < s_rowCount; ++i) runTest(i);
  // Leave the first failure on show.
  for (int i = 0; i < s_rowCount; ++i) {
    if (s_rows[i].verdict == Verdict::Fail) {
      select(i);
      break;
    }
  }
}

void waitTouchLift() {
  const uint32_t start = millis();
  while (isTouchDownDismiss() && millis() - start < 800) delay(10);
}

void leave() {
  restoreSdAfterSharedSpi();
  feature_exit_requested = true;
}

}  // namespace

void setup() {
  buildRows();
  currentBatteryVoltage = readBatteryVoltage();
  drawAll();
  waitTouchLift();
}

void loop() {
  if (isButtonPressed(BTN_UP))    { select(s_sel - 1); delay(180); }
  if (isButtonPressed(BTN_DOWN))  { select(s_sel + 1); delay(180); }
  if (isButtonPressed(BTN_LEFT))  { waitButtonRelease(); leave(); return; }
  if (isButtonPressed(BTN_RIGHT)) { waitButtonRelease(); runAll(); }
  if (isButtonPressed(BTN_SELECT) && s_rowCount) {
    waitButtonRelease();
    runTest(s_sel);
  }

  int x, y;
  if (!readTouchXY(x, y)) {
    delay(15);
    return;
  }

  const int hit = FeatureUI::hit(s_foot, 2, x, y);
  if (hit >= 0) {
    drawFooter(hit);
    waitTouchLift();
    drawFooter();
    if (hit == 0) {
      leave();
    } else {
      runAll();
    }
    return;
  }

  if (y >= LIST_TOP && y < LIST_TOP + s_rowCount * ROW_H) {
    const int row = (y - LIST_TOP) / ROW_H;
    int bx, by;
    rowButtonRect(row, bx, by);
    waitTouchLift();
    // The whole right end of the row is the button: the outline is small.
    if (x >= bx - 10) {
      runTest(row);
    } else {
      select(row);
    }
  }
}

}  // namespace RadioTest
