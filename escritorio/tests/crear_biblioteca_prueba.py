"""Creates a small test library: a WAV folder named by notes and velocity, and an SFZ."""
import math, os, shutil, struct, sys, wave

root = sys.argv[1]
sf2 = sys.argv[2]
shutil.rmtree(root, ignore_errors=True)
rhodes = os.path.join(root, "Mis sampleos", "Rhodes de prueba")
pad = os.path.join(root, "Librerias gratuitas", "Pad Shimmer")
os.makedirs(rhodes)
os.makedirs(os.path.join(pad, "samples"))
os.makedirs(os.path.join(root, "Bancos"))
shutil.copy(sf2, os.path.join(root, "Bancos", "Mi banco SF2.sf2"))

def tone(path, midi, seconds, amp):
    rate = 44100
    f = 440.0 * 2 ** ((midi - 69) / 12)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        frames = bytearray()
        for i in range(int(rate * seconds)):
            env = math.exp(-i / rate * 2.5)
            v = amp * env * (math.sin(2 * math.pi * f * i / rate) + 0.3 * math.sin(4 * math.pi * f * i / rate))
            frames += struct.pack("<h", int(max(-1, min(1, v)) * 32000))
        w.writeframes(bytes(frames))

for name, midi in (("C3", 48), ("E3", 52), ("G3", 55), ("C4", 60), ("E4", 64), ("G4", 67), ("C5", 72)):
    for vel, amp in (("v1", 0.3), ("v2", 0.7)):
        tone(os.path.join(rhodes, f"Rhodes_{name}_{vel}.wav"), midi, 1.0, amp)

for name, midi in (("c2", 36), ("c3", 48), ("c4", 60), ("c5", 72)):
    tone(os.path.join(pad, "samples", f"shimmer_{name}.wav"), midi, 2.0, 0.5)
with open(os.path.join(pad, "Pad Shimmer.sfz"), "w") as f:
    f.write("// Test SFZ\n<control> default_path=samples/\n<global> ampeg_attack=0.2 ampeg_release=1.5\n")
    f.write("<group> loop_mode=no_loop\n")
    for name, lo, hi, root_key in (("c2", 0, 41, 36), ("c3", 42, 53, 48), ("c4", 54, 65, 60), ("c5", 66, 127, 72)):
        f.write(f"<region> sample=shimmer_{name}.wav lokey={lo} hikey={hi} pitch_keycenter={root_key}\n")
print("ok")
