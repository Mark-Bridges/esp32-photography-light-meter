"""Decode QR images from the actual firmware library; synthetic credentials only.

Compile qr_render_test.cpp with QRCode/src/qrcode.c and the include paths first.
Requires Pillow and zxing-cpp. Pass the host fixture executable as argument.
"""
from pathlib import Path
import subprocess
import sys
from PIL import Image
import zxingcpp

executable = Path(sys.argv[1]).resolve()
cases = [
    ("wifi", "WIFI:T:WPA;S:LightMeter-abcd;P:m012345abcdef;H:false;;"),
    ("WIFI:T:WPA;S:LightMeter-abcd;P:012345abcdef;;",
     "WIFI:T:WPA;S:LightMeter-abcd;P:012345abcdef;;"),
    ("http://192.168.4.1", "http://192.168.4.1"),
]
for i, (argument, expected) in enumerate(cases):
    image = executable.parent / f"qr-check-{i}.pgm"
    subprocess.run([str(executable), argument, str(image)], check=True)
    result = zxingcpp.read_barcode(Image.open(image))
    assert result is not None, f"QR case {i} not detected"
    assert result.text == expected, f"QR case {i} payload mismatch"
print("QR encode/render/decode checks passed (Wi-Fi, legacy Wi-Fi, URL)")
