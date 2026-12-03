import os
import subprocess

# ================= 配置 =================
CROWBAR_EXE = r"D:\jin\CrowbarCommandLineDecomp.exe"  # 改成你的 exe 路径
INPUT_DIR   = r"D:\jin\hl2\models"          # 源 .mdl 根目录
OUTPUT_DIR  = r"D:\jin\hl2\crowbar_models"  # 新的输出根目录（建议清空或新建）
# ========================================

for root, dirs, files in os.walk(INPUT_DIR):
    for f in files:
        if not f.lower().endswith(".mdl"):
            continue

        mdl_path = os.path.join(root, f)
        # 计算相对路径，保持目录结构
        rel_dir = os.path.relpath(root, INPUT_DIR)
        out_dir = os.path.join(OUTPUT_DIR, rel_dir)

        # 调用命令行工具
        cmd = [CROWBAR_EXE, "-p", mdl_path, "-o", out_dir]
        print(f"[DECOMP] {mdl_path} -> {out_dir}")

        try:
            result = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
            if result.returncode != 0:
                print(f"  [WARN] 返回码 {result.returncode}: {result.stderr[:200]}")
        except Exception as e:
            print(f"  [ERROR] {e}")