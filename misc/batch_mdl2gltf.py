import bpy
import os
import json
import re

# ================= CONFIGURATION =================
INPUT_DIR = r"D:\jin\hl2\crowbar_models"
OUTPUT_DIR = r"D:\jin\hl2\gltf_models"
MATERIALS_DIR = r"D:\jin\hl2\materials"
# Update this path after running the updated crowbar.py (which isolates models into subfolders)
FALLBACK_HANDS_SMD = r"D:\jin\hl2\crowbar_models\weapons\v_hands\v_hands_reference.smd"
# =================================================

TEX_BY_RELPATH = {}   # "models/weapons/v_hand/v_hand_sheet" -> "materials/models/weapons/v_hand/v_hand_sheet.png"
TEX_BY_NAME = {}      # "v_hand_sheet.png" -> ["materials/models/weapons/v_hand/v_hand_sheet.png", ...]
VMT_BASE_TEX = {}     # "v_hands" -> ["models/weapons/v_hand/v_hand_sheet", ...]
VMT_BUMP_TEX = {}     # "v_pistol_sheet" -> ["models/weapons/v_pistol/v_pistol_normal", ...]


def parse_vmt_param(text, param_name):
    # Matches "$basetexture" "models/foo/bar" or $basetexture models/foo/bar (case-insensitive)
    pattern = re.compile(
        rf'["\']?{re.escape(param_name)}["\']?\s+["\']?([^"\'\r\n\s}}]+)["\']?',
        re.IGNORECASE
    )
    m = pattern.search(text)
    if not m:
        return None
    val = m.group(1).replace('\\', '/').strip('/')
    # Strip optional .vtf extension if present
    if val.lower().endswith('.vtf'):
        val = val[:-4]
    return val.lower()


def build_material_and_texture_index():
    print("[SCAN] Indexing PNG textures and VMT material definitions...")
    base_dir = os.path.dirname(MATERIALS_DIR)

    # 1. Index all converted PNG files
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

    # 2. Parse all .vmt files for $basetexture and $bumpmap redirections
    vmt_count = 0
    for root, _, files in os.walk(MATERIALS_DIR):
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
                except Exception as e:
                    print(f"  [WARN] Failed to parse VMT {f}: {e}")

    print(f"[SCAN] Indexed {len(TEX_BY_RELPATH)} PNGs and {vmt_count} VMTs.")


def resolve_texture_uri(mat_name, model_rel_dir, is_bump=False):
    norm_model_dir = model_rel_dir.replace('\\', '/').lower()
    vmt_map = VMT_BUMP_TEX if is_bump else VMT_BASE_TEX

    # Step 1: Check VMT redirections first (most accurate for HL2)
    if mat_name in vmt_map:
        vmt_targets = vmt_map[mat_name]
        # Prefer target matching model folder if multiple VMTs share a name
        ordered = sorted(
            vmt_targets,
            key=lambda p: 0 if (norm_model_dir and norm_model_dir in p) else 1
        )
        for target in ordered:
            if target in TEX_BY_RELPATH:
                return TEX_BY_RELPATH[target]

    if is_bump:
        return None

    # Step 2: Direct PNG filename fallback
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
    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = mesh_obj

    # 1. Apply negative/non-uniform object scale so viewmodels don't invert winding
    if any(s /<model_name>/, step up one level for output dir
            rel_path = os.path.relpath(root, INPUT_DIR)
            parent_rel = os.path.dirname(rel_path)
            out_dir = os.path.join(OUTPUT_DIR, parent_rel)
            os.makedirs(out_dir, exist_ok=True)

            model_name = os.path.splitext(qc_file)[0]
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

            patch_gltf_uri(out_gltf, parent_rel)


if __name__ == "__main__":
    batch_convert()
    print("[DONE] Batch conversion finished.")
