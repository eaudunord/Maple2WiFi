// Only the two calls in the matched ID routine use this pointer.
// Leave the game's general G2 read function and other clients intact.
typedef unsigned char byte;
// Direct ID readers use these same two bytes without a G2 helper.
const byte modem_identity[2] = {2, 0x10};
int modem_id(unsigned addr, byte *out, unsigned width, unsigned count, int a, int b) {
    if (!out || width != 1 || count != 1 || a || b) return -1;
    if (addr == 0xa0600000u) *out = modem_identity[0];       // USA
    else if (addr == 0xa0600004u) *out = modem_identity[1]; // Rockwell 33.6
    else return -1;
    return 0;
}
