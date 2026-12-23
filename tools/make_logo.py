"""Turns assets/LOGO.jpeg into src/logo.c. Run again only if the logo changes (needs Pillow)."""
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parent.parent
im = Image.open(root / "assets/LOGO.jpeg").convert("RGB")
# Make the near-black background pure black, then crop to the artwork.
im = im.point(lambda v: 0 if v < 18 else v)
im = im.crop(im.convert("L").point(lambda v: 255 if v > 40 else 0).getbbox())

out = ['#include "lvgl.h"\n']
for name, width in (("logo_big", 360), ("logo_small", 74)):
    small = im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    w, h = small.size
    data = ",".join(f"{b},{g},{r}" for r, g, b in small.getdata())
    out.append(f"static const uint8_t {name}_map[] = {{{data}}};\n"
               f"const lv_image_dsc_t {name} = {{\n"
               f"    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB888, "
               f".w = {w}, .h = {h}, .stride = {w * 3}}},\n"
               f"    .data_size = sizeof({name}_map),\n    .data = {name}_map,\n}};\n")
(root / "src/logo.c").write_text("".join(out))
