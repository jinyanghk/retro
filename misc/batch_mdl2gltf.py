import bpy
import os
import json
import re
import sys

# ================= CONFIGURATION =================
# 1. 你的 Crowbar 反编译输出目录（里面全是 .qc 和 .smd）
INPUT_DIR = r"D:\\jin\\hl2\\crowbar_models"

# 2. 导出目标目录（会保持原有的文件夹层级结构）
OUTPUT_DIR = r"D:\\jin\\hl2\\gltf_models"

# 3. 贴图所在的材质根目录（用于自动修正 gltf 里的贴图路径）
MATERIALS_DIR = r"D:\\jin\\hl2\\materials"
# =================================================

def clean_material_name(name):
    """清除 Blender 自动添加的后缀，比如 Material.001"""
    return re.sub(r'\.\d{3}$', '', name)

def patch_gltf_texture_paths(gltf_path):
    """读取刚导出的 .gltf，强行把贴图 URI 改成引擎的相对路径"""
    if not os.path.exists(gltf_path):
        return
    
    with open(gltf_path, 'r', encoding='utf-8') as f:
        data = json.load(f)
    
    modified = False
    for mat in data.get('materials', []):
        mat_name = mat.get('name', '')
        clean_name = clean_material_name(mat_name)
        
        # 构造你在引擎里期望的贴图路径（你需要根据实际情况微调这里的路径）
        # 比如：materials/models/props/woodcrate001a.png
        expected_tex = f"materials/{clean_name}.png"
        
        # 我们不管它原来写了啥，直接强行覆盖
        pbr = mat.setdefault('pbrMetallicRoughness', {})
        pbr['baseColorTexture'] = pbr.get('baseColorTexture', {})
        
        # 这里稍微复杂一点，如果原本没有 images 数组，我们需要新建
        # 为了简单，我们假设 Blender 已经导出了正确的 images 和 textures
        if 'images' in data and 'textures' in data:
            img_idx = len(data['images'])
            data['images'].append({"uri": expected_tex})
            
            tex_idx = len(data['textures'])
            data['textures'].append({"source": img_idx})
            
            pbr['baseColorTexture'] = {"index": tex_idx}
            modified = True
            
    if modified:
        with open(gltf_path, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2)
        print(f"  [PATCH] Fixed texture paths in {os.path.basename(gltf_path)}")

def batch_convert():
    if not os.path.exists(INPUT_DIR):
        print(f"[ERROR] Input directory not found: {INPUT_DIR}")
        return

    # 遍历所有 .qc 文件
    for root, _, files in os.walk(INPUT_DIR):
        for file in files:
            if not file.lower().endswith('.qc'):
                continue
            
            qc_path = os.path.join(root, file)
            rel_path = os.path.relpath(root, INPUT_DIR)
            
            # 构造输出路径
            out_dir = os.path.join(OUTPUT_DIR, rel_path)
            os.makedirs(out_dir, exist_ok=True)
            
            model_name = os.path.splitext(file)[0]
            out_gltf = os.path.join(out_dir, f"{model_name}.gltf")
            
            print(f"[CONVERT] {qc_path} -> {out_gltf}")
            
            # 1. 清空 Blender 场景
            bpy.ops.wm.read_homefile(use_empty=True)
            
            # 2. 导入 QC
            try:
                bpy.ops.import_scene.smd(filepath=qc_path)
            except Exception as e:
                print(f"  [ERROR] Failed to import: {e}")
                continue
            
            # 3. 删除碰撞网格（有些源模型自带 _physics.smd，我们不需要）
            for obj in list(bpy.data.objects):
                if "physics" in obj.name.lower() or "physbox" in obj.name.lower():
                    bpy.data.objects.remove(obj, do_unlink=True)
            
            # 4. 导出 glTF
            bpy.ops.export_scene.gltf(
                filepath=out_gltf,
                export_format='GLTF_SEPARATE',
                export_materials='EXPORT',
                export_yup=True,
                export_animations=True,
                export_anim_single_armature=True
            )
            
            # 5. 强行修正 .gltf 里的贴图路径
            patch_gltf_texture_paths(out_gltf)

if __name__ == "__main__":
    batch_convert()
    print("[DONE] Batch conversion finished.")