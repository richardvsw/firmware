#!/usr/bin/env python3
"""Plays voice notes of the Meshtastic Android fork (MVX1) on the CardputerZero speaker, from MQTT and LoRa. Receive only.

Runs next to meshtasticd while the app is open. It has its own MQTT connection with the broker, topic root, channel and
node number taken from the node's saved settings. It never publishes and never uses meshtasticd's TCP API.
Format: nhanifah/Meshtastic-Android, tag fork-v29323002, feature/voice/ (same decoder as the meshBot test listener).

It also records: the screen app writes commands to /tmp/riv_voice/command (record, send, cancel, play [note]) and the
recording goes out only after "send". Every note, received or sent, is reported to the screen as a small file in
/tmp/riv_voice/notes; the screen shows it as a bubble in its chat. The same details are kept beside the recording
(name.note), so the screen puts the bubbles back after a restart. Over MQTT it publishes the note itself; for LoRa it lays the radio packets into
/tmp/riv_voice/tx and the screen app sends them.

usage: voice_rx.py PREFS_DIR OUTPUT_DIR        listen
       voice_rx.py PREFS_DIR OUTPUT_DIR --test  offline self test: no network, plays a test tone
"""
import ctypes
import hashlib
import hmac
import logging
import math
import os
import struct
import subprocess
import sys
import threading
import time
import wave

from cryptography.hazmat.primitives.ciphers.aead import AESGCM

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib"))

DEFAULT_PSK = bytes.fromhex("d4f1bb3a20290759f0bcffabcf4e6901")  # the published Meshtastic default key ("AQ==")
PRESETS = {0: "LongFast", 1: "LongSlow", 3: "MediumSlow", 4: "MediumFast", 5: "ShortSlow", 6: "ShortFast",
           7: "LongModerate", 8: "ShortTurbo", 9: "LongTurbo"}
# wire id -> (codec2 library mode, bytes per frame)
CODECS = {1: (8, 4), 2: (5, 6), 3: (4, 7), 4: (3, 7), 5: (2, 8), 6: (1, 6), 7: (0, 8)}
NOTE_CHUNK, NOTE_WHOLE, LIVE_FRAMES, LIVE_END, NOTE_ABORT = 1, 2, 3, 4, 5
MAX_CLIP, MAX_PENDING, KEEP_FILES = 64 * 1024, 16, 50
SPOOL = "/tmp/riv_voice"  # LoRa voice packets, written by the screen app (RiV_mui_extras)
log = logging.getLogger("voice")


# ---- the node's saved settings (protobuf), read without extra libraries ---------------------------------------------------
def fields(buf):
    def varint(i):
        n = shift = 0
        while True:
            c = buf[i]
            i += 1
            n |= (c & 127) << shift
            shift += 7
            if c < 128:
                return n, i

    i = 0
    while i < len(buf):
        key, i = varint(i)
        number, wire = key >> 3, key & 7
        if wire == 0:
            value, i = varint(i)
        elif wire == 2:
            size, i = varint(i)
            value, i = buf[i:i + size], i + size
        elif wire in (1, 5):
            size = 8 if wire == 1 else 4
            value, i = buf[i:i + size], i + size
        else:
            return
        yield number, value


def first(buf, number, default=b""):
    return next((v for n, v in fields(buf) if n == number), default)


def expand_psk(psk):
    if len(psk) == 1:
        if psk[0] == 0:
            return b""
        return DEFAULT_PSK[:-1] + bytes([(DEFAULT_PSK[-1] + psk[0] - 1) & 255])
    return psk


def load_settings(prefs):
    read = lambda name: open(os.path.join(prefs, name), "rb").read()
    mqtt = first(read("module.proto"), 1)
    lora = first(read("config.proto"), 6)
    preset_name = PRESETS.get(first(lora, 2, 0), "LongFast")
    channels = []
    for number, value in fields(read("channels.proto")):
        if number != 1:
            continue
        if not first(value, 3, 0):  # role 0 = disabled; it keeps its place, the list is indexed by slot number
            channels.append(("", b"", 0))
            continue
        settings = first(value, 2)
        channels.append((first(settings, 3).decode(errors="replace") or preset_name,
                         expand_psk(first(settings, 2)), first(value, 3, 0)))
    node = None
    my_info = os.path.join(prefs, "device.proto")
    if os.path.exists(my_info):
        node = first(first(read("device.proto"), 2), 1, None)  # DeviceState.my_node.my_node_num
    address = first(mqtt, 2).decode() or "mqtt.meshtastic.org"
    host, _, port = address.partition(":")
    return dict(host=host, port=int(port or 1883), user=first(mqtt, 3).decode(), password=first(mqtt, 4).decode(),
                root=first(mqtt, 8).decode() or "msh", tls=bool(first(mqtt, 7, 0)), channels=channels, node=node)


