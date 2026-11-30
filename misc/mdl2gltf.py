import bpy
import os
import json
import re

# ================= CONFIGURATION =================
# Parent folder containing both 'models' and 'materials' folders
ROOT_GAME_DIR = r"D:\\jin\\HL2_Extracted"

# Where the exported gltf/bin files will be saved
OUTPUT_ROOT_DIR = r"D:\\jin\\HL2_glTF_Output"

# Folder names inside ROOT_GAME_DIR
MODELS_SUBDIR = "models"
MATERIALS_SUBDIR = "materials"
# =================================================

INPUT_MODELS_DIR = os.path.join(ROOT_GAME_DIR, MODELS_SUBDIR)
INPUT_MATERIALS_DIR = os.path.join(ROOT_GAME_DIR, MATERIALS_SUBDIR)
OUTPUT_MODELS_DIR = os.path.join(OUTPUT_ROOT_DIR, MODELS_SUBDIR)


def parse_qc_materials(qc_path):
    """Extracts $cdmaterials paths and modelname from a Crowbar .qc file."""
    cd_materials = []
    with open(qc_path, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            line = line.strip()
            if line.lower().startswith("$cdmaterials"):
                # Extract all quoted strings on the $cdmaterials line
                matches = re.findall(r'"([^"]*)"', line)
                for m in matches:
                    # Normalize slashes and strip leading/trailing slashes
                    clean_path = m.replace("\\", "/").strip("/")
                    cd_materials.append(clean_path)
    return cd_materials


def parse_vmt_basetexture(vmt_path):
    """Reads a .vmt file to find the actual $basetexture path."""
    if not os.path.exists(vmt_path):
        return None
    with open(vmt_path, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            # Match "$basetexture" "path/to/tex" (case-insensitive)
            match = re.search(r'["\']?\$basetexture["\']?\s+["\']?([^"\'\s\}]+)["\']?', line, re.IGNORECASE)
            if match:
                return match.group(1).replace("\\", "/").strip("/")
    return None


def resolve_texture_relpath(mat_name, cd_materials, gltf_dir):
    """Finds the matching PNG in the sibling materials folder and returns a relative URI."""
    # Strip Blender duplicate suffixes like .001
    clean_mat_name = re.sub(r'\.\d{3}$', '', mat_name)

    for cd in cd_materials:
        # 1. Check if a .vmt exists to resolve redirected $basetexture names
        vmt_candidate = os.path.join(INPUT_MATERIALS_DIR, cd, f"{clean_mat_name}.vmt")
        basetex = parse_vmt_basetexture(vmt_candidate)

        if basetex:
            png_candidate = os.path.join(INPUT_MATERIALS_DIR, f"{basetex}.png")
        else:
            # 2. Fallback: assume PNG shares the exact material name inside $cdmaterials
            png_candidate = os.path.join(INPUT_MATERIALS_DIR, cd, f"{clean_mat_name}.png")

        if os.path.exists(png_candidate):
            # Calculate path from output gltf folder to the sibling materials folder
            # Assumes OUTPUT_ROOT_DIR mirrors ROOT_GAME_DIR structure
            target_png_in_output_structure = os.path.join(
                OUTPUT_ROOT_DIR,
                os.path.relpath(png_candidate, ROOT_GAME_DIR)
            )
            rel_uri = os.path.relpath(target_png_in_output_structure, gltf_dir)
            return rel_uri.replace("\\", "/")

    return None


def patch_gltf_materials(gltf_path, cd_materials):
    """Injects external PNG image references into the exported .gltf JSON."""
    with open(gltf_path, "r", encoding="utf-8") as f:
        gltf = json.load(f)

    materials = gltf.get("materials", [])
    if not materials:
        return

    gltf_dir = os.path.dirname(gltf_path)
    images = gltf.setdefault("images", [])
    textures = gltf.setdefault("textures", [])
    modified = False

    for mat in materials:
        mat_name = mat.get("name", "")
        rel_uri = resolve_texture_relpath(mat_name, cd_materials, gltf_dir)

        if rel_uri:
            img_idx = len(images)
            images.append({"uri": rel_uri})

            tex_idx = len(textures)
            textures.append({"source": img_idx})

            pbr = mat.setdefault("pbrMetallicRoughness", {})
            pbr["baseColorTexture"] = {"index": tex_idx}
            # Source Engine models do not use metallic PBR by default
            pbr["metallicFactor"] = 0.0
            modified = True

    if modified:
        with open(gltf_path, "w", encoding="utf-8") as f:
            json.dump(gltf, f, indent=2)


def batch_convert():
    for root, _, files in os.walk(INPUT_MODELS_DIR):
        for file in files:
            if not file.lower().endswith(".qc"):
                continue

            qc_path = os.path.join(root, file)
            model_name = os.path.splitext(file)[0]

            # Mirror relative directory path
            rel_dir = os.path.relpath(root, INPUT_MODELS_DIR)
            out_dir = os.path.join(OUTPUT_MODELS_DIR, rel_dir)
            os.makedirs(out_dir, exist_ok=True)

            out_gltf_path = os.path.join(out_dir, f"{model_name}.gltf")

            # Clear scene objects without wiping enabled user addons
            bpy.ops.wm.read_homefile(use_empty=True)

            try:
                # Import QC using Blender Source Tools
                bpy.ops.import_scene.smd(filepath=qc_path)
            except Exception as e:
                print(f"[ERROR] Failed to import {qc_path}: {e}")
                continue

            # Remove physics collision meshes generated by Crowbar (*_physics)
            for obj in list(bpy.data.objects):
                if "physics" in obj.name.lower() or "physbox" in obj.name.lower():
                    bpy.data.objects.remove(obj, do_unlink=True)

            # Export to separated glTF (.gltf + .bin)
            bpy.ops.export_scene.gltf(
                filepath=out_gltf_path,
                export_format='GLTF_SEPARATE',
                export_materials='EXPORT'
            )

            # Post-process the JSON to link sibling PNG textures
            cd_materials = parse_qc_materials(qc_path)
            if os.path.exists(out_gltf_path):
                patch_gltf_materials(out_gltf_path, cd_materials)
                print(f"[OK] Converted: {out_gltf_path}")


if __name__ == "__main__":
    batch_convert()
