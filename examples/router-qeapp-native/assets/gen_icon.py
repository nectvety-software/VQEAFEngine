from PIL import Image, ImageDraw

S = 64
im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rounded_rectangle([2, 2, 61, 61], radius=14, fill=(18, 112, 102, 255))
d.rounded_rectangle([4, 4, 59, 59], radius=12, fill=(22, 160, 142, 255))
# router body
d.rounded_rectangle([13, 40, 51, 51], radius=4, fill=(245, 250, 250, 255))
d.ellipse([18, 44, 21, 47], fill=(22, 160, 142, 255))
d.ellipse([24, 44, 27, 47], fill=(22, 160, 142, 255))
# antennas
d.line([(22, 40), (15, 13)], fill=(245, 250, 250, 255), width=3)
d.line([(42, 40), (49, 13)], fill=(245, 250, 250, 255), width=3)
d.ellipse([12, 10, 18, 16], fill=(255, 212, 90, 255))
d.ellipse([46, 10, 52, 16], fill=(255, 212, 90, 255))
# Wi-Fi arcs
d.arc([25, 18, 39, 34], 210, 330, fill=(255, 255, 255, 255), width=2)
d.arc([21, 14, 43, 38], 210, 330, fill=(255, 255, 255, 255), width=2)
d.ellipse([30, 30, 34, 34], fill=(255, 255, 255, 255))
im.save(r"D:/desktop-webapps/VQEAFEngine/examples/router-qeapp-native/assets/icon.png")
rgba = im.tobytes()
bgra = bytearray(len(rgba))
for i in range(0, len(rgba), 4):
    r, g, b, a = rgba[i:i+4]
    bgra[i:i+4] = bytes((b, g, r, a))
open(r"D:/desktop-webapps/VQEAFEngine/examples/router-qeapp-native/assets/icon.rgba", "wb").write(bgra)
print("icon", len(bgra))
