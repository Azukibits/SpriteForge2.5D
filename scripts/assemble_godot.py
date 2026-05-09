"""
SpriteMotion — Godot 4 project assembler.

Reads SpriteMotion's manifest.json + frames/, emits a drop-in Godot 4 project:
  godot_project/
    project.godot
    character.tscn
    character_controller.gd
    frames/*.png

stdlib only.
"""

from __future__ import annotations

import argparse
import json
import math
import shutil
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


# --- manifest types -----------------------------------------------------------

@dataclass
class FrameRec:
    file: str
    row: int
    col: int


@dataclass
class AnimRec:
    row: int
    name: str
    fps: int
    loop: bool


@dataclass
class Manifest:
    sheet_path: str
    sheet_w: int
    sheet_h: int
    canvas_w: int
    canvas_h: int
    frames: list[FrameRec]
    anims: list[AnimRec]


def load_manifest(p: Path) -> Manifest:
    with p.open("r", encoding="utf-8") as f:
        j = json.load(f)
    if j.get("schema") not in {"spritemotion.manifest.v1", "spriteforge.manifest.v1"}:
        raise ValueError(f"unsupported manifest schema: {j.get('schema')!r}")
    return Manifest(
        sheet_path=j["sheet"]["path"],
        sheet_w=j["sheet"]["width"],
        sheet_h=j["sheet"]["height"],
        canvas_w=j["canvas"]["width"],
        canvas_h=j["canvas"]["height"],
        frames=[FrameRec(file=f["file"], row=f["row"], col=f["col"]) for f in j["frames"]],
        anims=[
            AnimRec(row=a["row"], name=a["name"], fps=int(a["fps"]), loop=bool(a["loop"]))
            for a in j["animations"]
        ],
    )


# --- .tscn helpers ------------------------------------------------------------

def _xform_identity(tx: float = 0.0, ty: float = 0.0, tz: float = 0.0) -> str:
    return f"Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, {tx}, {ty}, {tz})"


def _xform_pitch(angle_rad: float, tx: float, ty: float, tz: float) -> str:
    c = math.cos(angle_rad)
    s = math.sin(angle_rad)
    return (
        f"Transform3D(1, 0, 0, "
        f"0, {c}, {s}, "
        f"0, {-s}, {c}, "
        f"{tx}, {ty}, {tz})"
    )


def _frames_for_row(m: Manifest, row: int) -> list[FrameRec]:
    fr = [f for f in m.frames if f.row == row]
    fr.sort(key=lambda f: f.col)
    return fr


def _ext_id(file_relative: str) -> str:
    base = Path(file_relative).stem  # "frame_r00_c01"
    return f"tex_{base}"


# --- .tscn synthesis ----------------------------------------------------------

SCRIPT_EXT_ID = "script_main"
QUAD_SUB_ID = "QuadMesh_main"
MAT_SUB_ID = "Mat_main"
CAPS_SUB_ID = "Caps_main"
LIB_SUB_ID = "Lib_main"
FLOOR_SHAPE_SUB_ID = "FloorShape_box"


def _emit_ext_resources(m: Manifest, out: list[str]) -> None:
    out.append(f'[ext_resource type="Script" path="res://character_controller.gd" id="{SCRIPT_EXT_ID}"]')
    for fr in m.frames:
        out.append(
            f'[ext_resource type="Texture2D" path="res://{fr.file}" id="{_ext_id(fr.file)}"]'
        )