# ---- format ---------------------------------------------------------------------------------------------------------------
def derive_key(psk):
    prk = hmac.new(b"meshtastic-voice-v1", psk, hashlib.sha256).digest()
    return hmac.new(prk, b"channel:\x01", hashlib.sha256).digest()


def topic_map(cfg, node):
    """topic -> (label, key). Direct messages use the primary channel's key."""
    root = cfg["root"].rstrip("/")
    out = {}
    for name, psk, role in cfg["channels"]:
        if not psk:
            continue
        channel_id = hashlib.sha256(b"meshtastic-voice-topic" + name.encode() + psk).hexdigest()[:16]
        out["%s/voice/1/c/%s" % (root, channel_id)] = (name, derive_key(psk))
        if role == 1 and node:
            out["%s/voice/1/d/!%08x" % (root, node)] = ("dm", derive_key(psk))
    return out


def parse_wire(plain):
    """The MVX1 packet itself, as it is sent over LoRa and (encrypted) over MQTT."""
    if plain[:4] != b"MVX1" or len(plain) < 19:
        return None
    ptype, flags, codec, origin, stream, seq, total = struct.unpack(">BBBIIHH", plain[4:19])
    frames = plain[19:]
    if codec not in CODECS or len(frames) % CODECS[codec][1]:
        return None
    return dict(type=ptype, codec=codec, origin=origin, stream=stream, seq=seq, total=total, frames=frames)


def read_spool(cfg, collector, directory=SPOOL):
    """Take the LoRa packets that arrived: channel broadcasts and messages to this node."""
    try:
        names = sorted(n for n in os.listdir(directory) if n.endswith(".mvx"))
    except OSError:
        return []
    ready = []
    for name in names:
        path = os.path.join(directory, name)
        try:
            with open(path, "rb") as f:
                blob = f.read(1024)
            os.remove(path)
        except OSError:
            continue
        if len(blob) < 12:
            continue
        sender, to, channel = struct.unpack("<III", blob[:12])
        packet = parse_wire(blob[12:])
        # also by origin: another device may put this node's own note back on the radio (forwarded from MQTT)
        if not packet or cfg["node"] in (sender, packet["origin"]):
            continue
        if to == 0xFFFFFFFF:
            label = cfg["channels"][channel][0] if channel < len(cfg["channels"]) else "channel%d" % channel
        elif to == cfg["node"]:
            label = "dm"
        else:
            continue
        done = collector.accept(label, packet)
        if done:
            ready.append(done)
    return ready


def open_packet(key, topic, payload):
    if not 12 + 16 + 19 <= len(payload) <= MAX_CLIP + 64:
        return None
    try:
        plain = AESGCM(key).decrypt(payload[:12], payload[12:], topic.encode())
    except Exception:
        return None
    return parse_wire(plain)


def codec2():
    lib = ctypes.CDLL("libcodec2.so.1.2")
    lib.codec2_create.restype = ctypes.c_void_p
    for name in ("codec2_destroy", "codec2_samples_per_frame", "codec2_decode", "codec2_encode"):
        getattr(lib, name).argtypes = [ctypes.c_void_p] + ([ctypes.c_void_p] * 2 if name.endswith("code") else [])
    return lib


def decode(codec, frames):
    mode, size = CODECS[codec]
    lib = codec2()
    state = lib.codec2_create(mode)
    try:
        samples = lib.codec2_samples_per_frame(state)
        pcm = bytearray()
        for i in range(0, len(frames), size):
            out = (ctypes.c_short * samples)()
            lib.codec2_decode(state, out, ctypes.c_char_p(bytes(frames[i:i + size])))
            pcm += bytes(out)
        return bytes(pcm)
    finally:
        lib.codec2_destroy(state)


def write_wav(path, pcm):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(8000)
        w.writeframes(pcm)


def prune(directory):
    for old in sorted(f for f in os.listdir(directory) if f.endswith(".wav"))[:-KEEP_FILES]:
        os.remove(os.path.join(directory, old))
        if os.path.exists(os.path.join(directory, old[:-4] + ".note")):
            os.remove(os.path.join(directory, old[:-4] + ".note"))


