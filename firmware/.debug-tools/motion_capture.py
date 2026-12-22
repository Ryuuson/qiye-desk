"""Read one prompted 26 s QMI8658 recording, retaining only sensor rows."""
import csv
import math
from pathlib import Path
import sys
import time

ROOT = Path(__file__).resolve().parent

data = ROOT / "motion.csv"
stages = [("still",1500,5800), ("typing",7100,11800),
          ("turn",13100,18800), ("shake",20100,25800)]


def capture(setting=None):
    sys.path.insert(0, str(ROOT / "esptool-py"))
    import serial
    from serial.tools.list_ports import comports

    target = next((p.device for p in comports() if (p.vid,p.pid)==(0x303A,0x1001)
                   and (p.serial_number or "").lower()=="b8:1f:3f:d6:33:3c"),None)
    if not target:
        sys.exit("Qiye board not connected")
    link = serial.Serial(baudrate=115200, timeout=3, write_timeout=1)
    link.port = target
    link.dtr = link.rts = False
    rows = []
    with link:
        link.reset_input_buffer()
        command=b"@BASE\n" if "baseline" in sys.argv else b"@GUIDE\n" if "guided" in sys.argv else b"@IMU\n"
        link.write(("@CAL|%d|%d\n" % setting).encode() if setting else command)
        stop = time.monotonic() + 22
        while time.monotonic() < stop:
            line = link.readline().decode("ascii", "ignore").strip()
            if line.startswith(("IMU_ID,","IMU_BUS,","[QMI8658]","ESP-ROM:","rst:","Guru Meditation","Setup done","E (")):
                print(line,flush=True)
            elif line.startswith("IMU_CAL,") or line=="IMU_SAVE_FAILED":
                print(line,flush=True)
                return
            elif line.startswith("IMU_READY,"):
                print(line, flush=True)
                if line.endswith(",0") or line.startswith("IMU_READY,0,0"):
                    sys.exit("Go to Home or check QMI8658 startup")
                stop = time.monotonic() + 124
            elif line == "IMU_START":
                print(line, flush=True)
                stop = time.monotonic() + 31
            elif line == "IMU_DONE":
                break
            elif line == "IMU_CANCEL":
                if rows:
                    with data.with_name("motion-partial.csv").open("w",newline="") as file:
                        csv.writer(file).writerows(rows)
                    stats(rows)
                sys.exit("Recording cancelled")
            elif line.startswith("IMU,"):
                fields = line.split(",")[1:]
                if len(fields)==9:
                    rows.append([float(v) for v in fields])
        else:
            sys.exit("IMU timeout")
    if not rows:
        sys.exit("No samples")
    output=data.with_name("motion-idle.csv") if "baseline" in sys.argv else data
    with output.open("w",newline="") as file:
        csv.writer(file).writerows(rows)
    return rows


def motion(rows):
    base=None
    last=-1000
    for ms,a,g,x,y,z,gx,gy,gz in rows:
        if not a:
            continue
        dt=ms-last
        if base is None or dt>230:
            base=x
        delta=x-base
        base+=dt/(240+dt)*delta
        yield ms,delta,math.hypot(gx,gy,gz) if g else 0
        last=ms


def hits(samples,accel,rotation):
    events=[]
    quiet=None
    last=stroke_time=strokes=direction=0
    blocked=False
    for ms,x,g in samples:
        if ms-last>230:
            strokes=0
            quiet=None
        last=ms
        if blocked:
            if abs(x)>=accel/2 or g>=rotation:
                quiet=None
            elif quiet is None:
                quiet=ms
            if quiet is not None and ms-events[-1]>=1000 and ms-quiet>=320:
                blocked=False
            continue
        if abs(x)<accel:
            continue
        sign=1 if x>0 else -1
        interval=ms-stroke_time
        if interval>310:
            strokes=0
        if strokes and sign==direction:
            continue
        if interval<65:
            strokes=0
        direction=sign
        stroke_time=ms
        strokes+=1
        if strokes==4:
            events.append(ms)
            blocked=True
            strokes=0
            quiet=None
    return [round(v/1000,3) for v in events]


def stats(rows):
    samples=list(motion(rows))
    print("rows",len(rows),"accel ok",sum(r[1] for r in rows),"gyro ok",sum(r[2] for r in rows))
    print("first sample", rows[0], "unique",len({tuple(r[3:]) for r in rows}))
    for stage,start,end in stages:
        subset=[s for s in samples if start<=s[0]<end]
        if not subset:
            continue
        print(stage,len(subset),"p50/p95/peak")
        for label,column in [("lateral delta g",1),("deg/s",2)]:
            xs=sorted(abs(s[column]) for s in subset)
            print(label,[round(xs[int(q*(len(xs)-1))],4) for q in (.5,.95,1)])
    for a,g in [(0.45,30),(0.40,30),(0.50,30)]:
        print("trigger seconds",a,g,hits(samples,a,g))


if __name__=="__main__":
    if len(sys.argv)==4 and sys.argv[1]=="set":
        capture((int(sys.argv[2]),int(sys.argv[3])))
    elif "replay" in sys.argv:
        with data.open() as file:
            stats([list(map(float,row)) for row in csv.reader(file)])
    else:
        stats(capture())
