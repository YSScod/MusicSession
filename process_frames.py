import numpy as np
from PIL import Image, ImageDraw, ImageFilter

def apply_bottom_fade(img_path, fade_ratio=0.18):
    img = Image.open(img_path).convert("RGBA")
    arr = np.array(img, dtype=np.float32)
    h, w, _ = arr.shape
    fade_start = int(h * (1.0 - fade_ratio))
    for y in range(fade_start, h):
        factor = 1.0 - (y - fade_start) / float(h - fade_start)
        arr[y, :, 3] *= (factor ** 1.5)
    Image.fromarray(arr.astype(np.uint8)).save(img_path)

def clean_9300_bg(img_path):
    img = Image.open(img_path).convert("RGBA")
    w, h = img.size
    # Создаем маску по контуру крышки 9300 и плавный fade снизу
    mask = Image.new("L", (w, h), 0)
    draw = ImageDraw.Draw(mask)
    draw.rounded_rectangle([12, 22, w - 12, h - 10], radius=55, fill=255)
    mask = mask.filter(ImageFilter.GaussianBlur(1.5))
    
    r, g, b, a = img.split()
    new_alpha = np.minimum(np.array(a), np.array(mask))
    img.putalpha(Image.fromarray(new_alpha))
    img.save(img_path)
    apply_bottom_fade(img_path, fade_ratio=0.16)

clean_9300_bg("docs/assets/frame_9300.png")
apply_bottom_fade("docs/assets/frame_9500.png", fade_ratio=0.16)
print("Готово! Фон у 9300 убран, плавный fade снизу добавлен.")