class Collector:
    def __init__(self, out_dir, cfg=None):
        self.out, self.lock, self.pending, self.done = out_dir, threading.Lock(), {}, {}
        self.cfg = cfg
        os.makedirs(out_dir, exist_ok=True)

    def _finish(self, key, note):
        self.pending.pop(key, None)
        self.done[key] = time.time()
        return key, note["codec"], b"".join(note["parts"][i] for i in sorted(note["parts"]))

    def accept(self, label, p):
        key, now = (label, p["origin"], p["stream"]), time.time()
        with self.lock:
            if key in self.done:
                return None
            if p["type"] == NOTE_WHOLE:
                return self._finish(key, {"codec": p["codec"], "parts": {0: p["frames"]}})
            if p["type"] == NOTE_ABORT:
                self.pending.pop(key, None)
                self.done[key] = now
                return None
            if p["type"] not in (NOTE_CHUNK, LIVE_FRAMES, LIVE_END):
                return None
            note = self.pending.get(key)
            if note is None:
                if p["type"] == LIVE_END:
                    return None
                if len(self.pending) >= MAX_PENDING:
                    self.pending.pop(next(iter(self.pending)))
                note = self.pending[key] = {"codec": p["codec"], "parts": {}, "bytes": 0, "at": now,
                                            "live": p["type"] == LIVE_FRAMES}
            note["at"] = now
            if p["frames"] and p["seq"] not in note["parts"] and note["bytes"] + len(p["frames"]) <= MAX_CLIP:
                note["parts"][p["seq"]] = p["frames"]
                note["bytes"] += len(p["frames"])
            if p["type"] == LIVE_END or (p["type"] == NOTE_CHUNK and 0 < p["total"] == len(note["parts"])):
                return self._finish(key, note)
            return None

    def expire(self):
        """Notes that stopped arriving: live talk after 8 s, a chunked note after 120 s."""
        now, out = time.time(), []
        with self.lock:
            for key, note in list(self.pending.items()):
                if now - note["at"] >= (8 if note["live"] else 120):
                    out.append(self._finish(key, note))
            for key, at in list(self.done.items()):
                if now - at > 3600:
                    del self.done[key]
        return out

    def save_and_play(self, key, codec, frames):
        if not frames:
            return None
        label, origin, stream = key
        tail = "_%s_%08x_%08x.wav" % ("".join(c for c in label if c.isalnum()), origin, stream)
        if any(f.endswith(tail) for f in os.listdir(self.out)):
            return None  # sent again by the broker
        pcm = decode(codec, frames)
        path = os.path.join(self.out, time.strftime("%Y%m%d-%H%M%S") + tail)
        write_wav(path, pcm)
        log.info("voice note on %s from !%08x, %.1f s", label, origin, len(pcm) / 16000)
        prune(self.out)
        if self.cfg:
            chan, peer = chat_of(self.cfg, label, origin)
            BOARD.add(os.path.basename(path)[:-4], pcm, chan, peer, origin, False)
        if settings()["autoplay"] == "1":
            PLAYER.start(path)
        return path


