# misc/convert_monk.py
# 单模型转换：monk.mdl + monk_animations.mdl（$includemodel）
# 用法：
#   blender -b --python convert_monk.py -- --model monk --anims g_Low_Chop,g_presenting,p_step_forward,g_High_Chop,g_Raise_Gun_Settle,g_stop,ragdoll,Idle01,walk,attack
# 不传 --anims 则导 monk_animations 下全部 smd（可能很慢，慎用）

import bpy
import os
import sys
import glob
import json
import re
import argparse

# ================= CONFIG =================
CROWBAR_EXE   = r"D:\jin\CrowbarCommandLineDecomp.exe"
MODELS_DIR    = r"D:\jin\hl2\models"
CROWBAR_OUT   = r"D:\jin\hl2\crowbar_models"
OUTPUT_DIR    = r"D:\jin\hl2\gltf_models"
MATERIALS_DIR = r"D:\jin\hl2\materials"
VMT_DIR       = r"D:\jin\hl2\vmt_materials"
# ==========================================

# 复用 batch_mdl2gltf.py 的贴图索引/patch 逻辑
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
try:
    from batch_mdl2gltf import (
        build_material_and_texture_index,
        patch_gltf_uri,
    )
except Exception as e:
    print(f"[WARN] Cannot import batch_mdl2gltf helpers: {e}")
    build_material_and_texture_index = None
    patch_gltf_uri = None


def run_crowbar(mdl_path, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    cmd = [CROWBAR_EXE, "-p", mdl_path, "-o", out_dir]
    print(f"[CROWBAR] {' '.join(cmd)}")
    import subprocess
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if res.returncode != 0:
        print(f"  [WARN] Crowbar exit {res.returncode}: {res.stderr.strip()}")
    else:
        print(f"  [OK] -> {out_dir}")


def find_qc(model_name, root_dir):
    # crowbar 输出可能是 <model_name>/<model_name>.qc 或 <model_name>/<model_name>_reference.qc
    cands = glob.glob(os.path.join(root_dir, "**", f"{model_name}.qc"), recursive=True)
    if cands:
        return cands[0]
    cands = glob.glob(os.path.join(root_dir, "**", "*.qc"), recursive=True)
    return cands[0] if cands else None


def find_anim_smds(anim_dir, wanted=None):
    """在反编译的 animations 目录里找 anims/*.smd；wanted 为名字列表（不含 .smd，大小写不敏感）"""
    smds = glob.glob(os.path.join(anim_dir, "**", "anims", "*.smd"), recursive=True)
    if not smds:
        smds = glob.glob(os.path.join(anim_dir, "**", "*.smd"), recursive=True)
    if not wanted:
        return sorted(smds)
    w = {x.lower() for x in wanted}
    out = []
    for p in smds:
        stem = os.path.splitext(os.path.basename(p))[0].lower()
        if stem in w:
            out.append(p)
    return sorted(out)


def clean_scene():
    bpy.ops.wm.read_homefile(use_empty=True)
    bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)


def remove_unwanted_objects(keep_mesh="monk_reference"):
    armature = None
    for obj in list(bpy.data.objects):
        low = obj.name.lower()
        if "smd_bone_vis" in low or "bone_vis" in low:
            bpy.data.objects.remove(obj, do_unlink=True)
            continue
        if obj.type == 'ARMATURE':
            if armature is None:
                armature = obj
            else:
                # 多套骨架，删多余的
                bpy.data.objects.remove(obj, do_unlink=True)
            continue
        if obj.type == 'MESH':
            if ("lod" in low and not low.endswith("lod0") and "reference_lod" in low) \
               or "physics" in low or "physbox" in low:
                bpy.data.objects.remove(obj, do_unlink=True)
                continue
            if "vta" in low or low.startswith("monk_01") or "blank" in low:
                bpy.data.objects.remove(obj, do_unlink=True)
                continue
    # 再删其它空物体/相机灯
    for obj in list(bpy.data.objects):
        if obj.type in {'CAMERA', 'LIGHT', 'EMPTY'} and obj.parent is None:
            # 保留骨架根
            if obj.type != 'EMPTY':
                bpy.data.objects.remove(obj, do_unlink=True)
    return armature


def fix_meshes():
    for obj in bpy.data.objects:
        if obj.type != 'MESH':
            continue
        bpy.ops.object.select_all(action='DESELECT')
        try:
            obj.select_set(True)
            bpy.context.view_layer.objects.active = obj
        except Exception:
            continue
        try:
            bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        except Exception:
            pass
        try:
            if obj.vertex_groups:
                bpy.ops.object.vertex_group_limit_total(limit=4)
                bpy.ops.object.vertex_group_normalize_all()
        except Exception:
            pass


def import_anim_smds(smd_paths, armature):
    """逐个 Append 到现有骨架；每个 smd -> 一个 Action"""
    for p in smd_paths:
        bpy.ops.object.select_all(action='DESELECT')
        try:
            armature.select_set(True)
            bpy.context.view_layer.objects.active = armature
        except Exception:
            pass
        print(f"[ANIM] import {os.path.basename(p)}")
        try:
            bpy.ops.import_scene.smd(filepath=p, append='APPEND')
        except Exception as e:
            print(f"  [WARN] import failed: {e}")


