// Globals and helpers a firmware project normally provides.
#include <SPI.h>
#include <Wire.h>
SPIClass SPI;
TwoWire Wire, Wire1, Wire2;
int freeRam() { return 0; }
int freeExtRam(bool) { return 0; }