def _emit_sub_resources(m: Manifest, ppm: int, anim_subs: dict[str, str], out: list[str]) -> None:
    qw = m.canvas_w / ppm
    qh = m.canvas_h / ppm
    out.append(f'[sub_resource type="QuadMesh" id="{QUAD_SUB_ID}"]')
    out.append(f"size = Vector2({qw}, {qh})")
    out.append("")

    first_tex = _ext_id(m.frames[0].file)
    out.append(f'[sub_resource type="StandardMaterial3D" id="{MAT_SUB_ID}"]')
    # transparency modes: 0=disabled, 1=alpha, 2=alpha_scissor, 3=alpha_hash, 4=alpha_depth_pre_pass
    out.append("transparency = 2")
    out.append("alpha_scissor_threshold = 0.5")
    out.append("cull_mode = 2")          # disable culling so back-facing slices render too
    out.append("texture_filter = 0")     # NEAREST — preserve pixel art
    out.append(f'albedo_texture = ExtResource("{first_tex}")')
    out.append("")

    radius = max(0.05, (m.canvas_w / ppm) * 0.4)
    height = max(2 * radius + 0.05, m.canvas_h / ppm)
    out.append(f'[sub_resource type="CapsuleShape3D" id="{CAPS_SUB_ID}"]')
    out.append(f"radius = {radius}")
    out.append(f"height = {height}")
    out.append("")

    out.append(f'[sub_resource type="BoxShape3D" id="{FLOOR_SHAPE_SUB_ID}"]')
    out.append("size = Vector3(20, 0.1, 20)")
    out.append("")

    # Animations
    for a in m.anims:
        frames = _frames_for_row(m, a.row)
        if not frames:
            continue
        sid = f"Anim_{a.name}"
        anim_subs[a.name] = sid
        fps = max(1, a.fps)
        length = len(frames) / fps
        out.append(f'[sub_resource type="Animation" id="{sid}"]')
        out.append(f'resource_name = "{a.name}"')
        out.append(f"length = {length}")
        out.append(f"loop_mode = {1 if a.loop else 0}")
        out.append("step = 0.05")
        # ValueTrack on Slice_00:material_override:albedo_texture — material is a
        # shared SubResource so all 16 slices update through it simultaneously.
        out.append('tracks/0/type = "value"')
        out.append("tracks/0/imported = false")
        out.append("tracks/0/enabled = true")
        out.append('tracks/0/path = NodePath("Character/Slice_00:material_override:albedo_texture")')
        out.append("tracks/0/interp = 1")
        out.append("tracks/0/loop_wrap = true")
        times = ", ".join(f"{i / fps}" for i in range(len(frames)))
        transitions = ", ".join("1" for _ in frames)
        values = ", ".join(f'ExtResource("{_ext_id(fr.file)}")' for fr in frames)
        out.append("tracks/0/keys = {")
        out.append(f'"times": PackedFloat32Array({times}),')
        out.append(f'"transitions": PackedFloat32Array({transitions}),')
        out.append('"update": 1,')
        out.append(f'"values": [{values}]')
        out.append("}")
        out.append("")

    # AnimationLibrary
    if not anim_subs:
        raise ValueError("no animations could be built (no frames per row)")
    out.append(f'[sub_resource type="AnimationLibrary" id="{LIB_SUB_ID}"]')
    items = ", ".join(f'"{name}": SubResource("{sid}")' for name, sid in anim_subs.items())
    out.append("_data = {")
    out.append(items)
    out.append("}")
    out.append("")


def _emit_nodes(m: Manifest, ppm: int, stack: int, stack_delta: float, out: list[str]) -> None:
    canvas_h_m = m.canvas_h / ppm
    half_y = canvas_h_m / 2.0
    z_center_offset = -((stack - 1) * stack_delta) / 2.0  # center stack on Z=0

    # Root: Node3D "Stage"
    out.append('[node name="Stage" type="Node3D"]')
    out.append("")

    # Character (CharacterBody3D)
    out.append('[node name="Character" type="CharacterBody3D" parent="."]')
    out.append(f'script = ExtResource("{SCRIPT_EXT_ID}")')
    out.append("")

    out.append('[node name="CollisionShape3D" type="CollisionShape3D" parent="Character"]')
    out.append(f"transform = {_xform_identity(0.0, half_y, 0.0)}")
    out.append(f'shape = SubResource("{CAPS_SUB_ID}")')
    out.append("")

    for i in range(stack):
        z = z_center_offset + i * stack_delta
        out.append(f'[node name="Slice_{i:02d}" type="MeshInstance3D" parent="Character"]')
        out.append(f"transform = {_xform_identity(0.0, half_y, z)}")
        out.append(f'mesh = SubResource("{QUAD_SUB_ID}")')
        out.append(f'material_override = SubResource("{MAT_SUB_ID}")')
        out.append("")

    out.append('[node name="Skeleton3D" type="Skeleton3D" parent="Character"]')
    out.append('bones/0/name = "root"')
    out.append("bones/0/parent = -1")
    out.append(f"bones/0/rest = {_xform_identity()}")
    out.append("bones/0/enabled = true")
    out.append("bones/0/position = Vector3(0, 0, 0)")
    out.append("bones/0/rotation = Quaternion(0, 0, 0, 1)")
    out.append("bones/0/scale = Vector3(1, 1, 1)")
    out.append("")

    out.append('[node name="AnimationPlayer" type="AnimationPlayer" parent="."]')
    out.append("libraries = {")
    out.append(f'"": SubResource("{LIB_SUB_ID}")')
    out.append("}")
    out.append("")

    # Floor sibling (so the character has something to stand on)
    out.append('[node name="Floor" type="StaticBody3D" parent="."]')
    out.append(f"transform = {_xform_identity(0.0, -0.05, 0.0)}")
    out.append("")

    out.append('[node name="FloorShape" type="CollisionShape3D" parent="Floor"]')
    out.append(f"transform = {_xform_identity()}")
    out.append(f'shape = SubResource("{FLOOR_SHAPE_SUB_ID}")')
    out.append("")

    # Camera at slight pitch, in front of character
    pitch = math.radians(-15.0)
    cam_y = canvas_h_m + 0.5
    cam_z = max(2.5, 1.5 * (m.canvas_w / ppm))
    out.append('[node name="Camera3D" type="Camera3D" parent="."]')
    out.append(f"transform = {_xform_pitch(pitch, 0.0, cam_y, cam_z)}")
    out.append("current = true")
    out.append("")

    # Directional light angled from above
    light_pitch = math.radians(-50.0)
    out.append('[node name="DirectionalLight3D" type="DirectionalLight3D" parent="."]')
    out.append(f"transform = {_xform_pitch(light_pitch, 0.0, 4.0, 2.0)}")
    out.append("light_energy = 1.0")
    out.append("shadow_enabled = true")


