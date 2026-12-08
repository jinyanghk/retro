import bpy
import os
import json
import re

# ================= CONFIGURATION =================
INPUT_DIR = r"D:\jin\hl2\crowbar_models"
OUTPUT_DIR = r"D:\jin\hl2\gltf_models"
MATERIALS_DIR = r"D:\jin\hl2\materials" # must be materail, not png_materail
VMT_DIR = r"D:\jin\hl2\vmt_materials"
FALLBACK_HANDS_SMD = r"D:\jin\hl2\crowbar_models\weapons\Hands_reference.smd"
# =================================================

TEX_BY_RELPATH = {}
TEX_BY_NAME = {}
VMT_BASE_TEX = {}
VMT_BUMP_TEX = {}

def parse_vmt_param(text, param_name):
    pattern = re.compile(
        rf'["\']?{re.escape(param_name)}["\']?\s+["\']?([^"\'\r\n\s}}]+)["\']?',
        re.IGNORECASE
    )
    m = pattern.search(text)
    if not m:
        return None
    val = m.group(1).replace('\\', '/').strip('/')
    if val.lower().endswith('.vtf'):
        val = val[:-4]
    return val.lower()

def build_material_and_texture_index():
    print("[SCAN] Indexing PNG textures and VMT material definitions...")
    base_dir = os.path.dirname(MATERIALS_DIR)

    # 1. 扫 PNG
    for root, _, files in os.walk(MATERIALS_DIR):
        for f in files:
            low = f.lower()
            if low.endswith(".png"):
                full_path = os.path.join(root, f)
                rel_from_base = os.path.relpath(full_path, base_dir).replace('\\', '/')
                rel_from_mats = os.path.relpath(full_path, MATERIALS_DIR).replace('\\', '/')
                no_ext = os.path.splitext(rel_from_mats)[0].lower()

                TEX_BY_RELPATH[no_ext] = rel_from_base
                TEX_BY_NAME.setdefault(low, []).append(rel_from_base)

    # 2. 扫 VMT
    vmt_count = 0
    if os.path.exists(VMT_DIR):
        for root, _, files in os.walk(VMT_DIR):
            for f in files:
                low = f.lower()
                if low.endswith(".vmt"):
                    vmt_count += 1
                    vmt_stem = os.path.splitext(low)[0]
                    vmt_path = os.path.join(root, f)
                    try:
                        with open(vmt_path, 'r', encoding='utf-8', errors='ignore') as fp:
                            content = fp.read()
                        base_tex = parse_vmt_param(content, "$basetexture")
                        if base_tex:
                            VMT_BASE_TEX.setdefault(vmt_stem, []).append(base_tex)
                        bump_tex = parse_vmt_param(content, "$bumpmap")
                        if bump_tex:
                            VMT_BUMP_TEX.setdefault(vmt_stem, []).append(bump_tex)
                    except Exception:
                        pass

    print(f"[SCAN] Indexed {len(TEX_BY_RELPATH)} PNGs and {vmt_count} VMTs.")

def resolve_texture_uri(mat_name, model_rel_dir, is_bump=False):
    norm_model_dir = model_rel_dir.replace('\\', '/').lower()
    vmt_map = VMT_BUMP_TEX if is_bump else VMT_BASE_TEX

    # 1. 优先查 VMT 映射
    if mat_name in vmt_map:
        vmt_targets = vmt_map[mat_name]
        ordered = sorted(vmt_targets, key=lambda p: 0 if (norm_model_dir and norm_model_dir in p) else 1)
        for target in ordered:
            if target in TEX_BY_RELPATH:
                return TEX_BY_RELPATH[target]

    # 2. 法线贴图兜底
    if is_bump:
        for suffix in ("_normal.png", "_n.png", "_normalmap.png"):
            fname = f"{mat_name}{suffix}"
            matches = TEX_BY_NAME.get(fname)
            if matches:
                for path in matches:
                    if norm_model_dir and norm_model_dir in path.lower():
                        return path
                return matches[0]
        return None

    # 3. 基础贴图兜底
    for fname in (f"{mat_name}.png", f"{mat_name}_sheet.png"):
        matches = TEX_BY_NAME.get(fname)
        if matches:
            for path in matches:
                if norm_model_dir and norm_model_dir in path.lower():
                    return path
            return matches[0]

    return None

def patch_gltf_uri(gltf_path, model_rel_dir):
    if not os.path.exists(gltf_path):
        return

    with open(gltf_path, 'r', encoding='utf-8') as f:
        data = json.load(f)

    modified = False
    if 'materials' in data:
        new_images = []
        new_textures = []

        def add_tex(uri):
            img_idx = len(new_images)
            new_images.append({"uri": uri})
            tex_idx = len(new_textures)
            new_textures.append({"source": img_idx})
            return tex_idx

        for mat in data['materials']:
            mat_name = re.sub(r'\.\d{3}$', '', mat.get('name', '')).lower()
            base_uri = resolve_texture_uri(mat_name, model_rel_dir, is_bump=False)
            bump_uri = resolve_texture_uri(mat_name, model_rel_dir, is_bump=True)

            if base_uri:
                pbr = mat.setdefault('pbrMetallicRoughness', {})
                pbr['baseColorTexture'] = {"index": add_tex(base_uri)}
                modified = True
            else:
                print(f"  [WARN] Base texture not found for material: {mat_name}")

            if bump_uri:
                mat['normalTexture'] = {"index": add_tex(bump_uri)}
                modified = True

        if modified:
            data['images'] = new_images
            data['textures'] = new_textures

    if modified:
        with open(gltf_path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)
        print(f"  [PATCH] Patched textures in {os.path.basename(gltf_path)}")

