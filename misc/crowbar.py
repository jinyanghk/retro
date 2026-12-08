import os
import subprocess

# ================= CONFIGURATION =================
CROWBAR_EXE = r"D:\jin\tools\CrowbarCommandLineDecomp.exe"
INPUT_DIR = r"D:\jin\hl2\models"
OUTPUT_DIR = r"D:\jin\hl2\crowbar_models"
SKIP_SUFFIXES = ("_animations.mdl", "_gestures.mdl", "_postures.mdl", "_lod1.mdl", "_lod2.mdl", "_lod3.mdl")
# =================================================

def batch_decompile():
    if not os.path.exists(CROWBAR_EXE):
        print(f"[ERROR] Crowbar CLI not found at: {CROWBAR_EXE}")
        return

    count = 0
    failed = 0

    for root, _, files in os.walk(INPUT_DIR):
        for f in files:
            low = f.lower()
            if not low.endswith(".mdl") or low.endswith(SKIP_SUFFIXES):
                continue

            mdl_path = os.path.join(root, f)
            rel_path = os.path.relpath(root, INPUT_DIR)
            model_name = os.path.splitext(f)[0]

            # Isolate each model into its own subfolder so shared .smd filenames never overwrite
            out_dir = os.path.join(OUTPUT_DIR, rel_path, model_name)
            os.makedirs(out_dir, exist_ok=True)

            print(f"[DECOMPILE] {rel_path}\\{f}")
            cmd = [CROWBAR_EXE, "-p", mdl_path, "-o", out_dir]

            try:
                res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=60)
                if res.returncode != 0:
                    print(f"  [WARN] Crowbar exit {res.returncode} on {f}: {res.stderr.strip()}")
                    failed += 1
                else:
                    count += 1
            except subprocess.TimeoutExpired:
                print(f"  [ERROR] Timed out decompiling {f}")
                failed += 1

    print(f"[DONE] Decompiled {count} models ({failed} failed).")

if __name__ == "__main__":
    batch_decompile()
