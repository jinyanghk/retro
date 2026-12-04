import json
import os
from pathlib import Path
from urllib.parse import unquote

# Set to True to preview changes without modifying files.
# Change to False when you are ready to write the updates to disk.
DRY_RUN = True

ROOT_DIR = Path(__file__).resolve().parent
MODELS_DIR = ROOT_DIR / "models"
MATERIALS_DIR = ROOT_DIR / "materials"

def build_texture_index(materials_dir: Path) -> dict[str, list[Path]]:
    """Indexes all files inside materials/ by lowercase filename for fast lookup."""
    index = {}
    if not materials_dir.exists():
        return index
    for path in materials_dir.rglob("*"):
        if path.is_file():
            index.setdefault(path.name.lower(), []).append(path)
    return index

def resolve_actual_texture(expected_path: Path, gltf_path: Path, tex_index: dict[str, list[Path]]) -> Path | None:
    """Returns the exact texture path if it exists, or searches the index by filename."""
    if expected_path.exists():
        return expected_path

    candidates = tex_index.get(expected_path.name.lower(), [])
    if not candidates:
        return None
    if len(candidates) == 1:
        return candidates[0]

    # If multiple files share the same name (e.g., mouth.png, eyeball_l.png),
    # prefer one whose path shares keywords with the .gltf's parent folders (e.g., "humans", "male", "group01")
    gltf_parts = {p.lower() for p in gltf_path.parent.parts}
    best_match = max(
        candidates,
        key=lambda p: len(gltf_parts.intersection({part.lower() for part in p.parts}))
    )
    return best_match

def fix_gltf_uris():
    gltf_files = list(MODELS_DIR.rglob("*.gltf"))
    if not gltf_files:
        print(f"No .gltf files found in {MODELS_DIR}")
        return

    print("Indexing textures in materials/...")
    tex_index = build_texture_index(MATERIALS_DIR)

    if DRY_RUN:
        print("=== DRY RUN MODE (No files will be modified) ===\n")

    updated_count = 0
    resolved_fallback_count = 0
    still_missing_count = 0

    for gltf_path in gltf_files:
        with open(gltf_path, "r", encoding="utf-8") as f:
            data = json.load(f)

        changes = []
        gltf_dir = gltf_path.parent

        for image in data.get("images", []):
            uri = image.get("uri", "")
            if not uri or uri.startswith("data:"):
                continue

            clean_uri = uri.replace("\\", "/")
            normalized_check = clean_uri.lstrip("./")

            if normalized_check.startswith("materials/"):
                decoded_subpath = unquote(normalized_check)
                expected_path = ROOT_DIR / decoded_subpath

                actual_path = resolve_actual_texture(expected_path, gltf_path, tex_index)

                if actual_path is None:
                    still_missing_count += 1
                    print(f"[Missing] Could not find '{expected_path.name}' anywhere in materials/ (referenced by {gltf_path.relative_to(ROOT_DIR)})")
                    # Still fix the relative depth even if missing on disk
                    target_path = expected_path
                else:
                    if actual_path != expected_path:
                        resolved_fallback_count += 1
                    target_path = actual_path

                rel_path = os.path.relpath(target_path, gltf_dir)
                new_uri = Path(rel_path).as_posix()

                if new_uri != uri:
                    changes.append((uri, new_uri))
                    if not DRY_RUN:
                        image["uri"] = new_uri

        if changes:
            updated_count += 1
            rel_gltf = gltf_path.relative_to(ROOT_DIR)
            prefix = "[Would Update]" if DRY_RUN else "[Updated]"
            print(f"{prefix} {rel_gltf}")
            for old_uri, new_uri in changes:
                print(f"    {old_uri}  -->  {new_uri}")

            if not DRY_RUN:
                with open(gltf_path, "w", encoding="utf-8") as f:
                    json.dump(data, f, indent=2)

    print("\n--- Summary ---")
    action = "would be updated" if DRY_RUN else "updated"
    print(f"Files {action}: {updated_count} / {len(gltf_files)}")
    print(f"Relocated textures auto-matched: {resolved_fallback_count}")
    if still_missing_count:
        print(f"Textures not found anywhere in materials/: {still_missing_count}")
    if DRY_RUN and updated_count > 0:
        print("\nTip: Set DRY_RUN = False at the top of the script to apply these changes.")

if __name__ == "__main__":
    fix_gltf_uris()