def sanity_check_actions(armature):
    """打印 Action 名和帧范围；可选：检测极端缩放"""
    acts = list(bpy.data.actions)
    print(f"[ACTIONS] total={len(acts)}")
    for a in acts[:200]:
        fr = a.frame_range
        print(f"  {a.name}  frames={fr[0]:.0f}..{fr[1]:.0f}")
    if len(acts) > 200:
        print(f"  ... ({len(acts)-200} more)")


def export_gltf(armature, out_gltf):
    # 删掉 Source Tools 的辅助对象，避免不在 View Layer 报错
    for obj in list(bpy.data.objects):
        low = obj.name.lower()
        if "smd_bone_vis" in low or "bone_vis" in low:
            bpy.data.objects.remove(obj, do_unlink=True)

    bpy.ops.object.select_all(action='DESELECT')
    if armature:
        try:
            armature.select_set(True)
            bpy.context.view_layer.objects.active = armature
        except Exception as e:
            print(f"[WARN] select armature: {e}")

    for obj in bpy.data.objects:
        if obj.type != 'MESH':
            continue
        low = obj.name.lower()
        # 只选主网格（LOD0），跳过 lod/physics/vta/辅助
        if "lod" in low and "lod0" not in low:
            continue
        if "physics" in low or "physbox" in low or "vta" in low:
            continue
        try:
            obj.select_set(True)
        except Exception as e:
            print(f"[WARN] select mesh {obj.name}: {e}")

    bpy.ops.export_scene.gltf(
        filepath=out_gltf,
        export_format='GLTF_SEPARATE',
        use_selection=True,
        export_materials='EXPORT',
        export_image_format='NONE',
        export_yup=True,
        export_animations=True,
        export_anim_single_armature=True,
        export_animation_mode='ACTIONS',
    )


def main():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1:]
    else:
        argv = []

    ap = argparse.ArgumentParser()
    ap.add_argument("--model", required=True, help="模型名，如 monk")
    ap.add_argument("--anim-model", default=None, help="动画模型名，如 monk_animations")
    ap.add_argument("--anims", default="", help="逗号分隔的 smd 名（不含 .smd）；空=全部")
    ap.add_argument("--keep-anims", action="store_true", help="保留全部动画")
    args = ap.parse_args(argv)

    model = args.model
    anim_model = args.anim_model or f"{model}_animations"
    wanted = [x.strip() for x in args.anims.split(",") if x.strip()] if args.anims else None

    # 1. 反编译主模型 + 动画模型
    main_out = os.path.join(CROWBAR_OUT, model)
    anim_out = os.path.join(CROWBAR_OUT, anim_model)

    main_mdl = os.path.join(MODELS_DIR, f"{model}.mdl")
    anim_mdl = os.path.join(MODELS_DIR, f"{anim_model}.mdl")

    if not os.path.exists(os.path.join(main_out, f"{model}.qc")):
        run_crowbar(main_mdl, main_out)
    else:
        print(f"[SKIP] crowbar main already: {main_out}")

    if not os.path.exists(anim_out) or not glob.glob(os.path.join(anim_out, "**", "anims", "*.smd"), recursive=True):
        run_crowbar(anim_mdl, anim_out)
    else:
        print(f"[SKIP] crowbar anim already: {anim_out}")

    qc = find_qc(model, main_out)
    if not qc:
        print(f"[ERROR] no qc found under {main_out}")
        return
    print(f"[QC] {qc}")

    # 2. Blender 导入主 qc（不带动画，先拿网格+骨架）
    clean_scene()
    bpy.ops.import_scene.smd(filepath=qc)

    armature = remove_unwanted_objects()
    if not armature:
        # 兜底：找任意 ARMATURE
        for o in bpy.data.objects:
            if o.type == 'ARMATURE':
                armature = o
                break
    print(f"[ARMATURE] {armature.name if armature else None}")

    fix_meshes()

    # 3. 导动画 smd
    smds = find_anim_smds(anim_out, None if args.keep_anims else wanted)
    if not smds and wanted:
        # 如果指定名没找到，回退全部提示
        print(f"[WARN] none of wanted anims found; listing available:")
        all_smds = find_anim_smds(anim_out, None)
        print("  " + ", ".join(os.path.basename(x) for x in all_smds[:50]))
    print(f"[ANIM] importing {len(smds)} smd(s)")
    import_anim_smds(smds, armature)

    sanity_check_actions(armature)

    # 4. 导出
    out_dir = os.path.join(OUTPUT_DIR, os.path.relpath(os.path.dirname(qc), CROWBAR_OUT))
    os.makedirs(out_dir, exist_ok=True)
    out_gltf = os.path.join(out_dir, f"{model}.gltf")
    export_gltf(armature, out_gltf)
    print(f"[EXPORT] {out_gltf}")

    # 5. 补贴图
    if build_material_and_texture_index and patch_gltf_uri:
        build_material_and_texture_index()
        patch_gltf_uri(out_gltf, os.path.relpath(os.path.dirname(qc), CROWBAR_OUT))
    else:
        print("[WARN] skip patch_gltf_uri (helpers unavailable)")


if __name__ == "__main__":
    main()