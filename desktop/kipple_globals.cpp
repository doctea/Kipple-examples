// What a firmware normally provides itself, that the libraries expect: the stand-in for the
// hardware (kipple-replicant) leaves these to the firmware.
int freeRam() {
	return 0;
}
int freeExtRam(bool) {
	return 0;
}
