"""Feed checks/skyworth.c generated legacy records without a dump of device memory."""


def example(mark, repeats, glitch):
    # All durations in 4 us ticks. Move falling edges, preserve each bit period.
    ticks = [1125, 1125]
    for bit in range(31, -1, -1):
        period = 560 if (0x707030CF >> bit) & 1 else 280
        if glitch and bit == 30:
            ticks.extend([mark, 24, 16, period - mark - 40])
        else:
            ticks.extend([mark, period - mark])
    ticks.append(mark)
    for n in range(repeats):
        ticks.extend([11500 if n == 0 else 24000, 1125, 1125, mark, 560 - mark, mark])
    return ticks


for number, width in enumerate([140, 145, 153, 159, 179, 192, 205], 1):
    wave = example(width, 1 + number % 3, number == 5)
    print(f"IRSCENE slot={number:02} result=ok owner=1 hz=38000 segments={len(wave)} tick_us=4")
    for start in range(0, len(wave), 16):
        data = ",".join(map(str, wave[start:start + 16]))
        print(f"IRWAVE slot={number:02} first={start + 1} ticks={data}")
