// Linux stand-in for desktop_serial.cpp: Serial writes to stdout, reads nothing.
#include <Arduino.h>
#include <cstdio>
DesktopSerial Serial;
int DesktopSerial::available() { return 0; }
int DesktopSerial::read() { return -1; }
int DesktopSerial::peek() { return -1; }
size_t DesktopSerial::write(uint8_t b) { return fwrite(&b, 1, 1, stdout); }
size_t DesktopSerial::write(const uint8_t *buf, size_t n) { return fwrite(buf, 1, n, stdout); }
void DesktopSerial::flush() { fflush(stdout); }
