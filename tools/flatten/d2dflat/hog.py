"""Reader for Descent 1/2 HOG archives ("DHF" + [name13, size u32, data]...)."""
import struct


def read_hog(path):
    """Return {lowercase_name: bytes} for every file in a HOG archive."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:3] != b"DHF":
        raise ValueError(f"{path}: not a HOG file (missing DHF signature)")
    out = {}
    o = 3
    while o + 17 <= len(data):
        name = data[o:o + 13].split(b"\0")[0].decode("latin1")
        size = struct.unpack_from("<I", data, o + 13)[0]
        out[name.lower()] = data[o + 17:o + 17 + size]
        o += 17 + size
    return out


def level_names(files):
    """Level files in play order: level01..levelNN, then secret levels."""
    lv = [n for n in files if n.endswith((".rdl", ".sdl"))]
    return sorted(lv, key=lambda n: (("s" in n[5:6]), n))