def build_tscn(m: Manifest, ppm: int, stack: int, stack_delta: float) -> str:
    if not m.frames:
        raise ValueError("manifest has no frames")
    if not m.anims:
        raise ValueError("manifest has no animations")

    body: list[str] = []
    _emit_ext_resources(m, body)
    body.append("")

    anim_subs: dict[str, str] = {}
    _emit_sub_resources(m, ppm, anim_subs, body)
    _emit_nodes(m, ppm, stack, stack_delta, body)

    # load_steps = 1 script-ext + N tex-ext + (QuadMesh + Mat + Caps + Floor + len(anims) + Lib)
    sub_count = 4 + len(anim_subs) + 1
    load_steps = 1 + len(m.frames) + sub_count

    header = f'[gd_scene load_steps={load_steps} format=3]\n\n'
    return header + "\n".join(body) + "\n"


# --- IO -----------------------------------------------------------------------

def copy_file(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def main(argv: Iterable[str] | None = None) -> int:
    p = argparse.ArgumentParser(description="Assemble a Godot 4 project from SpriteMotion output.")
    p.add_argument("forge_outdir", type=Path, help="Directory containing manifest.json + frames/")
    p.add_argument("-g", "--godot", required=True, type=Path, help="Target Godot project directory")
    p.add_argument("--stack", type=int, default=16, help="Number of stacked slices (default 16)")
    p.add_argument("--stack-delta", type=float, default=0.04,
                   help="Z-offset per slice in meters (default 0.04)")
    p.add_argument("--px-per-meter", type=int, default=16,
                   help="Pixels per world meter (default 16)")
    p.add_argument("--dry-run", action="store_true",
                   help="Print the .tscn to stdout, do not touch the filesystem.")
    args = p.parse_args(argv)

    forge_dir: Path = args.forge_outdir
    manifest_path = forge_dir / "manifest.json"
    if not manifest_path.exists():
        print(f"ERROR: manifest not found: {manifest_path}", file=sys.stderr)
        return 2
    manifest = load_manifest(manifest_path)

    tscn_text = build_tscn(manifest, args.px_per_meter, args.stack, args.stack_delta)

    if args.dry_run:
        sys.stdout.write(tscn_text)
        return 0

    godot: Path = args.godot
    godot.mkdir(parents=True, exist_ok=True)
    (godot / "frames").mkdir(exist_ok=True)

    for fr in manifest.frames:
        copy_file(forge_dir / fr.file, godot / fr.file)

    (godot / "character.tscn").write_text(tscn_text, encoding="utf-8")

    repo_root = Path(__file__).resolve().parent.parent
    copy_file(repo_root / "templates" / "character_controller.gd",
              godot / "character_controller.gd")
    copy_file(repo_root / "templates" / "project.godot",
              godot / "project.godot")

    print(f"wrote {godot}/character.tscn")
    print(f"wrote {godot}/character_controller.gd")
    print(f"wrote {godot}/project.godot")
    print(f"copied {len(manifest.frames)} frame(s) to {godot}/frames/")
    print(f"open '{godot}/' in Godot 4.x and press F5.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
