/* State fields verified against SmartIR captures 2780 and 1840. */
static void send_mi96(Device d) {
    const uint8_t mode[] = {9, 9, 12, 10, 11}, fan[] = {0, 1, 0x32, 0x78};
    uint8_t raw[] = {0xb6, 0x23, 0, 0x10, 0x85, 1, 0, 0x3e, 0, 4, 0, 0};
    if (d.on) {
        raw[5] = mode[d.mode];
        raw[6] = d.mode == 3 ? 10 : fan[d.fan];
        raw[7] = d.mode == 4 ? 48 : d.temp * 2;
        raw[8] = d.mode == 4 ? 8 : 0;
    }
    raw[11] = raw[5] ^ raw[6] ^ raw[7] ^ raw[8] ^ raw[9];
    IRsend sender(0);
    sender.sendTcl96Ac(raw, sizeof raw);
}
static void send_hualing(Device d) {
    const uint8_t mode[] = {8, 3, 1, 2, 3}, fan[] = {0, 2, 3, 5};
    uint8_t raw[] = {0x23, 0xcb, 0x26, 1, 0, 0x20, 3, 0, 0x10, 0, 0, 0, 0, 0};
    if (d.on) {
        raw[5] = 0x24;
        raw[6] = mode[d.mode];
        raw[7] = (d.mode == 0 || d.mode == 3) ? 7 : 31 - d.temp;
        raw[8] |= fan[d.fan];
    }
    for (unsigned i = 0; i < 13; i++)
        raw[13] += raw[i];
    IRsend sender(0);
    sender.sendGeneric(3500, 1620, 475, 1200, 475, 390, 475, 100000, raw, 14, 38, false, 0, 33);
}
