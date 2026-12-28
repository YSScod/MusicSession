import os
import struct


def write_bmp_24(path, width, height, pixel_fn):
    row_bytes = width * 3
    pad = (4 - (row_bytes % 4)) % 4
    img_size = (row_bytes + pad) * height
    file_size = 54 + img_size

    header = struct.pack(
        "<2sIHHI",
        b"BM",
        file_size,
        0,
        0,
        54,
    )
    dib = struct.pack(
        "<IIIHHIIIIII",
        40,
        width,
        height,
        1,
        24,
        0,
        img_size,
        2835,
        2835,
        0,
        0,
    )

    rows = []
    for y in range(height - 1, -1, -1):
        row = bytearray()
        for x in range(width):
            r, g, b = pixel_fn(x, y, width, height)
            row.extend((b & 0xFF, g & 0xFF, r & 0xFF))
        row.extend(b"\x00" * pad)
        rows.append(bytes(row))

    with open(path, "wb") as f:
        f.write(header)
        f.write(dib)
        for r in rows:
            f.write(r)


def in_rounded_rect(x, y, w, h, margin, radius):
    x0 = margin
    y0 = margin
    x1 = w - 1 - margin
    y1 = h - 1 - margin
    if x < x0 or x > x1 or y < y0 or y > y1:
        return False
    cx = None
    cy = None
    if x < x0 + radius and y < y0 + radius:
        cx, cy = x0 + radius, y0 + radius
    elif x > x1 - radius and y < y0 + radius:
        cx, cy = x1 - radius, y0 + radius
    elif x < x0 + radius and y > y1 - radius:
        cx, cy = x0 + radius, y1 - radius
    elif x > x1 - radius and y > y1 - radius:
        cx, cy = x1 - radius, y1 - radius
    if cx is not None:
        dx = x - cx
        dy = y - cy
        return (dx * dx + dy * dy) <= (radius * radius)
    return True


def icon_pixel(x, y, w, h):
    margin = 2 if w >= 44 else 1
    radius = 7 if w >= 44 else 5
    if not in_rounded_rect(x, y, w, h, margin, radius):
        return (0, 0, 0)

    # Border highlight
    if not in_rounded_rect(x, y, w, h, margin + 1, max(1, radius - 1)):
        return (120, 130, 160)

    # 4 colored vertical lane bars (Green, Red, Yellow, Blue)
    colors = [
        (40, 220, 70),
        (235, 50, 50),
        (245, 215, 40),
        (50, 130, 250),
    ]
    inner_left = margin + 4
    inner_right = w - margin - 4
    inner_top = margin + 4
    inner_bot = h - margin - 4
    if inner_left <= x < inner_right and inner_top <= y < inner_bot:
        lane_w = (inner_right - inner_left) / 4.0
        rel_x = x - inner_left
        lane = int(rel_x / lane_w)
        if 0 <= lane < 4:
            in_lane_x = rel_x - lane * lane_w
            if 1.0 <= in_lane_x <= lane_w - 1.5:
                # Bright note block near bottom-center
                note_y0 = int(h * 0.52)
                note_y1 = int(h * 0.72)
                if note_y0 <= y <= note_y1:
                    return (255, 255, 255)
                return colors[lane]

    return (24, 24, 36)


def mask_pixel(x, y, w, h):
    margin = 2 if w >= 44 else 1
    radius = 7 if w >= 44 else 5
    # Symbian mask: black (0,0,0) = opaque, white (255,255,255) = transparent
    if in_rounded_rect(x, y, w, h, margin, radius):
        return (0, 0, 0)
    return (255, 255, 255)


def main():
    out_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "data")
    os.makedirs(out_dir, exist_ok=True)

    write_bmp_24(os.path.join(out_dir, "icon44.bmp"), 44, 44, icon_pixel)
    write_bmp_24(os.path.join(out_dir, "icon44_mask.bmp"), 44, 44, mask_pixel)
    write_bmp_24(os.path.join(out_dir, "icon42.bmp"), 42, 29, icon_pixel)
    write_bmp_24(os.path.join(out_dir, "icon42_mask.bmp"), 42, 29, mask_pixel)
    print("Generated 4 icon BMP files in", out_dir)


if __name__ == "__main__":
    main()
