"""Switches screen effects on in the running game, films each one and reports how far across it reaches.

Needs ViSSweep.asi next to village.exe (see sweep.cpp), a loaded save and ffmpeg 8 or later.
  python sweep.py out_folder [name ...]     names are the keys of EFFECTS; none means all of them
Set FFMPEG if ffmpeg is not on the PATH. Stand still outdoors, with something visible at both sides.
"""
import mmap, os, struct, subprocess, sys, threading, time

# name: (command to switch on, command to switch off or None, seconds to film)
EFFECTS = {
    "rain": ((2, 2, 0), (2, 1, 0), 6), "snow": ((2, 4, 0), (2, 1, 0), 7), "peach": ((2, 6, 0), (2, 1, 0), 7),
    "cloudy": ((2, 3, 0), (2, 1, 0), 5), "thunder": ((1, 0x840, 1), (1, 0x840, 0), 12),
    "evening": ((13, 17, 0), None, 4), "dusk": ((13, 19, 0), None, 4), "night": ((13, 22, 0), (13, 9, 0), 4),
    "darkness": ((1, 0x83F, 1), (1, 0x83F, 0), 4), "bosstree": ((1, 0x842, 1), (1, 0x842, 0), 4),
    "hide": ((5, 1, 0), (5, 0, 0), 4), "pass": ((6, 1, 0), (6, 0, 0), 5),
    "forest": ((11, 1, 0), (11, 0, 0), 5),  # leaves a trail, so it only shows while walking
    "horror1": ((3, 1, 0), (3, 0, 0), 5), "horror3": ((3, 3, 0), (3, 0, 0), 5), "horror6": ((3, 6, 0), (3, 0, 0), 5),
    "horrorB": ((4, 3, 0), (4, 0, 0), 5), "losthouse": ((8, 0, 0), None, 5), "dream": ((9, 0, 0), None, 5),
    "damage": ((10, 2, 0), None, 3),
}
# Artwork from story scenes, as (12 = centre or 14 = corner, animation, which of its sequences). These are
# finished 16:9 pictures, so they are meant to stop short; look at the saved picture for anything else.
for name, op, number, part in (("main_visual", 12, 0x670, 1), ("demon_window", 12, 0x671, 2), ("clock_tower_bell", 12, 0x672, 1),
                               ("rules_notice", 12, 0x673, 2), ("sacrifices_list", 12, 0x674, 2), ("scary_graffiti", 12, 0x675, 2),
                               ("body_change1", 14, 0x59F, 1), ("body_change2", 14, 0x59F, 2), ("body_change3", 14, 0x59F, 3)):
    EFFECTS[name] = ((op, number, part), (12, 0, 0), 3)
W, H, FFMPEG = 512, 144, os.environ.get("FFMPEG", "ffmpeg")
link = mmap.mmap(-1, 4096, tagname="ViSSweep")


def send(command):
    sent = struct.unpack_from("<i", link, 0)[0] + 1
    struct.pack_into("<iii", link, 8, *command)
    struct.pack_into("<i", link, 0, sent)
    end = time.time() + 3
    while struct.unpack_from("<i", link, 4)[0] != sent:
        if time.time() > end:
            sys.exit("the game did not answer: is ViSSweep.asi installed and a save loaded?")
        time.sleep(0.02)


def film(seconds, then=None):
    """Small colour frames of the game window. Calls then() once filming has begun, so nothing is missed."""
    grab = "gfxcapture=window_exe=village.exe:capture_cursor=0:max_framerate=30,hwdownload,format=bgra"
    ffmpeg = subprocess.Popen([FFMPEG, "-loglevel", "error", "-f", "lavfi", "-i", f"{grab},scale={W}:{H}:flags=area,format=rgb24",
                               "-t", str(seconds), "-fps_mode", "passthrough", "-f", "rawvideo", "-"], stdout=subprocess.PIPE)
    size = W * H * 3
    raw = ffmpeg.stdout.read(size)
    if then:
        threading.Thread(target=then).start()
    raw += ffmpeg.stdout.read()
    return [raw[i:i + size] for i in range(0, len(raw) - size + 1, size)]


def save(frame, path):
    subprocess.run([FFMPEG, "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-i", "-",
                    "-update", "1", path], input=frame)


def columns(frame):
    """Average brightness of 64 strips, skipping the rows with the HUD and item bar."""
    out = [0.0] * 64
    rows = range(40, 124, 4)
    for y in rows:
        for c in range(64):
            start = (y * W + c * 8) * 3 + y // 4 % 3  # red, green and blue in turn
            out[c] += sum(frame[start:start + 24:6]) / 4
    return [v / len(rows) for v in out]


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name in sys.argv[2:] or EFFECTS:
        on, off, seconds = EFFECTS[name]
        before = [columns(f) for f in film(1)[-15:]]
        base = [sum(c) / len(c) for c in zip(*before)]
        noise = max(max(abs(f[c] - base[c]) for c in range(64)) for f in before)
        shots = film(seconds, lambda: send(on))[::2]
        frames = [columns(f) for f in shots]
        strongest = max(range(len(frames)), key=lambda n: sum(abs(a - b) for a, b in zip(frames[n], base)))
        save(shots[strongest], os.path.join(out, name + ".jpg"))
        # biggest change per strip at any moment, so that short flashes count too
        change = [max((f[c] - base[c] for f in frames), key=abs) for c in range(64)]
        print(f"{name:16} noise {noise:4.1f} | " + " ".join(f"{sum(change[i:i + 4]) / 4:4.0f}" for i in range(0, 64, 4)), flush=True)
        if off:
            send(off)
            time.sleep(1.5)


main()
