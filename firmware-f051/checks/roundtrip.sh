#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
src="../deps/irremote/src"
opts="-D_IR_ENABLE_DEFAULT_=false -DDECODE_MITSUBISHI112=1 -DSEND_COOLIX48=1"
for p in HAIER_AC HAIER_AC_YRW02 HAIER_AC160 HAIER_AC176 GREE MIDEA COOLIX TCL112AC KELVINATOR DAIKIN DAIKIN152 PANASONIC_AC ELECTRA_AC KELON KELON168 TCL96AC TEKNOPOINT; do opts="$opts -DSEND_$p=1 -DDECODE_$p=1"; done
g++ -std=c++11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -I. -I"$src" -include Arduino.h $opts build/*.cpp checks/roundtrip.cpp -o /tmp/ac-f051-protocols
/tmp/ac-f051-protocols
