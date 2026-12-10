"""Contrôle du chemin CLI sur deux fréquences d'échantillonnage et un WAV tronqué."""
import json
import math
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

exe = sys.argv[1]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    inputs = root / "sources"
    inputs.mkdir()
    for rate in (48000, 384000):
        with wave.open(str(inputs / f"ton_{rate}.WAV"), "wb") as file:
            file.setparams((1, 2, rate, 0, "NONE", "not compressed"))
            file.writeframes(b"".join(struct.pack("<h", round(16000*math.sin(2*math.pi*8000*i/rate)))
                                      for i in range(rate//4)))
    cmd = [exe, "--input", str(inputs), "--batch", "--start", "0.05",
           "--duration", "0.1", "--out", str(root / "sim")]
    subprocess.run(cmd, check=True)
    results = list((root / "sim").iterdir())
    assert len(results) == 2
    for result in results:
        params = json.loads((result / "parametres.json").read_text())
        rate = params["frequence_hz"]
        assert params["saturations_export"] == 0
        assert -90 < params["rapport_rms_db_hors_gain"] < -70
        assert (result / "comparaison.png").read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"
        for side in ("eau", "air"):
            assert (result / side / "spectrogram.png").exists()
            with wave.open(str(result / f"{side}.wav")) as file:
                assert file.getnframes() == rate//10 and file.getframerate() == rate
                assert any(file.readframes(rate//10))
        for csv in ("transfert.csv", "impulsion.csv"):
            assert (result / csv).stat().st_size > 10000
    params["couches"][0]["mm"] = 20
    invalid = root / "invalid.json"
    invalid.write_text(json.dumps(params))
    assert subprocess.run(cmd + ["--tank", str(invalid)]).returncode != 0
    truncated = root / "short.wav"
    truncated.write_bytes(next(inputs.iterdir()).read_bytes()[:90])
    assert subprocess.run([exe, "--input", str(truncated), "--out", str(root / "bad")]).returncode != 0