class Board:
    """What the screen knows about each note. A note file is written whole on every change; the screen reads and
    removes it."""

    def __init__(self, directory=None):
        self.directory, self.notes, self.lock = directory, {}, threading.RLock()
        self.keep = None  # the folder of the recordings: the details stay there too

    def load(self, folder):
        """The notes kept from earlier runs, so that playing one is still reported to the screen."""
        self.keep = folder
        for name in os.listdir(folder) if os.path.isdir(folder) else []:
            if name.endswith(".note") and os.path.isfile(os.path.join(folder, name[:-5] + ".wav")):
                try:
                    with open(os.path.join(folder, name)) as f:
                        note = dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
                except OSError:
                    continue
                note["playing"] = 0
                if note.get("tone") == "busy":  # the app closed before the end was known
                    note["tone"], note["state"] = "ok", ""
                self.notes[name[:-5]] = note

    def put(self, note_id, **changes):
        with self.lock:
            note = self.notes.setdefault(note_id, {"playing": 0, "state": "", "tone": "ok"})
            note.update(changes)
            text = "".join("%s=%s\n" % (k, note[k]) for k in sorted(note))
            write_atomic(os.path.join(self.directory or BASE_DIR + "/notes", note_id + ".note"), text.encode())
            if self.keep and os.path.isfile(os.path.join(self.keep, note_id + ".wav")):
                try:
                    with open(os.path.join(self.keep, note_id + ".note"), "w") as f:
                        f.write(text)
                except OSError as e:
                    log.warning("could not keep the note details: %s", e)

    def add(self, note_id, pcm, chan, peer, sender, out, **more):
        self.put(note_id, chan=chan, peer=peer, sender=sender, out=int(out), time=time.strftime("%H:%M"),
                 at=int(time.time()), ms=len(pcm) // 16, wave=waveform(pcm), **more)

    def known(self, note_id):
        return note_id in self.notes


def waveform(pcm, bars=18):
    """18 digits 0-9: how loud each part of the note is."""
    count = len(pcm) // 2
    samples = struct.unpack("<%dh" % count, pcm[:count * 2])
    step = max(count // bars, 1)
    peaks = [max((abs(v) for v in samples[i * step:(i + 1) * step]), default=0) for i in range(bars)]
    top = max(peaks) or 1
    return "".join(str(min(9, p * 9 // top)) for p in peaks)


class Player:
    def __init__(self, board):
        self.board, self.lock, self.proc, self.note = board, threading.Lock(), None, None

    def stop(self):
        with self.lock:
            proc, note, self.proc, self.note = self.proc, self.note, None, None
        if proc and proc.poll() is None:
            proc.kill()
        if note and self.board.known(note):
            self.board.put(note, playing=0)

    def start(self, path):
        self.stop()
        note = os.path.basename(path)[:-4]
        for command in (["pw-play", path], ["aplay", "-q", path]):
            try:
                proc = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except OSError:
                continue
            with self.lock:
                self.proc, self.note = proc, note
            if self.board.known(note):
                self.board.put(note, playing=1)
            threading.Thread(target=self.wait, args=(proc,), daemon=True).start()
            return True
        log.warning("could not play %s", os.path.basename(path))
        return False

    def wait(self, proc):
        try:
            proc.wait(timeout=300)
        except subprocess.TimeoutExpired:
            proc.kill()
        with self.lock:
            mine = self.proc is proc
        if mine:
            self.stop()

    def toggle(self, path):
        if self.note == os.path.basename(path)[:-4]:
            self.stop()
        else:
            self.start(path)


BOARD = Board()
PLAYER = Player(BOARD)


def chat_of(cfg, label, origin):
    """(channel slot, other node) of the chat a received note belongs to; -1 and the sender for a direct one."""
    if label == "dm":
        return -1, origin
    slot = next((i for i, c in enumerate(cfg["channels"]) if c[2] and c[0] == label), None)
    if slot is None and label.startswith("channel"):
        slot = int(label[7:])
    return (slot if slot is not None else 0), 0


def play(path):
    for player in (["pw-play", path], ["aplay", "-q", path]):
        try:
            if subprocess.run(player, timeout=300, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
                return True
        except (OSError, subprocess.TimeoutExpired):
            pass
    log.warning("could not play %s", os.path.basename(path))
    return False


# ---- settings (written by the screen app), recording and sending ---------------------------------------------------------
BASE_DIR = "/tmp/riv_voice"
COMMAND, STATUS, TX_DIR = BASE_DIR + "/command", BASE_DIR + "/status", BASE_DIR + "/tx"
# an installed app keeps the settings outside its own folder, which an update replaces
SETTINGS = os.environ.get("RIV_VOICE_SETTINGS") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "settings.cfg")
DEFAULTS = {"autoplay": "1", "quality": "1300", "longest": "30", "route": "auto", "relay": "0"}
QUALITY_ID = {"700C": 1, "1200": 2, "1300": 3, "1400": 4, "1600": 5, "2400": 6, "3200": 7}
LORA_PAYLOAD, LORA_MAX_PACKETS, LORA_GAP = 216 - 19, 10, 4.0  # a longer note would hold the shared channel too long


def settings():
    out = dict(DEFAULTS)
    try:
        with open(SETTINGS) as f:
            for line in f:
                key, _, value = line.strip().partition("=")
                if key in out and value:
                    out[key] = value
    except OSError:
        pass
    return out


def write_atomic(path, data):
    os.makedirs(os.path.dirname(path), mode=0o700, exist_ok=True)
    with open(path + ".tmp", "wb") as f:
        f.write(data)
    os.rename(path + ".tmp", path)


def say(text, ends_recording=False):
    write_atomic(STATUS, (("!" if ends_recording else "") + text).encode())


def encode(codec, pcm):
    mode, size = CODECS[codec]
    lib = codec2()
    state = lib.codec2_create(mode)
    try:
        samples = lib.codec2_samples_per_frame(state)
        frames = bytearray()
        for i in range(0, len(pcm) - samples * 2 + 1, samples * 2):
            block = (ctypes.c_short * samples).from_buffer_copy(pcm[i:i + samples * 2])
            bits = ctypes.create_string_buffer(size)
            lib.codec2_encode(state, bits, block)
            frames += bits.raw[:size]
        return bytes(frames)
    finally:
        lib.codec2_destroy(state)


def wire_packet(ptype, last, codec, origin, stream, seq, total, frames):
    return b"MVX1" + struct.pack(">BBBIIHH", ptype, int(last), codec, origin, stream, seq, total) + frames


def lora_packets(codec, origin, stream, frames):
    size = CODECS[codec][1]
    step = LORA_PAYLOAD // size * size
    parts = [frames[i:i + step] for i in range(0, len(frames), step)]
    return [wire_packet(NOTE_CHUNK, n == len(parts) - 1, codec, origin, stream, n, len(parts), p)
            for n, p in enumerate(parts)]


def mqtt_target(cfg, to, channel):
    """(topic, key) for a channel broadcast or a direct message; None when there is nothing to encrypt with."""
    root = cfg["root"].rstrip("/")
    primary = next((c for c in cfg["channels"] if c[2] == 1), None)
    if to != 0xFFFFFFFF:
        return ("%s/voice/1/d/!%08x" % (root, to), derive_key(primary[1])) if primary and primary[1] else None
    if channel >= len(cfg["channels"]) or not cfg["channels"][channel][1]:
        return None
    name, psk, _ = cfg["channels"][channel]
    channel_id = hashlib.sha256(b"meshtastic-voice-topic" + name.encode() + psk).hexdigest()[:16]
    return "%s/voice/1/c/%s" % (root, channel_id), derive_key(psk)


class Recorder:
    def __init__(self, cfg, mqtt_client, out_dir=None):
        self.cfg, self.client = cfg, mqtt_client  # mqtt_client: a function that returns the client or None
        self.out, self.note = out_dir, None
        self.proc = None
        self.path = BASE_DIR + "/recording.wav"
        self.to = self.channel = 0
        self.started = self.shown = 0
        self.limit = 30

    def start(self, to, channel):
        self.cancel()
        self.to, self.channel = to, channel
        self.limit = min(max(int(settings()["longest"]), 5), 30)
        os.makedirs(BASE_DIR, mode=0o700, exist_ok=True)
        for command in (["pw-record", "--rate", "8000", "--channels", "1", "--format", "s16", self.path],
                        ["arecord", "-q", "-f", "S16_LE", "-r", "8000", "-c", "1", self.path]):
            try:
                self.proc = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                break
            except OSError:
                self.proc = None
        if not self.proc:
            say("No recording program found", True)
            return
        self.started, self.shown = time.time(), -1

    def stop(self):
        if self.proc and self.proc.poll() is None:
            self.proc.send_signal(2)  # SIGINT lets the recorder finish the file
            try:
                self.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.proc.kill()

    def cancel(self):
        self.stop()
        self.proc = None
        if os.path.exists(self.path):
            os.remove(self.path)

    def tick(self):
        if not self.proc:
            return
        elapsed = time.time() - self.started
        if self.proc.poll() is not None and elapsed < self.limit:
            self.proc = None
            say("The microphone could not be opened", True)
            return
        if elapsed >= self.limit:
            self.stop()  # keep the file: nothing is sent until Enter
            text = "MAX %d s    Enter send    Esc delete" % self.limit
            mark = -2
        else:
            text = "REC %d/%d s    Enter send    Esc delete" % (elapsed, self.limit)
            mark = int(elapsed)
        if mark != self.shown:
            self.shown = mark
            say(text)

    def read_pcm(self):
        with open(self.path, "rb") as f:
            data = f.read()
        at = data.find(b"data")
        pcm = data[at + 8:] if data[:4] == b"RIFF" and at > 0 else data
        return pcm[:self.limit * 16000]

    def send(self):
        if not self.proc:
            say("Nothing was recorded", True)
            return
        self.stop()
        self.proc = None
        self.note = None
        try:
            message = self.deliver(self.read_pcm())
        except Exception as e:
            log.warning("voice send failed: %s", e)
            message = "Voice note NOT sent: %s" % e
            self.mark("Not sent", "bad")
        finally:
            if os.path.exists(self.path):
                os.remove(self.path)
        say(message, True)

    def keep(self, pcm, origin, stream):
        """The own note stays as a file too, with its bubble."""
        if not self.out:
            return
        name = time.strftime("%Y%m%d-%H%M%S") + "_out_%08x_%08x" % (origin, stream)
        write_wav(os.path.join(self.out, name + ".wav"), pcm)
        prune(self.out)
        broadcast = self.to == 0xFFFFFFFF
        self.note = name
        BOARD.add(name, pcm, self.channel if broadcast else -1, 0 if broadcast else self.to, origin, True,
                  state="Sending...", tone="busy")

    def mark(self, state, tone, note=None):
        note = note or self.note
        if note and BOARD.known(note):
            BOARD.put(note, state=state, tone=tone)

    def deliver(self, pcm):
        if len(pcm) < 8000:  # under half a second
            return "Too short, not sent"
        if not any(pcm):  # a working microphone always has some noise: the sound system is stuck, not the room quiet
            log.warning("the recording is completely silent; restarting the Cardputer's sound service or a reboot helps")
            return "NOT sent: the microphone gave only silence"
        if not self.cfg["node"]:
            return "Not sent: the node number is unknown"
        option = settings()
        codec = QUALITY_ID.get(option["quality"], 3)
        frames = encode(codec, pcm)
        origin, stream = self.cfg["node"], struct.unpack(">I", os.urandom(4))[0]
        self.keep(pcm, origin, stream)
        route = option["route"]
        client = self.client()
        online = client is not None and client.is_connected()
        target = mqtt_target(self.cfg, self.to, self.channel)
        if route in ("auto", "mqtt") and online and target:
            topic, key = target
            nonce = os.urandom(12)
            plain = wire_packet(NOTE_WHOLE, True, codec, origin, stream, 0, 1, frames)
            info = client.publish(topic, nonce + AESGCM(key).encrypt(nonce, plain, topic.encode()), qos=1, retain=False)
            info.wait_for_publish(timeout=10)
            if info.is_published():
                self.mark("sent: MQTT", "ok")
                return "Voice note sent over MQTT"
            if route == "mqtt":
                self.mark("Not sent: no reply", "bad")
                return "NOT sent: the MQTT server did not confirm"
        elif route == "mqtt":
            self.mark("Not sent: no MQTT", "bad")
            return "NOT sent: MQTT is not connected"
        packets = lora_packets(codec, origin, stream, frames)
        if len(packets) > LORA_MAX_PACKETS:
            self.mark("Not sent: too long", "bad")
            return "NOT sent: too long for LoRa (%d packets, at most %d)" % (len(packets), LORA_MAX_PACKETS)
        self.mark("Sending 0/%d" % len(packets), "busy")
        threading.Thread(target=self.feed_radio, args=(packets, option["relay"] == "1", self.note), daemon=True).start()
        return "Sending %d LoRa packets, about %d s" % (len(packets), len(packets) * LORA_GAP)

    def feed_radio(self, packets, relay, note=None):
        head = struct.pack("<III", self.to, self.channel, int(relay))
        stamp = int(time.time())
        for n, packet in enumerate(packets):
            if n:
                time.sleep(LORA_GAP)
            write_atomic("%s/%d-%03d.pkt" % (TX_DIR, stamp, n), head + packet)
            self.mark("Sending %d/%d" % (n + 1, len(packets)), "busy", note)
        time.sleep(1.5)
        self.mark("sent: LoRa", "ok", note)
        say("Voice note handed to the radio (%d packets)" % len(packets))


def read_command():
    try:
        with open(COMMAND) as f:
            words = f.read().split()
        os.remove(COMMAND)
        return words
    except OSError:
        return []


def play_last(out_dir):
    notes = sorted(f for f in os.listdir(out_dir) if f.endswith(".wav"))
    if not notes:
        say("No voice note yet")
        return
    say("Playing the last voice note")
    PLAYER.start(os.path.join(out_dir, notes[-1]))


def run_command(words, recorder, out_dir):
    if not words:
        return
    if words[0] == "record" and len(words) == 3:
        recorder.start(int(words[1]), int(words[2]))
    elif words[0] == "send":
        recorder.send()
    elif words[0] == "cancel":
        recorder.cancel()
    elif words[0] == "play" and len(words) == 2:  # Enter on a bubble: play it, or stop it when it is playing
        path = os.path.join(out_dir, os.path.basename(words[1]) + ".wav")
        if os.path.isfile(path):
            PLAYER.toggle(path)
        else:
            say("That voice note is no longer saved")
    elif words[0] == "play":
        play_last(out_dir)


def self_test(cfg, out_dir):
    """Encode a tone, wrap it like the app does, decrypt, reassemble, decode and play it. No network."""
    BOARD.directory = os.path.join(out_dir, "test-notes")  # not where the screen looks
    topics = topic_map(cfg, cfg["node"] or 1)
    topic, (label, key) = next(iter(topics.items()))
    lib = codec2()
    state = lib.codec2_create(4)
    n = lib.codec2_samples_per_frame(state)
    frames = bytearray()
    for f in range(25):  # one second
        samples = (ctypes.c_short * n)(*[int(8000 * math.sin(2 * math.pi * (440 if f < 12 else 660) * (f * n + i) / 8000))
                                         for i in range(n)])
        bits = ctypes.create_string_buffer(7)
        lib.codec2_encode(state, bits, samples)
        frames += bits.raw
    lib.codec2_destroy(state)
    plain = b"MVX1" + struct.pack(">BBBIIHH", NOTE_WHOLE, 1, 3, 0x1234, int(time.time()), 0, 1) + bytes(frames)
    nonce = os.urandom(12)
    payload = nonce + AESGCM(key).encrypt(nonce, plain, topic.encode())
    packet = open_packet(key, topic, payload)
    assert packet, "decrypt failed"
    collector = Collector(out_dir)
    path = collector.save_and_play(*collector.accept(label, packet))
    assert path and os.path.getsize(path) == 16044, "wrong length"
    print("self test ok: %d topics, %s" % (len(topics), os.path.basename(path)))
    os.remove(path)
    spool = os.path.join(out_dir, "spool")
    os.makedirs(spool, exist_ok=True)
    stream = int(time.time()) + 1
    parts = [bytes(frames[:98]), bytes(frames[98:])]
    for seq in (1, 0):  # out of order, as a mesh may deliver them
        wire = b"MVX1" + struct.pack(">BBBIIHH", NOTE_CHUNK, int(seq == 1), 3, 0x5678, stream, seq, 2) + parts[seq]
        with open(os.path.join(spool, "%d.mvx" % seq), "wb") as f:
            f.write(struct.pack("<III", 0x5678, 0xFFFFFFFF, 0) + wire)
        got = read_spool(cfg, collector, spool)
    assert len(got) == 1, "LoRa chunks not joined"
    path = collector.save_and_play(*got[0])
    assert path and os.path.getsize(path) == 16044, "wrong LoRa length"
    print("LoRa self test ok: 2 chunks joined, %s" % os.path.basename(path))
    os.remove(path)
    pcm = b"".join(struct.pack("<h", int(6000 * math.sin(2 * math.pi * 500 * i / 8000))) for i in range(8000 * 6))
    frames = encode(3, pcm)
    packets = lora_packets(3, 0x9abc, 77, frames)
    assert all(len(p) <= 216 for p in packets) and 1 < len(packets) <= LORA_MAX_PACKETS, "bad LoRa packets"
    joined = None
    for packet in packets:
        joined = collector.accept(label, parse_wire(packet)) or joined
    assert joined and joined[2] == frames, "sent and received frames differ"
    topic2, key2 = mqtt_target(cfg, 0xFFFFFFFF, 0)
    assert topic2 in topics and key2 == topics[topic2][1], "MQTT topic or key differs from the receiving side"
    assert mqtt_target(cfg, 0x01020304, 0)[0].endswith("/d/!01020304")
    assert chat_of(cfg, "dm", 7) == (-1, 7) and chat_of(cfg, cfg["channels"][0][0], 7) == (0, 0), "wrong chat for a note"
    BOARD.add("selftest", pcm, 0, 0, 7, True, state="Sending 1/3", tone="busy")
    BOARD.put("selftest", state="sent: LoRa", tone="ok")
    with open(os.path.join(BOARD.directory, "selftest.note")) as f:
        got = dict(line.strip().split("=", 1) for line in f)
    assert got["state"] == "sent: LoRa" and got["ms"] == "6000" and len(got["wave"]) == 18 and got["out"] == "1", got
    print("note file ok: %s" % got["wave"])
    folder = os.path.join(out_dir, "test-keep")
    os.makedirs(folder, exist_ok=True)
    write_wav(os.path.join(folder, "kept.wav"), pcm)
    BOARD.keep = folder
    BOARD.add("kept", pcm, 0, 0, 7, True, state="Sending 1/3", tone="busy")
    again = Board(BOARD.directory)
    again.load(folder)
    assert again.known("kept") and again.notes["kept"]["tone"] == "ok" and int(again.notes["kept"]["at"]) > 0, again.notes
    BOARD.keep = None
    for name in os.listdir(folder):
        os.remove(os.path.join(folder, name))
    os.rmdir(folder)
    os.remove(os.path.join(BOARD.directory, "kept.note"))
    print("kept note ok: comes back after a restart")
    os.remove(os.path.join(BOARD.directory, "selftest.note"))
    os.rmdir(BOARD.directory)
    print("send test ok: 6 s -> %d bytes, %d LoRa packets (nothing sent)" % (len(frames), len(packets)))


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s", datefmt="%H:%M:%S")
    prefs, out_dir = sys.argv[1], sys.argv[2]
    cfg = load_settings(prefs)
    if "--test" in sys.argv:
        return self_test(cfg, out_dir)
    collector = Collector(out_dir, cfg)
    BOARD.load(out_dir)
    for stale in os.listdir(SPOOL) if os.path.isdir(SPOOL) else []:
        if os.path.isfile(os.path.join(SPOOL, stale)):  # the folders in it stay (notes, tx)
            os.remove(os.path.join(SPOOL, stale))

    def play_later(ready):  # a long note must not stall the radio or the network
        threading.Thread(target=collector.save_and_play, args=ready, daemon=True).start()

    client = None
    try:
        client = start_mqtt(cfg, collector, play_later)
    except Exception as e:
        log.warning("no MQTT voice (%s); LoRa voice still works", e)
    log.info("listening for LoRa voice notes")
    recorder = Recorder(cfg, lambda: client, out_dir)
    for leftover in os.listdir(BASE_DIR + "/notes") if os.path.isdir(BASE_DIR + "/notes") else []:
        os.remove(os.path.join(BASE_DIR, "notes", leftover))
    for leftover in (COMMAND, STATUS):
        if os.path.exists(leftover):
            os.remove(leftover)
    for leftover in os.listdir(TX_DIR) if os.path.isdir(TX_DIR) else []:
        os.remove(os.path.join(TX_DIR, leftover))  # never send something left from an earlier run
    while True:
        time.sleep(0.25)
        try:
            run_command(read_command(), recorder, out_dir)
            recorder.tick()
        except Exception as e:
            log.warning("voice command failed: %s", e)
            say("Voice error: %s" % e, True)
        for ready in read_spool(cfg, collector) + collector.expire():
            try:
                play_later(ready)
            except Exception as e:
                log.warning("voice save failed: %s", e)


def start_mqtt(cfg, collector, play_later):
    import paho.mqtt.client as mqtt

    topics = topic_map(cfg, cfg["node"])
    if not topics:
        raise RuntimeError("no channel with a key")

    def on_connect(client, userdata, flags, rc, properties=None):
        log.info("connected to %s: %s", cfg["host"], rc)
        if rc == 0:
            client.subscribe([(t, 1) for t in topics])
            log.info("listening on %d voice topics under %s", len(topics), cfg["root"])

    def on_message(client, userdata, msg):
        try:
            entry = topics.get(msg.topic)
            packet = open_packet(entry[1], msg.topic, msg.payload) if entry else None
            if not packet or packet["origin"] == cfg["node"]:
                return
            ready = collector.accept(entry[0], packet)
            if ready:
                play_later(ready)
        except Exception as e:
            log.warning("voice packet failed: %s", e)

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="riv-voice-%08x" % (cfg["node"] or os.getpid()))
    if cfg["user"]:
        client.username_pw_set(cfg["user"], cfg["password"])
    if cfg["tls"]:
        client.tls_set()
    client.on_connect, client.on_message = on_connect, on_message
    client.connect_async(cfg["host"], cfg["port"], keepalive=60)
    client.loop_start()
    return client


if __name__ == "__main__":
    main()
