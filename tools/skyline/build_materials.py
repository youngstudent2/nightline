"""Build six architectural PBR material sets and twelve procedural room textures."""

import math
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from texture_build import compress, options


def value_noise_tileable(n: int, grid: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    base = rng.random((grid, grid), dtype=np.float32)
    y = np.linspace(0, grid, n, endpoint=False)
    x = np.linspace(0, grid, n, endpoint=False)
    iy = np.floor(y).astype(int) % grid
    ix = np.floor(x).astype(int) % grid
    fy = (y - np.floor(y))[:, None]
    fx = (x - np.floor(x))[None, :]
    sy = fy * fy * (3 - 2 * fy)
    sx = fx * fx * (3 - 2 * fx)
    iy1 = (iy + 1) % grid
    ix1 = (ix + 1) % grid
    c00 = base[iy[:, None], ix[None, :]]
    c10 = base[iy[:, None], ix1[None, :]]
    c01 = base[iy1[:, None], ix[None, :]]
    c11 = base[iy1[:, None], ix1[None, :]]
    return c00 * (1 - sx) * (1 - sy) + c10 * sx * (1 - sy) + c01 * (1 - sx) * sy + c11 * sx * sy


def fbm_tileable(n: int, base_grid: int, seed: int) -> np.ndarray:
    acc = np.zeros((n, n), dtype=np.float32)
    w = 0.55
    g = base_grid
    for o in range(4):
        acc += value_noise_tileable(n, g, seed + o * 101) * w
        w *= 0.5
        g *= 2
    return np.clip(acc / 1.03125, 0.0, 1.0)


def height_to_normal(h: np.ndarray, strength: float = 3.5) -> np.ndarray:
    gx = np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)
    gy = np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)
    # DirectX tangent space (+X right, +Y up -> negate array dy!)
    nx = -gx * strength
    ny = gy * strength
    nz = np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([nx * inv * 0.5 + 0.5, ny * inv * 0.5 + 0.5, nz * inv * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def save_pbr_layer(work: Path, idx: int, albedo: np.ndarray, rough: np.ndarray, metal: np.ndarray, ao: np.ndarray, height: np.ndarray) -> None:
    Image.fromarray(np.clip(albedo * 255.0, 0, 255).astype(np.uint8)).save(work / f"mat_albedo_{idx}.png")
    Image.fromarray(height_to_normal(height, 4.0)).save(work / f"mat_normal_{idx}.png")
    rmah = np.stack([rough, metal, ao, height], axis=-1)
    Image.fromarray(np.clip(rmah * 255.0, 0, 255).astype(np.uint8)).save(work / f"mat_rmah_{idx}.png")


def build_pbr_trims(work: Path) -> None:
    print("Building 6 architectural 512x512 PBR trim sheets...")
    N = 512
    u1 = np.linspace(0, 1, N, endpoint=False, dtype=np.float32)
    v, u = np.meshgrid(u1, u1, indexing="ij")
    n0 = fbm_tileable(N, 8, 11)
    n1 = fbm_tileable(N, 16, 29)
    n_streak = fbm_tileable(N, 32, 47)

    # Layer 0: Cyber architectural concrete panels
    fu, fv = (u * 4.0) % 1.0, (v * 4.0) % 1.0
    seam = np.minimum(np.minimum(fu, 1.0 - fu), np.minimum(fv, 1.0 - fv))
    groove = np.clip(seam / 0.035, 0.0, 1.0)
    # Tie-rod dimples
    du = np.minimum(np.abs(fu - 0.16), np.abs(fu - 0.84))
    dv = np.minimum(np.abs(fv - 0.22), np.abs(fv - 0.78))
    dimple = np.clip(np.sqrt(du * du + dv * dv) / 0.028, 0.0, 1.0)
    h = np.clip(0.55 + 0.22 * groove + 0.12 * dimple + 0.12 * n0 + 0.06 * n1, 0.0, 1.0)
    base = np.array([0.11, 0.13, 0.175])[None, None, :] * (0.78 + 0.36 * n0[:, :, None])
    base *= (0.55 + 0.45 * groove[:, :, None])
    rough = np.clip(0.76 - 0.12 * n1 + 0.14 * (1.0 - groove), 0.25, 0.94)
    metal = np.full((N, N), 0.04, dtype=np.float32)
    ao = np.clip(0.45 + 0.55 * groove * dimple, 0.0, 1.0)
    save_pbr_layer(work, 0, base, rough, metal, ao, h)

    # Layer 1: Brushed dark obsidian titanium panels
    fu1, fv1 = (u * 2.0) % 1.0, (v * 4.0) % 1.0
    s1 = np.clip(np.minimum(np.minimum(fu1, 1.0 - fu1), np.minimum(fv1, 1.0 - fv1)) / 0.025, 0.0, 1.0)
    brush = value_noise_tileable(N, 64, 71) * 0.6 + np.sin(v * math.tau * 96.0) * 0.08
    h1 = np.clip(0.5 + 0.32 * s1 + 0.08 * brush, 0.0, 1.0)
    alb1 = np.array([0.13, 0.15, 0.20])[None, None, :] * (0.85 + 0.25 * brush[:, :, None]) * (0.65 + 0.35 * s1[:, :, None])
    r1 = np.clip(0.24 + 0.12 * (1.0 - brush) + 0.18 * (1.0 - s1), 0.12, 0.65)
    m1 = np.full((N, N), 0.88, dtype=np.float32)
    ao1 = np.clip(0.50 + 0.50 * s1, 0.0, 1.0)
    save_pbr_layer(work, 1, alb1, r1, m1, ao1, h1)

    # Layer 2: Rain-slicked avenue asphalt with puddle & aggregate
    puddle = np.clip((n0 - 0.46) / 0.20, 0.0, 1.0)
    grain = value_noise_tileable(N, 64, 93)
    h2 = np.clip(0.35 + (1.0 - puddle) * (0.35 * grain + 0.25 * n1), 0.0, 1.0)
    alb2 = np.array([0.055, 0.062, 0.082])[None, None, :] * (0.75 + 0.40 * grain[:, :, None]) * (1.0 - 0.32 * puddle[:, :, None])
    r2 = np.clip(0.60 * (1.0 - puddle) + 0.055 * puddle - 0.10 * n1, 0.04, 0.80)
    m2 = np.full((N, N), 0.03, dtype=np.float32)
    ao2 = np.clip(0.70 + 0.30 * grain, 0.0, 1.0)
    save_pbr_layer(work, 2, alb2, r2, m2, ao2, h2)

    # Layer 3: Curtain-wall glass mullions + subtle rain streaks
    mull_u = np.clip(np.minimum((u * 2.0) % 1.0, 1.0 - ((u * 2.0) % 1.0)) / 0.055, 0.0, 1.0)
    mull_v = np.clip(np.minimum((v * 2.0) % 1.0, 1.0 - ((v * 2.0) % 1.0)) / 0.065, 0.0, 1.0)
    glass_mask = np.minimum(mull_u, mull_v)
    rain_streak = np.sin(u * math.tau * 22.0 + n_streak * 4.0) * 0.5 + 0.5
    h3 = np.clip(0.85 * (1.0 - glass_mask) + 0.25 + 0.04 * rain_streak * glass_mask, 0.0, 1.0)
    alb3 = np.where(glass_mask[:, :, None] > 0.5, np.array([0.06, 0.10, 0.15]), np.array([0.04, 0.045, 0.06]))
    r3 = np.clip(0.05 * glass_mask + 0.26 * (1.0 - glass_mask), 0.04, 0.45)
    m3 = np.clip(0.10 * glass_mask + 0.85 * (1.0 - glass_mask), 0.0, 1.0)
    ao3 = np.clip(0.65 + 0.35 * glass_mask, 0.0, 1.0)
    save_pbr_layer(work, 3, alb3, r3, m3, ao3, h3)

    # Layer 4: Wafuu Kawara roof tiles + dark machiya cedar
    tile_row = (v * 8.0) % 1.0
    tile_col = (u * 8.0) % 1.0
    scallop = np.cos((tile_col - 0.5) * math.tau) * 0.5 + 0.5
    overlap = np.clip(tile_row / 0.85, 0.0, 1.0)
    h4 = np.clip(0.25 + 0.48 * scallop + 0.27 * (1.0 - overlap), 0.0, 1.0)
    alb4 = np.array([0.065, 0.072, 0.102])[None, None, :] * (0.76 + 0.35 * overlap[:, :, None] + 0.15 * n1[:, :, None])
    r4 = np.clip(0.46 - 0.14 * scallop + 0.08 * n0, 0.18, 0.72)
    m4 = np.full((N, N), 0.14, dtype=np.float32)
    ao4 = np.clip(0.42 + 0.58 * overlap, 0.0, 1.0)
    save_pbr_layer(work, 4, alb4, r4, m4, ao4, h4)

    # Layer 5: Lacquered vermilion shrine wood + horizontal gold kanagu band
    wood_grain = np.sin(u * math.tau * 36.0 + n0 * 5.0) * 0.5 + 0.5
    gold_band = ((v > 0.44) & (v < 0.52)).astype(np.float32)
    h5 = np.clip(0.45 + 0.08 * wood_grain + 0.35 * gold_band, 0.0, 1.0)
    vermilion = np.array([0.74, 0.085, 0.045])[None, None, :] * (0.88 + 0.18 * wood_grain[:, :, None])
    gold = np.array([0.88, 0.68, 0.24])[None, None, :]
    alb5 = vermilion * (1.0 - gold_band[:, :, None]) + gold * gold_band[:, :, None]
    r5 = np.clip(0.18 * (1.0 - gold_band) + 0.22 * gold_band, 0.10, 0.40)
    m5 = np.clip(0.10 * (1.0 - gold_band) + 0.92 * gold_band, 0.0, 1.0)
    ao5 = np.clip(0.82 + 0.18 * wood_grain, 0.0, 1.0)
    save_pbr_layer(work, 5, alb5, r5, m5, ao5, h5)


# ---------------------------------------------------------------------------
# 12-Room Interior Mapping Atlas (512x512 single-texture perspective layout)
#    Projection matches CyberCity.hlsl 1:1: u = 0.5 + hx/(3+hz), v = 0.5 - hy/(3+hz)
# ---------------------------------------------------------------------------
def build_interior_rooms(work: Path) -> None:
    print("Building 12-room Interior Mapping Texture2DArray layers (512x512 each)...")
    N = 512
    # Back wall rect = [128..384, 128..384]; Ceiling = trapezoid top; Floor = trapezoid bottom; Left/Right walls
    rooms = [
        # (back_col, side_col, ceil_col, floor_col, lamp_col, style)
        ((195, 130, 58), (150, 95, 42), (135, 82, 38), (110, 88, 48), (255, 210, 115), "tatami"),
        ((210, 135, 52), (165, 102, 40), (140, 88, 36), (125, 96, 52), (255, 195, 90), "shoji"),
        ((175, 112, 50), (130, 82, 38), (115, 70, 32), (90, 62, 38), (255, 180, 75), "izakaya"),
        ((24, 105, 145), (18, 76, 112), (20, 65, 95), (16, 42, 64), (70, 235, 255), "office_cyan"),
        ((20, 86, 128), (15, 64, 98), (18, 56, 86), (14, 38, 58), (45, 215, 255), "server"),
        ((32, 118, 150), (22, 85, 115), (24, 72, 100), (20, 48, 66), (120, 245, 255), "lab"),
        ((165, 70, 125), (120, 48, 92), (96, 42, 78), (68, 36, 58), (255, 140, 215), "sakura_lounge"),
        ((185, 105, 135), (135, 74, 102), (110, 60, 85), (82, 48, 62), (255, 175, 210), "apt_rose"),
        ((62, 42, 115), (44, 30, 86), (38, 28, 72), (26, 20, 48), (175, 110, 255), "violet_lobby"),
        ((34, 62, 88), (24, 46, 68), (20, 38, 56), (16, 28, 42), (90, 190, 225), "teal_lobby"),
        ((10, 13, 20), (8, 10, 16), (7, 9, 14), (6, 8, 12), (22, 30, 44), "dark"),
        ((8, 10, 16), (6, 8, 13), (5, 7, 12), (5, 6, 10), (16, 20, 30), "dark"),
    ]

    for idx, (back, side, ceil_c, floor_c, lamp, style) in enumerate(rooms):
        im = Image.new("RGB", (N, N), back)
        d = ImageDraw.Draw(im)
        # Trapezoids matching u = 0.5 + hx/(3+hz), v = 0.5 - hy/(3+hz) -> corners join (0,0)-(128,128), etc.
        d.polygon([(0, 0), (511, 0), (384, 128), (128, 128)], fill=ceil_c)
        d.polygon([(128, 384), (384, 384), (511, 511), (0, 511)], fill=floor_c)
        d.polygon([(0, 0), (128, 128), (128, 384), (0, 511)], fill=side)
        d.polygon([(511, 0), (511, 511), (384, 384), (384, 128)], fill=side)
        # Room corner ambient occlusion crease lines
        for p0, p1 in [
            ((128, 128), (384, 128)),
            ((384, 128), (384, 384)),
            ((384, 384), (128, 384)),
            ((128, 384), (128, 128)),
            ((0, 0), (128, 128)),
            ((511, 0), (384, 128)),
            ((0, 511), (128, 384)),
            ((511, 511), (384, 384)),
        ]:
            d.line([p0, p1], fill=(max(0, side[0] // 2), max(0, side[1] // 2), max(0, side[2] // 2)), width=3)

        if style != "dark":
            # Ceiling light panel / chandelier glow
            d.polygon([(190, 42), (322, 42), (305, 86), (207, 86)], fill=lamp)
            if style in ("tatami", "shoji", "izakaya"):
                # Shoji lattice grid on back wall
                for xx in range(160, 384, 44):
                    d.line([(xx, 140), (xx, 372)], fill=(78, 44, 22), width=4)
                for yy in range(155, 380, 48):
                    d.line([(138, yy), (374, yy)], fill=(78, 44, 22), width=4)
                # Tatami border on floor
                d.line([(256, 384), (256, 511)], fill=(65, 58, 32), width=4)
                d.rectangle([140, 305, 372, 382], fill=(64, 38, 22))
            elif style in ("office_cyan", "server", "lab"):
                # Workstation desks & glowing dual screens on back wall
                d.rectangle([148, 286, 364, 382], fill=(14, 20, 30))
                for mx in (164, 228, 296):
                    d.rectangle([mx, 232, mx + 48, 268], fill=lamp)
                # Recessed ceiling strip
                d.rectangle([145, 22, 367, 32], fill=lamp)
            else:
                # Modern anime loft sofa / bar shelf + glowing wall art
                d.rectangle([176, 178, 336, 250], fill=(lamp[0] // 2, lamp[1] // 2, lamp[2] // 2), outline=lamp, width=3)
                d.rectangle([156, 308, 356, 382], fill=(34, 22, 40))
        else:
            # Faint structural column & blind silhouette only
            d.rectangle([238, 130, 274, 382], fill=(12, 16, 24))
            for yy in range(145, 375, 28):
                d.line([(132, yy), (380, yy)], fill=(14, 18, 28), width=2)

        im.filter(ImageFilter.GaussianBlur(0.6)).save(work / f"interior_{idx:02d}.png")



def main() -> None:
    args = options("materials")
    with TemporaryDirectory() as temp:
        work = args.out if args.preview else Path(temp)
        build_pbr_trims(work)
        build_interior_rooms(work)
        if not args.preview:
            albedo = [work / f"mat_albedo_{i}.png" for i in range(6)]
            rooms = [work / f"interior_{i:02d}.png" for i in range(12)]
            compress(args, albedo + rooms)
            compress(args, [work / f"mat_normal_{i}.png" for i in range(6)], "BC5_UNORM")
            compress(args, [work / f"mat_rmah_{i}.png" for i in range(6)], "BC7_UNORM")
    print(f"Wrote 30 textures to {args.out}")


if __name__ == "__main__":
    main()
