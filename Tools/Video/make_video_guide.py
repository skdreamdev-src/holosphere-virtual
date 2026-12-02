"""Beginner video guide for HOLOSPHERE VIRTUAL (1080p MP4 with narration and burned-in captions).

Three steps (all original material; the voice is the project's bundled Piper voice, see Art/Audio/Voice):
 1. Frames: run the real program in capture mode (writes Saved/HoloSphere/GuideFrames/g*.png, 1920x1080):
      UnrealEditor.exe HoloSphereVirtual.uproject -game -RenderOffscreen -HoloGuideCapture -ResX=1920 -ResY=1080 -ForceRes -windowed
 2. Narration (in the Piper venv used by Tools/Audio/synthesize_narration.py):
      <venv>/Scripts/python -I Tools/Video/make_video_guide.py --tts --model-dir <dir with en_US-mike-medium.onnx>
 3. Video (system Python with Pillow + NumPy, ffmpeg on PATH):
      python -I Tools/Video/make_video_guide.py --render
Output: Saved/HoloSphere/VideoGuide/HOLOSPHERE_Video_Guide.mp4 and .srt. Pointer, highlights, zooms and captions are
drawn here; every screen is a real capture of the program, coordinates are in its 1920x1080 frame.
"""
import argparse
import json
import os
import subprocess
import sys
import wave

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FRAMES = os.path.join(ROOT, "Saved", "HoloSphere", "GuideFrames")
OUT = os.path.join(ROOT, "Saved", "HoloSphere", "VideoGuide")
W, H, FPS = 1920, 1080, 30

# Screen positions in the 1920x1080 capture.
TEMPLATES, RUN, SAVE_AS, ENTER_LAB = (696, 22), (1228, 22), (970, 22), (1664, 22)
TAB_HOLO, TAB_SETTINGS = (674, 60), (302, 803)
ROW_SLIT = (150, 134)
TOPBAR, PARTS, LIBRARY, WORKSPACE = (2, 4, 1916, 41), (4, 72, 364, 239), (4, 252, 367, 782), (386, 48, 1392, 782)
RIGHT, BOTTOM = (1399, 48, 1916, 238), (4, 792, 1916, 905)
RESULT_IMG, VALIDATION = (394, 176, 1276, 536), (390, 90, 664, 112)
DIALOG_ROW, CREATE_SLIT = (640, 415, 1290, 492), (690, 475)
INSPECTOR, SEP_FIELD, SEP_CLICK = (1399, 48, 1916, 640), (1628, 394, 1914, 422), (1700, 408)
HISTORY = (4, 850, 1916, 905)
HOLO_CONTROLS, HOLO_TARGET, GENERATE = (390, 80, 1100, 330), (530, 122), (469, 314)
PHASE_IMG, RECON_IMG = (394, 556, 920, 776), (928, 556, 1380, 776)
SAVE_FIELD = (648, 518, 1270, 545)
LENS_AREA, LENS = (528, 384, 1248, 492), (893, 427)
SETTINGS_LIST = (4, 820, 700, 1075)
HELP, HELP_DIALOG = (1725, 22), (640, 388, 1282, 702)
CAM_RESULT, CAM_INSPECTOR, CAM_DIALOG = (285, 47, 1385, 666), (1020, 77, 1920, 583), (410, 231, 1510, 850)
CAM_LENS, CAM_SETTINGS, CAM_HOLO = (388, 157, 1388, 719), (0, 697, 680, 1080), (287, 329, 1487, 1004)

