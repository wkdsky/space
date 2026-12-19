"""python Tools/Art/build_mars_robots_acceptance_html.py [--test] [--modules PATH]
Requires Node.js, three@0.180.0 and esbuild@0.28.2. The optional browser
check uses playwright-core, three-mesh-bvh and local Chrome/Edge. The output is standalone.
"""
import argparse
import base64
import hashlib
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(__file__).resolve().parent / "mars_acceptance"
GLB = ROOT / "SourceArt/MarsSystem/Mars/Tripo/Tripo_2K/Mars_Robots_Rigged"
ART = ROOT / "Docs/migong/Mars_Robots_Tripo_Kit/04_动作与战斗行为概念图_Action_Concepts"
OUT = ROOT / "Saved/MarsTripo/Mars_Robots_Acceptance.html"
TIERS = ["Light_Cyan", "Medium_Amber", "Heavy_Crimson"]


def profile():
    """Extract native defaults and fail on an unrecognised profile layout."""
    src = ROOT / "Source/space/Components"
    h = (src / "JTSMarsRobotTypes.h").read_text("utf-8-sig")
    cpp = (src / "JTSMarsRobotTypes.cpp").read_text("utf-8-sig")
    defaults = {}
    for k, value in re.findall(r"\b(?:float|FVector2D|FVector)\s+(\w+)\s*=\s*([^;\n]+);", h):
        v = re.sub(r"FVector2D|FVector|[(){}f]", "", value)
        if re.fullmatch(r"[0-9.,\s-]+", v):
            defaults[k] = list(map(float, v.split(","))) if "," in v else float(v)
    fields = "MaxStep MaxSlope TreadDepth Leash RetreatStart RetreatEnd PokeRange SweepRange ComboRange StowRange SweepDegrees KickRange SlamRange ShockRadius HammerFlipTime HammerPause HammerChaseTime DrawHammerRange StowHammerRange HammerSwingMin HammerSwingRange HammerDegrees StrafeSpeed SettleTime SettleThreshold HammerStroke HammerDrop DrillBelowPivot".split()
    values = {k: defaults[k] for k in fields}
    values["gaits"] = []
    for tier in ("Light", "Medium", "Heavy"):
        g = {k: defaults[k] for k in "StrideCm Cadence Speed Lift SlideCm PitchLimit StairClearance Range ShotInterval LaserDPS HitExtent".split()}
        for key, raw in re.findall(rf"\b{tier}\.(\w+)\s*=\s*([^;]+);", cpp):
            if key in g:
                raw = re.sub(r"[{}f]|FVector|\(|\)", "", raw)
                g[key] = list(map(float, raw.split(","))) if "," in raw else float(raw)
        scale = re.search(rf"{tier}\.RigTransform.SetScale3D\(FVector\(([\d.]+)\)", cpp)
        g["scale"] = float(scale[1]) if scale else 1
        values["gaits"].append(g)
    values["moves"] = {}
    for name in ("Poke", "Sweep", "Slam", "Kick", "HammerSwing"):
        args = re.search(rf"{name}\s*=\s*FJTSRobotStrike\(([^)]+)\)", cpp)[1]
        wind, active, recovery, _, distance = map(float, args.replace("f", "").split(","))
        values["moves"][name] = [wind, active, recovery, distance]
    return values


def modules(folder, test):
    choices = [folder] if folder else [ROOT/"node_modules", SRC/"node_modules",
                                       ROOT/"Saved/B3Tripo/work/node_modules",
                                       OUT.parent/"acceptance_build/node_modules"]
    packages = ["three", "esbuild"] + (["playwright-core", "three-mesh-bvh"] if test else [])
    for d in choices:
        if all((d / p / "package.json").is_file() for p in packages):
            return d.resolve()
    raise SystemExit("Supply --modules <node_modules> or install with npm install --prefix "
                     "Saved/MarsTripo/acceptance_build three@0.180.0 esbuild@0.28.2 playwright-core@1.66.0 three-mesh-bvh@0.9.2")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--modules", type=Path)
    parser.add_argument("--test", action="store_true")
    args = parser.parse_args()
    deps = modules(args.modules, args.test)
    node = shutil.which("node")
    if not node:
        raise SystemExit("Node.js is required at build time")
    env = dict(os.environ, NODE_PATH=str(deps))
    js = subprocess.check_output([node, "-e", """
        const result = require('esbuild').buildSync({
            entryPoints:['app.js'],bundle:true,format:'iife',minify:true,write:false,
            target:'es2021',legalComments:'none',nodePaths:[process.env.NODE_PATH]
        });
        process.stdout.write(result.outputFiles[0].contents);
    """], cwd=SRC, env=env).decode("utf8")
    license_text = (deps / "three/LICENSE").read_text("utf8")
    manifest = json.loads((GLB / "rig_manifest.json").read_text("utf-8-sig"))
    assert manifest["units"] == "mm"
    data = {"manifest": manifest, "profile": profile(), "tiers": TIERS, "refs": []}
    buffers = []
    for ix, key in enumerate(TIERS, 1):
        asset = GLB/f"Mars_Robot_{key}_2K.glb"
        binary = asset.read_bytes()
        if hashlib.sha256(binary).hexdigest() != manifest["models"][key]["files"][asset.name]:
            raise ValueError(f"Rig manifest mismatch: {asset.name}")
        buffers.append(base64.b64encode(binary).decode("ascii"))
        concept, = ART.glob(f"{ix:02d}_*.jpg")
        data["refs"].append("data:image/jpeg;base64," + base64.b64encode(concept.read_bytes()).decode("ascii"))
    html = (SRC/"view.html").read_text("utf-8-sig")
    head, tail = html.split("<!--BUNDLE-->")
    OUT.parent.mkdir(exist_ok=True, parents=True)
    temp = OUT.with_suffix(".html.tmp")
    with temp.open("w", encoding="utf8", newline="\n") as f:
        f.write(head)
        # Inert data blocks avoid compiling huge string literals into JS.
        for i, glb in enumerate(buffers):
            f.write(f'<script type="application/octet-stream" id="binary{i}">{glb}</script>\n')
        f.write('<script type="application/json" id="config">')
        f.write(json.dumps(data, separators=(",", ":")).replace("<", r"\u003c"))
        f.write("</script>\n<script>/*\n"+license_text+"*/\n"+js+"\n</script>"+tail)
    temp.replace(OUT)
    print(f"{OUT} ({OUT.stat().st_size:,} bytes)", flush=True)
    if args.test:
        subprocess.run([node, str(SRC / "verify.cjs"), str(OUT)], env=env, check=True)


if __name__ == "__main__":
    main()
