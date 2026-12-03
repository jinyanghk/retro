import bpy
import os
import json
import re

# ================= CONFIGURATION =================
INPUT_DIR = r"D:\jin\hl2\crowbar_models"
OUTPUT_DIR = r"D:\jin\hl2\gltf_models"
# 这个是你原本的贴图根目录，用于引擎查找，我们只拼路径，不碰文件
MATERIALS_ROOT = "materials/models"
# =================================================

def patch_gltf_uri(gltf_path, model_name):
    """读取 gltf，把 images 里的 uri 改成相对 materials 的路径"""
    if not os.path.exists(gltf_path):
        return
        
    with open(gltf_path, 'r', encoding='utf-8') as f:
        data = json.load(f)
        
    modified = False
    if 'materials' in data:
        for mat in data['materials']:
            mat_name = mat.get('name', '')
            # 清理 Blender 可能加的后缀 .001
            clean_name = re.sub(r'\.\d{3}$', '', mat_name)
            
            # 构造你要的引擎路径，比如 materials/models/props_c17/awning001a.png
            # 由于不知道具体子目录，这里按模型名或材质名拼一个，你后期在引擎里可以做映射
            expected_uri = f"{MATERIALS_ROOT}/{model_name}/{clean_name}.png"
            
            # 检查这个材质有没有 PBR
            pbr = mat.setdefault('pbrMetallicRoughness', {})
            
            # 如果原本有 baseColorTexture，我们改它的 image index
            if 'baseColorTexture' in pbr:
                tex_idx = pbr['baseColorTexture'].get('index', 0)
                if 'textures' in data and tex_idx < len(data['textures']):
                    img_idx = data['textures'][tex_idx].get('source', 0)
                    if 'images' in data and img_idx < len(data['images']):
                        data['images'][img_idx]['uri'] = expected_uri
                        modified = True
            else:
                # 如果没有，我们需要新建 texture 和 image 记录
                if 'textures' not in data: data['textures'] = []
                if 'images' not in data: data['images'] = []
                
                img_idx = len(data['images'])
                data['images'].append({"uri": expected_uri})
                tex_idx = len(data['textures'])
                data['textures'].append({"source": img_idx})
                pbr['baseColorTexture'] = {"index": tex_idx}
                modified = True
                
    if modified:
        with open(gltf_path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)
        print(f"  [PATCH] Fixed texture URIs in {os.path.basename(gltf_path)}")

def batch_convert():
    if not os.path.exists(INPUT_DIR):
        print(f"[ERROR] Input directory not found: {INPUT_DIR}")
        return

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
            
            print(f"[CONVERT] {qc_path} -> {out_gltf}")
            
            bpy.ops.wm.read_homefile(use_empty=True)
            
            try:
                bpy.ops.import_scene.smd(filepath=qc_path)
            except Exception:
                pass 
                
            # 删物理网格
            for obj in list(bpy.data.objects):
                if "physics" in obj.name.lower() or "physbox" in obj.name.lower():
                    bpy.data.objects.remove(obj, do_unlink=True)
                    
            # 导出
            try:
                bpy.ops.export_scene.gltf(
                    filepath=out_gltf,
                    export_format='GLTF_SEPARATE',
                    export_materials='EXPORT',
                    export_image_format='NONE', # 重要：不导出任何图片文件
                    export_yup=True,
                    export_animations=True,
                    export_anim_single_armature=True
                )
                print(f"  [OK] Exported {model_name}.gltf")
            except Exception as e:
                print(f"  [ERROR] Failed to export {model_name}: {e}")
                continue
                
            # 导出后，修改 gltf 的 uri，指向 materials 目录
            patch_gltf_uri(out_gltf, model_name)

if __name__ == "__main__":
    batch_convert()
    print("[DONE] Batch conversion finished.")