def enable_all_collections(layer_col):
    layer_col.exclude = False
    layer_col.hide_viewport = False
    for child in layer_col.children:
        enable_all_collections(child)

def fix_mesh_geometry_and_weights(mesh_obj):
    if mesh_obj.name not in bpy.context.view_layer.objects:
        return

    bpy.ops.object.select_all(action='DESELECT')
    try:
        mesh_obj.select_set(True)
        bpy.context.view_layer.objects.active = mesh_obj
    except Exception:
        return

    try:
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.mesh.normals_make_consistent(inside=False)
        bpy.ops.object.mode_set(mode='OBJECT')
    except Exception:
        pass

    try:
        if mesh_obj.vertex_groups:
            bpy.ops.object.vertex_group_limit_total(limit=4)
            bpy.ops.object.vertex_group_normalize_all()
    except Exception:
        pass

def prepare_viewmodel_and_meshes(model_name):
    enable_all_collections(bpy.context.view_layer.layer_collection)
    for col in bpy.data.collections:
        col.hide_viewport = False
        col.hide_render = False

    armature = None
    has_hands = False

    for obj in list(bpy.data.objects):
        low = obj.name.lower()
        if "physics" in low or "physbox" in low or low == "blank" or low.endswith("_blank"):
            bpy.data.objects.remove(obj, do_unlink=True)
            continue

        obj.hide_viewport = False
        obj.hide_render = False
        obj.hide_set(False)

        if obj.type == 'ARMATURE':
            armature = obj
        if "hand" in low or "hev" in low or "arm" in low:
            has_hands = True

    # 兜底导入手部网格
    if model_name.lower().startswith("v_") and not has_hands and armature:
        if os.path.exists(FALLBACK_HANDS_SMD):
            print(f"  [INFO] Attaching fallback hands to {model_name}...")
            bpy.context.view_layer.objects.active = armature
            armature.select_set(True)
            try:
                bpy.ops.import_scene.smd(filepath=FALLBACK_HANDS_SMD, append='APPEND')
            except Exception as e:
                print(f"  [WARN] Could not attach fallback hands: {e}")
        else:
            print(f"  [WARN] Fallback hands file not found: {FALLBACK_HANDS_SMD}")

    for obj in bpy.data.objects:
        if obj.type == 'MESH' and obj.name in bpy.context.view_layer.objects:
            fix_mesh_geometry_and_weights(obj)

    bpy.context.scene.frame_set(0)

def batch_convert():
    if not os.path.exists(INPUT_DIR):
        print(f"[ERROR] Input directory not found: {INPUT_DIR}")
        return

    build_material_and_texture_index()

    for root, _, files in os.walk(INPUT_DIR):
        qc_files = [f for f in files if f.lower().endswith('.qc')]
        if not qc_files:
            continue

        for qc_file in qc_files:
            # 👈 核心过滤：跳过所有动画文件夹和动画文件
            if "_anims" in qc_file.lower() or "_anims" in root.lower():
                continue

            qc_path = os.path.join(root, qc_file)
            rel_path = os.path.relpath(root, INPUT_DIR)
            model_name = os.path.splitext(qc_file)[0]
            
            # 👈 终极正确逻辑：完全镜像 crowbar_models 的目录结构
            out_dir = os.path.join(OUTPUT_DIR, rel_path)
            
            os.makedirs(out_dir, exist_ok=True)
            out_gltf = os.path.join(out_dir, f"{model_name}.gltf")

            print(f"[CONVERT] {model_name}")

            bpy.ops.wm.read_homefile(use_empty=True)
            bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)

            try:
                bpy.ops.import_scene.smd(filepath=qc_path)
            except Exception as e:
                print(f"  [ERROR] SMD import failed for {model_name}: {e}")
                continue

            prepare_viewmodel_and_meshes(model_name)

            try:
                bpy.ops.export_scene.gltf(
                    filepath=out_gltf,
                    export_format='GLTF_SEPARATE',
                    export_materials='EXPORT',
                    export_image_format='NONE',
                    export_yup=True,
                    export_animations=True,
                    export_anim_single_armature=True
                )
            except Exception as e:
                print(f"  [ERROR] Failed to export {model_name}: {e}")
                continue

            patch_gltf_uri(out_gltf, rel_path)

if __name__ == "__main__":
    batch_convert()
    print("[DONE] Batch conversion finished.")