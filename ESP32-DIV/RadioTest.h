#pragma once

/* Tools > Radio Test: one row for each radio module this board has pins for,
 * with a test for each. A test talks to the module the way the tools do and,
 * where it fails, names the wire or the part most likely at fault. */
namespace RadioTest {

void setup();
void loop();

}  // namespace RadioTest