# Each beat: one spoken line (say), its caption (cap, defaults to say), and what the picture does.
#   img: capture to show (crossfade when it changes) | card: title card | cur: pointer target | click | drag
#   hl: highlight rectangle (outside dimmed) | cam: zoom rectangle or ("push", scale) | keys: key chips | top: caption at top
BEATS = [
    dict(card=("HOLOSPHERE VIRTUAL", "Beginner's video guide"), say="Welcome to Holosphere Virtual. This video shows you, step by step, how to use the program.",
         cap="Welcome to HOLOSPHERE VIRTUAL. This video shows you, step by step, how to use the program."),
    dict(card=("Part 1", "The main screen"), say="Part one. The main screen."),
    dict(img="g01_start", hl=TOPBAR, say="At the top is the toolbar. Here you start, open and save projects, and run calculations."),
    dict(hl=PARTS, say="On the left is the list of parts in your experiment."),
    dict(hl=LIBRARY, say="Below it is the library. Click a plus button to add a part."),
    dict(hl=WORKSPACE, say="In the middle is the workspace, with tabs for the layout, the results, the hologram studio and research."),
    dict(hl=RIGHT, say="On the right, the Inspector shows the settings of the part you select."),
    dict(hl=BOTTOM, top=True, say="At the bottom you find the history of every calculation, and the settings."),
    dict(card=("Part 2", "Your first experiment"), say="Part two. Your first experiment."),
    dict(img="g01_start", cur=TEMPLATES, click=True, say="Click Templates in the toolbar.", cap="Click Templates… in the toolbar."),
    dict(img="g02_templates", cam=CAM_DIALOG, hl=DIALOG_ROW, cur=CREATE_SLIT, click=True,
         say="A list of ready-made experiments opens. Under Double-Slit Interference, click Create."),
    dict(img="g03_slit_layout", hl=PARTS, say="Three parts appear: a green light source, a double slit, and a screen."),
    dict(cur=RUN, click=True, say="Now click Run, or press F 5, to calculate.", cap="Now click Run (F5), or press F5, to calculate."),
    dict(img="g04_results", cam=CAM_RESULT, say="The result appears in the Results tab."),
    dict(cam=CAM_RESULT, hl=RESULT_IMG, say="The bright and dark stripes are an interference pattern. Light from the two slits adds up in some places, and cancels in others."),
    dict(hl=VALIDATION, say="This green line means the result agrees with the textbook formula."),
    dict(cur=ROW_SLIT, click=True, say="Now let's change the experiment. Click Double slit in the list."),
    dict(img="g05_inspector", cam=CAM_INSPECTOR, hl=INSPECTOR, say="Its settings appear in the Inspector on the right."),
    dict(cam=CAM_INSPECTOR, hl=SEP_FIELD, cur=SEP_CLICK, click=True, say="Click the slit separation. Right now it is two hundred and fifty micrometres.",
         cap="Click slit_separation_m. Right now it is 250 µm."),
    dict(img="g06_inspector_changed", cam=CAM_INSPECTOR, hl=SEP_FIELD, say="Type zero point five millimetres, and press Enter.", cap="Type 0.5 mm and press Enter."),
    dict(cur=RUN, click=True, say="Click Run again."),
    dict(img="g07_results_changed", cam=CAM_RESULT, hl=RESULT_IMG, say="The stripes are now closer together, because the slits are farther apart."),
    dict(hl=HISTORY, top=True, say="Both runs are kept in the history. Press A on one, and B on the other, to compare them.",
         cap="Both runs are kept in the history. Press A on one and B on the other to compare them."),
    dict(card=("Part 3", "Holograms and saving"), say="Part three. Holograms, and saving your work."),
    dict(img="g07_results_changed", cur=TAB_HOLO, click=True, say="Click the Hologram Studio tab."),
    dict(img="g08_holo_before", hl=HOLO_CONTROLS, cur=HOLO_TARGET, click=True, say="Choose a picture, for example the wild world with dinosaurs."),
    dict(cur=GENERATE, click=True, say="Then click Generate hologram."),
    dict(img="g09_holo_after", cam=CAM_HOLO, hl=PHASE_IMG, say="On the left is the hologram itself. It looks like noise."),
    dict(cam=CAM_HOLO, hl=RECON_IMG, say="On the right is the picture the computer rebuilds from it: a wild world with dinosaurs."),
    dict(cur=SAVE_AS, click=True, say="To keep your work, click Save As.", cap="To keep your work, click Save As…"),
    dict(img="g10_saveas", hl=SAVE_FIELD, say="Type a name and press Enter. Projects are saved in your Documents folder, under Holosphere Virtual.",
         cap="Type a name and press Enter. Projects go to Documents › HOLOSPHERE VIRTUAL › Projects."),
    dict(img="g11_lens_layout", cam=CAM_LENS, hl=LENS_AREA, say="Another template, Thin-Lens Focusing, shows rays passing a lens and meeting at a sensor."),
    dict(cam=CAM_LENS, cur=LENS, drag=(110, 0), say="In the layout you can drag a part with the mouse, then run again."),
    dict(cur=TAB_SETTINGS, click=True, top=True, say="The Settings tab at the bottom has text size, sound, and the narration voice."),
    dict(img="g12_settings", cam=CAM_SETTINGS, hl=SETTINGS_LIST, top=True, say="For example, make the text bigger with UI scale, or turn the narration voice on or off."),
    dict(card=("Part 4", "The 3D laboratory"), say="Part four. The 3D laboratory."),
    dict(img="g12_settings", cur=ENTER_LAB, click=True, say="Click Enter Laboratory, or press F 2.", cap="Click Enter Laboratory, or press F2."),
    dict(img="g13_lab_vestibule", cam=("push", 0.92), keys=[("W A S D", "walk"), ("Mouse", "look around")],
         say="The same project now stands in a 3D research lab. Walk with W, A, S and D, and look around with the mouse.",
         cap="The same project now stands in a 3D research lab. Walk with W A S D and look around with the mouse."),
    dict(cam=("push", 0.86), keys=[("E", "use / select"), ("Space", "jump to a spot")], say="Press E to use what you look at, and Space to jump to a spot on the floor."),
    dict(img="g14_lab_bench", cam=("push", 0.9), say="This is the optical bench. Your parts stand here at their real size."),
    dict(img="g15_lab_chamber", cam=("push", 0.9), say="In the central chamber, your hologram of the dinosaur world floats inside a glass sphere."),
    dict(img="g16_lab_cinematic", cam=("push", 0.8), keys=[("C", "3D models (cinematic)")], say="Press C for the cinematic view. Now the dinosaur world appears as glowing 3D models, turning slowly in the sphere.",
         cap="Press C for the cinematic view: the dinosaur world appears as glowing 3D models, turning slowly in the sphere."),
    dict(cam=("push", 0.72), say="This 3D view is an illustration of the picture. The calculated data stay the same."),
    dict(img="g17_tour_step1", keys=[("P", "guided tour")], say="The easiest way to learn the lab is the guided tour. Press P, and a voice takes you to every station."),
    dict(img="g18_tour_step2", keys=[("P", "stop the tour"), ("F2", "back to the desktop")], say="Captions are always shown. Press P again to stop, and F 2 to return to the desktop.",
         cap="Captions are always shown. Press P again to stop, and F2 to return to the desktop."),
    dict(img="g19_back_desktop", cur=HELP, click=True, say="Whenever you need help, click Help at the top right, or press F 1.", cap="Whenever you need help, click Help (F1) at the top right."),
    dict(img="g20_help", hl=HELP_DIALOG, say="It opens this video, the illustrated guide, your first experiment, and the 3D dinosaur world, each with one click."),
    dict(card=("Remember", "Templates… to start  ·  Run (F5) to calculate  ·  F2 for the lab  ·  Ctrl+Z to undo  ·  F1 for help"),
         say="That's all you need to start. Templates to begin, Run to calculate, F 2 for the lab, Control Z to undo, and F 1 for help. Enjoy exploring.",
         cap="Templates… to begin, Run (F5) to calculate, F2 for the lab, Ctrl+Z to undo, F1 for help. Enjoy exploring!"),
]
GAP = 0.45  # silence after each line, seconds


