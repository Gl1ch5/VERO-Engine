#!/usr/bin/env python3
"""
VERO Engine v0.6.0 — Procedural Prototype PBR Texture Generator (VERO Grid)
Generates 6 tileable 1024x1024 PBR sets (albedo.png, normal.png, roughness.png)
and matching .vmat files with worldUV: true in engine/assets/.
"""

import json
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX_DIR = os.path.join(REPO_ROOT, "engine", "assets", "dev_textures")
MAT_DIR = os.path.join(REPO_ROOT, "engine", "assets", "dev_materials")

SIZE = 1024

VARIANTS = {
    "vero_grid_blue": {
        "base_rgb": (38, 92, 168),
        "accent_rgb": (96, 170, 255),
        "line_major": (210, 232, 255),
        "line_mid": (125, 175, 235),
        "line_sub": (62, 118, 190),
        "metallic": 0.08,
        "roughness": 0.28,
        "role": "Interactive / Dynamic / Accents",
    },
    "vero_grid_dark": {
        "base_rgb": (42, 44, 48),
        "accent_rgb": (108, 114, 124),
        "line_major": (152, 158, 168),
        "line_mid": (88, 92, 100),
        "line_sub": (58, 61, 66),
        "metallic": 0.04,
        "roughness": 0.30,
        "role": "Floors / Roads / Ground",
    },
    "vero_grid_light": {
        "base_rgb": (196, 200, 206),
        "accent_rgb": (118, 124, 134),
        "line_major": (82, 88, 96),
        "line_mid": (136, 142, 150),
        "line_sub": (172, 176, 182),
        "metallic": 0.0,
        "roughness": 0.32,
        "role": "Walls / Ceilings / Architecture",
    },
    "vero_grid_orange": {
        "base_rgb": (212, 106, 36),
        "accent_rgb": (255, 188, 120),
        "line_major": (255, 232, 206),
        "line_mid": (240, 162, 92),
        "line_sub": (184, 88, 28),
        "metallic": 0.05,
        "roughness": 0.27,
        "role": "Ramps / Stairs / Triggers / Hazards",
    },
    "vero_grid_slate": {
        "base_rgb": (74, 86, 102),
        "accent_rgb": (148, 168, 192),
        "line_major": (198, 212, 228),
        "line_mid": (122, 138, 158),
        "line_sub": (92, 105, 122),
        "metallic": 0.45,
        "roughness": 0.24,
        "role": "Pillars / Structures / Machinery",
    },
    "vero_grid_green": {
        "base_rgb": (58, 118, 76),
        "accent_rgb": (132, 204, 150),
        "line_major": (205, 238, 212),
        "line_mid": (108, 168, 124),
        "line_sub": (76, 136, 92),
        "metallic": 0.02,
        "roughness": 0.31,
        "role": "Safe Zones / Nature Placeholders",
    },
}


def load_font(px: int):
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf",
    ]
    for c in candidates:
        if os.path.exists(c):
            return ImageFont.truetype(c, px)
    return ImageFont.load_default()


