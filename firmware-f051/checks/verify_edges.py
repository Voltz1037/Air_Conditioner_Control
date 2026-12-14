"""Cross-check C with the unlimited offline reference and MCU memory limit."""
from pathlib import Path
import collections
import lzma
import os
import subprocess
import tempfile

def bounded_reference(x, s, e, off, fallback):
    # During confirmation the ring has data through end+2.
    mid=e-250
    r=sorted(x[mid-3:mid+3])
    amp=(r[2]+r[3])/2
    if amp<2*off or 3*r[0]<2*r[-1] or r[0]<=off:return fallback
    gate=amp*(.70 if amp>=3000 else .65)
    i=s
    while i<=s+2 and x[i]<gate:i+=1
    if i>s+2 or x[i-1]>=gate:return fallback
    j=e
    while j>e-9 and x[j-1]<gate:j-=1
    if x[j-1]<gate or x[j]>=gate:return fallback
    rise=(i-1)+(gate-x[i-1])/(x[i]-x[i-1])
    fall=(j-1)+(x[j-1]-gate)/(x[j-1]-x[j])
    return max(4,min(4*((53*(e-s)+4)//8),4*round((fall-rise)*26.5/4)))

def fallback(x,e,off):
    width = 4*((53*(e-1)+4)//8)
    r=sorted(x[e-10:e-4])
    if r[0]<=off or 3*r[0]<2*r[-1]:return width
    gate=max(off,(r[2]+r[3])//4)
    back=0
    while back<3 and x[e-1-back]<gate:back+=1
    return width-4*((back*53+4)//8)

def main():
    # Frozen reference: class, expected us, off threshold, start index,
    # width in windows, then width+4 ADC spans (one before, three after).
    here = Path(__file__).resolve().parent
    with lzma.open(here / "ir3-edges.txt.xz", "rt", encoding="ascii") as data:
        cases = [line.rstrip().split(" ", 2) for line in data]
    payload = "".join(line + "\n" for _, _, line in cases)
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / ("edges.exe" if os.name == "nt" else "edges")
        subprocess.run([os.getenv("CC", "cc"), "-O2", str(here / "edges.c"), "-o", str(exe)],
                       check=True)
        result = subprocess.run([str(exe)], input=payload, text=True, stdout=subprocess.PIPE,
                                check=True).stdout.splitlines()
    assert len(result) == len(cases)
    full = collections.defaultdict(list)
    bounded = collections.defaultdict(list)
    for (group, value, line), actual in zip(cases, map(int, result)):
        off, _, w, data = line.split(" ", 3)
        expected = int(value)
        full[group].append(abs(actual - expected))
        if int(w) > 500:
            x = list(map(int, data.split()))
            e = 1 + int(w)
            expected = bounded_reference(x, 1, e, int(off), fallback(x, e, int(off)))
        delta = abs(actual - expected)
        assert delta <= 4, (group, w, actual, expected)
        bounded[group].append(delta)
    assert {g: len(v) for g, v in full.items()} == {"measured": 46, "model": 18848, "stress": 965}
    assert max(full["measured"]) == 0
    for group, err in full.items():
        print(f"{group}: n={len(err)}, identical={err.count(0)}, "
              f"max delta vs unlimited={max(err)} us, "
              f"vs 256-window reference={max(bounded[group])} us")


if __name__ == "__main__":
    main()
