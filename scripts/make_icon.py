import os

from PIL import Image, ImageDraw

im = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
d = ImageDraw.Draw(im)

# Rounded dark badge with soft green rim
d.rounded_rectangle([2, 2, 61, 61], radius=16, fill=(28, 36, 48, 255), outline=(62, 198, 120, 255), width=2)

# Battery body (left)
d.rounded_rectangle([12, 20, 32, 48], radius=4, outline=(240, 245, 250, 255), width=2)
d.rectangle([18, 15, 26, 20], fill=(240, 245, 250, 255))
d.rounded_rectangle([15, 36, 29, 45], radius=2, fill=(62, 210, 110, 255))
d.rounded_rectangle([15, 25, 29, 34], radius=2, fill=(62, 210, 110, 255))

# Thermometer (right)
d.rounded_rectangle([40, 13, 48, 41], radius=4, outline=(240, 245, 250, 255), width=2)
d.ellipse([36, 36, 52, 52], fill=(235, 92, 72, 255), outline=(240, 245, 250, 255), width=2)
d.rectangle([42, 26, 46, 40], fill=(235, 92, 72, 255))

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "icon.png")
out = os.path.normpath(out)
im.save(out)
print("Saved icon:", out, im.size)
