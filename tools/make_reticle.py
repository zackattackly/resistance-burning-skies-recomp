"""Makes recomp/rt/launcher_reticle.h from recomp/assets/launcher_src.png (the user's picture of the carbine launcher crosshair).
The inner black square is cut out, scaled to 256x256 and stored as coverage (0 = see-through, 255 = white line). Needs ffmpeg and numpy."""
import subprocess, numpy as np, os
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
raw = subprocess.run(["ffmpeg", "-v", "error", "-i", os.path.join(root, "recomp/assets/launcher_src.png"), "-vf",
                      "crop=1480:1480:80:80,scale=256:256:flags=lanczos,format=gray", "-f", "rawvideo", "-"], capture_output=True).stdout
a = np.frombuffer(raw, np.uint8).reshape(256, 256).astype(np.float32)
a = np.clip((a - 25) * 255 / (230 - 25), 0, 255).astype(np.uint8)
a[:6, :] = 0; a[-6:, :] = 0; a[:, :6] = 0; a[:, -6:] = 0          # no frame
with open(os.path.join(root, "recomp/rt/launcher_reticle.h"), "w") as f:
    f.write("/* The carbine grenade launcher's crosshair (the user's picture, recomp/assets/launcher_src.png): 256x256 coverage, white lines. Made by tools/make_reticle.py. */\n"
            "static const unsigned char launcher_reticle[256 * 256] = {\n")
    for i in range(0, 65536, 32): f.write(",".join(str(v) for v in a.flat[i:i + 32]) + ",\n")
    f.write("};\n")
