#pragma once

#include <stdint.h>

/** PN532-based RFID/NFC (ported from NullTag-style flows). Install "Adafruit PN532". */
namespace RfidNfc {

/** Probe PN532 on SPI (shared bus). On failure, remounts SD; on success, hands SPI to SD pins until session exit. */
bool begin();

/** Asks the PN532 for its firmware version, for the Radio Test. 0 = no answer.
 *  The caller owns the bus: the driver toggles the PN532 pins itself. */
uint32_t probeVersion();

/** Clear session-retry flag before entering a feature loop. */
void clearSessionRetry();

/** @return true once if user pressed Ready on a failure result screen. */
bool consumeSessionRetry();

void sessionCardReader();
void sessionClone();
void sessionErase();
void sessionDump();
void sessionDecodeAccess();
void sessionJamReader();
void sessionDisruptEmulate();
void sessionTagDisrupt();

} // namespace RfidNfc
