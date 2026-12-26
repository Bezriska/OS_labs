from pathlib import Path
import subprocess
import sys
import tempfile

results = Path("results")
results.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=results) as directory:
    raw = Path(directory) / "raw.csv"
    with raw.open("wb") as stream:
        subprocess.run([sys.argv[1]], stdout=stream, check=True)
    subprocess.run([sys.executable, "scripts/summary.py", raw], check=True)
    for artifact in raw.parent.iterdir():
        artifact.replace(results / artifact.name)
        print(results / artifact.name)