def generate_variant(name: str, cfg: dict):
    out_dir = os.path.join(TEX_DIR, name)
    os.makedirs(out_dir, exist_ok=True)
    os.makedirs(MAT_DIR, exist_ok=True)

    # Subtle deterministic micro-variation for satin tiles
    rng = np.random.default_rng(abs(hash(name)) % (2**32))
    micro = rng.normal(0.0, 2.2, (SIZE, SIZE, 1)).astype(np.float32)

    base = np.zeros((SIZE, SIZE, 3), dtype=np.float32)
    base[:, :, 0] = cfg["base_rgb"][0]
    base[:, :, 1] = cfg["base_rgb"][1]
    base[:, :, 2] = cfg["base_rgb"][2]

    # Subtle checkerboard shading per 0.5M quadrant
    half = SIZE // 2
    checker = np.zeros((SIZE, SIZE, 1), dtype=np.float32)
    checker[:half, :half] = 5.0
    checker[half:, half:] = 5.0
    checker[:half, half:] = -5.0
    checker[half:, :half] = -5.0

    albedo_arr = np.clip(base + checker + micro, 0, 255).astype(np.uint8)
    albedo_img = Image.fromarray(albedo_arr, mode="RGB")
    draw = ImageDraw.Draw(albedo_img)

    # Height map for beveled seams (1.0 = flat tile, 0.0 = deep groove)
    height = np.ones((SIZE, SIZE), dtype=np.float32)

    # 0.25M fine grid lines (every 256 px)
    for step in range(0, SIZE, 256):
        draw.line([(step, 0), (step, SIZE)], fill=cfg["line_sub"], width=2)
        draw.line([(0, step), (SIZE, step)], fill=cfg["line_sub"], width=2)
        height[max(0, step - 1):min(SIZE, step + 2), :] = np.minimum(height[max(0, step - 1):min(SIZE, step + 2), :], 0.85)
        height[:, max(0, step - 1):min(SIZE, step + 2)] = np.minimum(height[:, max(0, step - 1):min(SIZE, step + 2)], 0.85)

    # 0.5M medium grid lines (at 512 px)
    draw.line([(half, 0), (half, SIZE)], fill=cfg["line_mid"], width=4)
    draw.line([(0, half), (SIZE, half)], fill=cfg["line_mid"], width=4)
    height[half - 2:half + 3, :] = 0.65
    height[:, half - 2:half + 3] = 0.65

    # 1.0M major border lines (tile edges)
    bw = 6
    draw.rectangle([0, 0, SIZE - 1, SIZE - 1], outline=cfg["line_major"], width=bw)
    height[:bw, :] = 0.25
    height[-bw:, :] = 0.25
    height[:, :bw] = 0.25
    height[:, -bw:] = 0.25

    # Crosshairs at 0.25M intersections
    for y in (256, 512, 768):
        for x in (256, 512, 768):
            r = 16 if (x == 512 and y == 512) else 10
            draw.line([(x - r, y), (x + r, y)], fill=cfg["line_major"], width=2)
            draw.line([(x, y - r), (x, y + r)], fill=cfg["line_major"], width=2)

    # Directional arrows in corners (orientation cue)
    ac = cfg["accent_rgb"]
    draw.polygon([(48, 28), (38, 46), (58, 46)], fill=ac)
    draw.polygon([(SIZE - 28, 48), (SIZE - 46, 38), (SIZE - 46, 58)], fill=ac)

    # Clean typography: VERO ENGINE & 1.0M x 1.0M
    font_lg = load_font(44)
    font_sm = load_font(28)
    draw.text((34, 62), "VERO ENGINE", fill=cfg["line_major"], font=font_lg)
    draw.text((34, 114), "1.0M x 1.0M  //  100 CM", fill=cfg["accent_rgb"], font=font_sm)
    draw.text((546, 546), "0.5M", fill=cfg["line_mid"], font=font_sm)
    draw.text((34, SIZE - 56), name.upper(), fill=cfg["line_mid"], font=font_sm)

    # Save Albedo
    albedo_img.save(os.path.join(out_dir, "albedo.png"), optimize=True)

    # Compute Normal Map from beveled height field via Sobel gradients
    # Smooth slightly for clean chamfer highlights under Path Tracing
    h_pad = np.pad(height, 1, mode="wrap")
    gx = (h_pad[1:-1, 2:] - h_pad[1:-1, :-2]) * 2.4
    gy = (h_pad[2:, 1:-1] - h_pad[:-2, 1:-1]) * 2.4
    gz = np.ones_like(gx)
    inv_len = 1.0 / np.sqrt(gx * gx + gy * gy + gz * gz)
    nx = (-gx * inv_len) * 0.5 + 0.5
    ny = (-gy * inv_len) * 0.5 + 0.5
    nz = (gz * inv_len) * 0.5 + 0.5
    normal_arr = np.stack([nx, ny, nz], axis=-1)
    normal_img = Image.fromarray(np.clip(normal_arr * 255.0, 0, 255).astype(np.uint8), mode="RGB")
    normal_img.save(os.path.join(out_dir, "normal.png"), optimize=True)

    # Roughness Map: satin tiles (0.22..0.32) + matte grooves (0.72..0.80)
    r_base = cfg["roughness"] + rng.normal(0.0, 0.015, (SIZE, SIZE)).astype(np.float32)
    r_groove = 0.76
    seam_mask = np.clip((1.0 - height) * 2.2, 0.0, 1.0)
    rough_arr = np.clip(r_base * (1.0 - seam_mask) + r_groove * seam_mask, 0.18, 0.85)
    rough_img = Image.fromarray((rough_arr * 255.0).astype(np.uint8), mode="L")
    rough_img.save(os.path.join(out_dir, "roughness.png"), optimize=True)

    # Write matching .vmat with worldUV: true
    vmat = {
        "format": "vero.vmat",
        "version": "0.6.0",
        "name": name,
        "role": cfg["role"],
        "albedo": [1.0, 1.0, 1.0],
        "roughness": cfg["roughness"],
        "metallic": cfg["metallic"],
        "ior": 1.45,
        "emissive": [0.0, 0.0, 0.0],
        "emissiveStrength": 0.0,
        "worldUV": True,
        "uvScale": [1.0, 1.0],
        "albedoTexture": f"engine://dev_textures/{name}/albedo.png",
        "normalTexture": f"engine://dev_textures/{name}/normal.png",
        "roughnessTexture": f"engine://dev_textures/{name}/roughness.png",
    }
    with open(os.path.join(MAT_DIR, f"{name}.vmat"), "w") as f:
        json.dump(vmat, f, indent=2)
    print(f"[VERO Grid] Generated {name} (1024x1024 PBR + .vmat)")


if __name__ == "__main__":
    for variant_name, cfg in VARIANTS.items():
        generate_variant(variant_name, cfg)
    print("All 6 VERO Grid PBR material sets generated successfully.")
