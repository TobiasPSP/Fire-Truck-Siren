"""Render current firmware DSP on the host and publish browser-playable WAVs."""
import subprocess
import tempfile
import wave
from pathlib import Path
import sys

def render_demo(output):
    output = Path(output)
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        for source, name, args in (
            ("priority_render.cpp", "demo-v55.wav", ["all"]),
            ("coast_demo.cpp", "coast-v55.wav", []),
        ):
            executable = tmp / "render"
            raw = tmp / "render.raw"
            subprocess.run(["g++", "-std=c++11", "-O2", "-I", str(root / "include"),
                            str(root / "tests" / source), "-o", str(executable)], check=True)
            subprocess.run([str(executable), str(raw), *args], check=True)
            data = raw.read_bytes()
            if not data or len(data) % 4:
                raise RuntimeError("Invalid stereo PCM")
            with wave.open(str(output / name), "wb") as w:
                w.setnchannels(2)
                w.setsampwidth(2)
                w.setframerate(32000)
                w.writeframes(data)
            print(f"Published {name}: {len(data)/128000:.2f} seconds")

if __name__ == "__main__":
    render_demo(sys.argv[1])