def audio_path(i):
    return os.path.join(OUT, "audio", "beat_%02d.wav" % i)


# --- 2. narration -------------------------------------------------------------------------------------------------
def tts(model_dir):
    import numpy as np
    import onnxruntime as ort
    from piper import PiperVoice, SynthesisConfig
    from piper.config import PiperConfig

    onnx = os.path.join(model_dir, "en_US-mike-medium.onnx")
    ort.set_seed(1234)
    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    so.log_severity_level = 3
    session = ort.InferenceSession(onnx, sess_options=so, providers=["CPUExecutionProvider"])
    with open(onnx + ".json", encoding="utf-8") as f:
        voice = PiperVoice(session=session, config=PiperConfig.from_dict(json.load(f)))
    os.makedirs(os.path.join(OUT, "audio"), exist_ok=True)
    syn = SynthesisConfig(length_scale=1.08, normalize_audio=False, volume=1.0)
    for i, b in enumerate(BEATS):
        chunks = list(voice.synthesize(b["say"], syn))
        fs = chunks[0].sample_rate
        x = np.concatenate([np.asarray(c.audio_float_array, dtype=np.float64) for c in chunks])
        env = np.sqrt(np.convolve(x * x, np.ones(int(0.01 * fs)) / int(0.01 * fs), mode="same"))
        on = np.nonzero(env > env.max() * 0.03)[0]
        x = x[max(0, on[0] - int(0.03 * fs)): on[-1] + int(0.06 * fs)]
        rms = np.sqrt(np.mean(x[np.abs(x) > 0.01] ** 2))
        x = x * (10 ** (-18 / 20) / max(rms, 1e-6))
        x = x * min(1.0, 0.89 / max(np.abs(x).max(), 1e-9))
        with wave.open(audio_path(i), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(fs)
            w.writeframes((x * 32767).astype("<i2").tobytes())
        print("beat %02d %.2f s" % (i, len(x) / fs))


# --- 3. video -----------------------------------------------------------------------------------------------------
def render():
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont

    fonts = "C:/Windows/Fonts/"
    f_cap = ImageFont.truetype(fonts + "seguisb.ttf", 40)
    f_key = ImageFont.truetype(fonts + "seguisb.ttf", 34)
    f_keyl = ImageFont.truetype(fonts + "segoeui.ttf", 30)
    f_t1 = ImageFont.truetype(fonts + "segoeuib.ttf", 96)
    f_t2 = ImageFont.truetype(fonts + "segoeui.ttf", 46)
    NAVY, CYAN, AMBER, WHITE = (11, 23, 36), (72, 216, 232), (255, 180, 84), (255, 255, 255)

    # Timeline from the narration lengths.
    pcm, fs, t = [], None, 0.0
    for i, b in enumerate(BEATS):
        with wave.open(audio_path(i), "rb") as w:
            fs = w.getframerate()
            data = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2")
        lead = 0.35 if b.get("click") or b.get("drag") or b.get("card") else 0.15
        b["t0"], b["dur"] = t, lead + len(data) / fs + GAP
        b["lead"] = lead
        pcm += [np.zeros(int(lead * fs), dtype="<i2"), data, np.zeros(int(GAP * fs), dtype="<i2")]
        t += b["dur"]
    total = t
    os.makedirs(OUT, exist_ok=True)
    narration = os.path.join(OUT, "narration.wav")
    with wave.open(narration, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(fs)
        w.writeframes(np.concatenate(pcm).tobytes())

    def stamp(s):
        ms = int(round(s * 1000))
        return "%02d:%02d:%02d,%03d" % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60, ms % 1000)
    with open(os.path.join(OUT, "HOLOSPHERE_Video_Guide.srt"), "w", encoding="utf-8") as f:
        for i, b in enumerate(BEATS):
            f.write("%d\n%s --> %s\n%s\n\n" % (i + 1, stamp(b["t0"]), stamp(b["t0"] + b["dur"] - 0.1), b.get("cap", b["say"])))

    cache = {}

    def base(name):
        if name not in cache:
            cache[name] = Image.open(os.path.join(FRAMES, name + ".png")).convert("RGB").resize((W, H))
        return cache[name]

    def ease(x):
        x = min(1.0, max(0.0, x))
        return x * x * (3 - 2 * x)

    def wrap(text, font, width):
        words, lines, cur = text.split(), [], ""
        for wd in words:
            test = (cur + " " + wd).strip()
            if font.getlength(test) <= width or not cur:
                cur = test
            else:
                lines.append(cur)
                cur = wd
        return lines + [cur]

    def card_image(title, sub):
        im = Image.new("RGB", (W, H), NAVY)
        d = ImageDraw.Draw(im)
        for k in range(14):  # faint fringe pattern: the double-slit stripes, the guide's first experiment
            x = 160 + k * 120
            d.rectangle((x, 0, x + 44, H), fill=(14, 31, 47))
        tw = d.textlength(title, font=f_t1)
        d.text(((W - tw) / 2, 390), title, font=f_t1, fill=WHITE)
        lines = wrap(sub, f_t2, 1500)
        for j, ln in enumerate(lines):
            lw = d.textlength(ln, font=f_t2)
            d.text(((W - lw) / 2, 540 + j * 62), ln, font=f_t2, fill=CYAN)
        return im

    def caption_layer(text, top):
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        lines = wrap(text, f_cap, 1640)
        h = 34 + 54 * len(lines)
        y0 = 70 if top else H - 60 - h
        d.rounded_rectangle((120, y0, W - 120, y0 + h), radius=16, fill=(8, 16, 26, 225))
        for j, ln in enumerate(lines):
            lw = d.textlength(ln, font=f_cap)
            d.text(((W - lw) / 2, y0 + 14 + j * 54), ln, font=f_cap, fill=WHITE)
        return layer

    def keys_layer(keys):
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        y = 110
        for k, label in keys:
            kw = d.textlength(k, font=f_key) + 36
            lw = d.textlength(label, font=f_keyl)
            d.rounded_rectangle((60, y, 60 + kw + lw + 40, y + 64), radius=14, fill=(8, 16, 26, 210))
            d.rounded_rectangle((70, y + 8, 70 + kw, y + 56), radius=9, fill=AMBER)
            d.text((88, y + 10), k, font=f_key, fill=NAVY)
            d.text((70 + kw + 18, y + 14), label, font=f_keyl, fill=WHITE)
            y += 78
        return layer

    def dimmed(img, rect):
        key = (id(img), rect)
        if key not in cache:
            dark = Image.blend(img, Image.new("RGB", (W, H), (0, 0, 0)), 0.55)
            dark.paste(img.crop(rect), rect[:2])
            cache[key] = dark
        return cache[key]

    def cursor(d, x, y, pressed):
        s = 1.5
        pts = [(0, 0), (0, 26), (7, 20), (12, 31), (16, 29), (11, 18), (20, 18)]
        poly = [(x + px * s, y + py * s) for px, py in pts]
        d.polygon(poly, fill=WHITE, outline=(0, 0, 0))
        d.line(poly + [poly[0]], fill=(0, 0, 0), width=2)
        if pressed:
            d.ellipse((x - 9, y - 9, x + 9, y + 9), outline=AMBER, width=4)

    # Static per-beat layers.
    state_img, state_name, cam_prev, cur_pos = None, "", (0, 0, W, H), (W * 0.55, H * 0.6)
    for b in BEATS:
        if "card" in b:
            b["_img"], b["_name"] = card_image(*b["card"]), "card"
        else:
            if "img" in b:
                state_img, state_name = base(b["img"]), b["img"]
            b["_img"], b["_name"] = state_img, state_name
        b["_cap"] = caption_layer(b.get("cap", b["say"]), b.get("top", False))
        b["_keys"] = keys_layer(b["keys"]) if b.get("keys") else None
        cam = b.get("cam")
        if cam is None or "card" in b:
            target = (0, 0, W, H)
        elif cam[0] == "push":
            s = cam[1]
            target = (W * (1 - s) / 2, H * (1 - s) / 2, W * (1 + s) / 2, H * (1 + s) / 2)
        else:
            target = cam
        b["_cam0"] = (0, 0, W, H) if cam and cam[0] == "push" else cam_prev
        b["_cam1"] = target
        cam_prev = target if not (cam and cam[0] == "push") else (0, 0, W, H)
        b["_cur0"] = cur_pos
        if b.get("cur"):
            cur_pos = b["cur"] if not b.get("drag") else (b["cur"][0] + b["drag"][0], b["cur"][1] + b["drag"][1])
        b["_cur1"] = cur_pos

    out_mp4 = os.path.join(OUT, "HOLOSPHERE_Video_Guide.mp4")
    ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "%dx%d" % (W, H), "-r", str(FPS), "-i", "-",
                           "-i", narration, "-c:v", "libx264", "-preset", "medium", "-crf", "24", "-pix_fmt", "yuv420p", "-tune", "stillimage",
                           "-c:a", "aac", "-b:a", "128k", "-ar", "48000", "-movflags", "+faststart", "-shortest", out_mp4], stdin=subprocess.PIPE)
    n_frames = int(total * FPS)
    bi = 0
    for fi in range(n_frames):
        t = fi / FPS
        while bi + 1 < len(BEATS) and t >= BEATS[bi + 1]["t0"]:
            bi += 1
        b = BEATS[bi]
        lt = t - b["t0"]
        img = b["_img"]
        is_card = "card" in b
        if not is_card and b.get("hl"):
            a = ease((lt - 0.1) / 0.35)
            frame = Image.blend(img, dimmed(img, b["hl"]), a) if a < 1 else dimmed(img, b["hl"]).copy()
        else:
            frame = img.copy()
        d = ImageDraw.Draw(frame)
        if not is_card and b.get("hl"):
            x0, y0, x1, y1 = b["hl"]
            d.rounded_rectangle((x0 - 3, y0 - 3, x1 + 3, y1 + 3), radius=8, outline=CYAN, width=4)
        show_cursor = not is_card and b["_name"] < "g13"  # pointer on the desktop screens, not in the 3D lab
        if show_cursor:
            (cx0, cy0), (cx1, cy1) = b["_cur0"], b["_cur1"]
            pressed = False
            if b.get("drag"):
                gx, gy = b["cur"]
                m = ease((lt - 0.1) / 0.7)
                px, py = cx0 + (gx - cx0) * m, cy0 + (gy - cy0) * m
                dm = ease((lt - 1.0) / 1.0)
                pressed = 0.9 < lt < 2.2
                px, py = px + b["drag"][0] * dm, py + b["drag"][1] * dm
                if pressed:
                    d.line((gx, gy, px, py), fill=AMBER, width=3)
            else:
                m = ease((lt - 0.05) / 0.75)
                px, py = cx0 + (cx1 - cx0) * m, cy0 + (cy1 - cy0) * m
            if b.get("click"):
                ct = lt - 0.85
                if 0 <= ct <= 0.5:
                    r = 8 + 40 * ct / 0.5
                    d.ellipse((cx1 - r, cy1 - r, cx1 + r, cy1 + r), outline=AMBER, width=max(1, int(6 * (1 - ct / 0.5)) + 1))
                pressed = 0.8 <= lt <= 1.0
            cursor(d, px, py, pressed)
        # Camera.
        c0, c1 = b["_cam0"], b["_cam1"]
        if b.get("cam") and b["cam"][0] == "push":
            m = min(1.0, lt / max(b["dur"], 0.1))
        else:
            m = ease(lt / 0.9)
        cam = tuple(c0[k] + (c1[k] - c0[k]) * m for k in range(4))
        if cam != (0, 0, W, H):
            frame = frame.crop(tuple(int(round(v)) for v in cam)).resize((W, H), Image.BILINEAR)
        # Crossfade from the previous picture when the screen changes.
        if lt < 0.35 and bi > 0 and BEATS[bi - 1]["_img"] is not b["_img"] and BEATS[bi - 1].get("_last") is not None:
            frame = Image.blend(BEATS[bi - 1]["_last"], frame, ease(lt / 0.35))
        frame = frame.convert("RGBA")
        if b["_keys"] is not None:
            frame.alpha_composite(b["_keys"])
        frame.alpha_composite(b["_cap"])
        frame = frame.convert("RGB")
        if bi + 1 < len(BEATS) and (fi + 1) / FPS >= BEATS[bi + 1]["t0"]:
            b["_last"] = frame  # last frame of this beat, the start of the next crossfade
        ff.stdin.write(frame.tobytes())
        if fi % 300 == 0:
            print("frame %d / %d" % (fi, n_frames), flush=True)
    ff.stdin.close()
    ff.wait()
    print("wrote %s (%.1f s, %d frames)" % (out_mp4, total, n_frames))
    return ff.returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tts", action="store_true")
    ap.add_argument("--model-dir")
    ap.add_argument("--render", action="store_true")
    a = ap.parse_args()
    if a.tts:
        tts(a.model_dir)
    if a.render:
        sys.exit(render())


if __name__ == "__main__":
    main()
