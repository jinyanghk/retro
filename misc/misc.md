

https://github.com/UltraTechX/Crowbar-Command-Line/releases/download/0.68-v1/CrowbarCommandLineDecomp.exe

```bat
cd misc
python3 crowbar.py
```

```bat
D:\jin\blender-4.2.23-windows-x64\blender.exe -b --python batch_mdl2gltf.py
```

use dry run to verify paths to be updated

```sh
python fix_gltf_uris.py #DRY_RUN = True
```

then do it for real

```sh
python fix_gltf_uris.py #DRY_RUN = False
```

verify assimp loading

```sh
g++ -std=c++17 verify_gltf.cpp -o verify_gltf -lassimp

$ ./verify_gltf models/zombie/classic.gltf
Loaded:    models/zombie/classic.gltf
Base Dir:  /workspaces/retro/build/models/zombie
Meshes:    12
Materials: 3

Material [0]: allinonebacup2
  [OK]      [BASE_COLOR] ../../materials/models/headcrab_classic/allinonebacup2.png
            -> /workspaces/retro/build/materials/models/headcrab_classic/allinonebacup2.png
  [OK]      [DIFFUSE] ../../materials/models/headcrab_classic/allinonebacup2.png
            -> /workspaces/retro/build/materials/models/headcrab_classic/allinonebacup2.png
Material [1]: Zombie_Classic_sheet
  [OK]      [BASE_COLOR] ../../materials/models/zombie_classic/zombie_classic_sheet.png
            -> /workspaces/retro/build/materials/models/zombie_classic/zombie_classic_sheet.png
  [OK]      [DIFFUSE] ../../materials/models/zombie_classic/zombie_classic_sheet.png
            -> /workspaces/retro/build/materials/models/zombie_classic/zombie_classic_sheet.png
Material [2]: 

Summary: 4/4 external textures resolved successfully.
```