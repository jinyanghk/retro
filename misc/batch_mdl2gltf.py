import bpy
import os
import json
import re

# ================= CONFIGURATION =================
INPUT_DIR = r"D:\jin\hl2\crowbar_models"
OUTPUT_DIR = r"D:\jin\hl2\gltf_models"
MATERIALS_DIR = r"D:\jin\hl2\materials" # 你的真实贴图目录（包含 models/props_c17 等）
# =================================================

# 全局贴图索引：{ "alyx_sheet.png": "materials/models/alyx/alyx_sheet.png" }
TEX_INDEX = {}

def build_texture_index():
    """扫一遍 materials 目录，把文件名和相对路径建立索引"""
    print("[SCAN] Building texture index from disk...")
    for root, _, files in os.walk(MATERIALS_DIR):
        for f in files:
            if f.lower().endswith(".png"):
                # 建立小写文件名到相对路径的映射 (兼容 Windows 大小写不敏感)
                # 注意：这里要求你的游戏目录下面有一个 materials 文件夹，或者你能拼出正确路径
                rel_path = os.path.relpath(os.path.join(root, f), os.path.dirname(MATERIALS_DIR))
                rel_path = rel_path.replace('\\', '/')
                TEX_INDEX[f.lower()] = rel_path
    print(f"[SCAN] Found {len(TEX_INDEX)} textures.")

def patch_gltf_uri(gltf_path):
    """读取 gltf，根据材质名去 TEX_INDEX 匹配真实贴图路径，覆盖 uri"""
    if not os.path.exists(gltf_path):
        return
        
    with open(gltf_path, 'r', encoding='utf-8') as f:
        data = json.load(f)
        
    modified = False
    gltf_dir = os.path.dirname(gltf_path)
    
    if 'materials' in data:
        for mat in data['materials']:
            mat_name = re.sub(r'\.\d{3}$', '', mat.get('name', '')).lower()
            
            # 尝试直接匹配材质名 + .png
            target_file = f"{mat_name}.png"
            
            # 如果匹配不到，尝试去掉后缀进行模糊匹配（视情况而定）
            if target_file not in TEX_INDEX:
                # 比如材质叫 citizen_sheet，但贴图叫 citizen_sheet_01.png，这里可以加替换规则
                target_file = f"{mat_name}_sheet.png" 
            
            if target_file in TEX_INDEX:
                expected_uri = TEX_INDEX[target_file]
                
                # 计算相对路径
                abs_tex_path = os.path.abspath(os.path.join(os.path.dirname(MATERIALS_DIR), expected_uri))
                rel_uri = os.path.relpath(abs_tex_path, gltf_dir).replace('\\', '/')
                
                pbr = mat.setdefault('pbrMetallicRoughness', {})
                
                if 'baseColorTexture' in pbr:
                    tex_idx = pbr['baseColorTexture'].get('index', 0)
                    if 'textures' in data and tex_idx < len(data['textures']):
                        img_idx = data['textures'][tex_idx].get('source', 0)
                        if 'images' in data and img_idx < len(data['images']):
                            data['images'][img_idx]['uri'] = rel_uri
                            modified = True
                else:
                    if 'textures' not in data: data['textures'] = []
                    if 'images' not in data: data['images'] = []
                    
                    img_idx = len(data['images'])
                    data['images'].append({"uri": rel_uri})
                    tex_idx = len(data['textures'])
                    data['textures'].append({"source": img_idx})
                    pbr['baseColorTexture'] = {"index": tex_idx}
                    modified = True
            else:
                print(f"  [WARN] Texture not found for material: {mat_name}")

    if modified:
        with open(gltf_path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)
        print(f"  [PATCH] Fixed {os.path.basename(gltf_path)}")

def batch_convert():
    if not os.path.exists(INPUT_DIR):
        print(f"[ERROR] Input directory not found: {INPUT_DIR}")
        return
        
    build_texture_index()

    for root, _, files in os.walk(INPUT_DIR):
        qc_files = [f for f in files if f.lower().endswith('.qc')]
        if not qc_files:
            continue
            
        for qc_file in qc_files:
            qc_path = os.path.join(root, qc_file)
            rel_path = os.path.relpath(root, INPUT_DIR)
            out_dir = os.path.join(OUTPUT_DIR, rel_path)
            os.makedirs(out_dir, exist_ok=True)
            
            model_name = os.path.splitext(qc_file)[0]
            out_gltf = os.path.join(out_dir, f"{model_name}.gltf")
            
            print(f"[CONVERT] {model_name}")
            
            bpy.ops.wm.read_homefile(use_empty=True)
            
            try:
                bpy.ops.import_scene.smd(filepath=qc_path)
            except Exception:
                pass 
                
            # 删物理网格
            for obj in list(bpy.data.objects):
                if "physics" in obj.name.lower() or "physbox" in obj.name.lower():
                    bpy.data.objects.remove(obj, do_unlink=True)
                    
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
                
            patch_gltf_uri(out_gltf)

if __name__ == "__main__":
    batch_convert()
    print("[DONE] Batch conversion finished.")