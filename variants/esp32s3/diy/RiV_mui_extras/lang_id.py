# Bahasa Indonesia for the MUI (feature "indonesian"): an lv_i18n language pack and the language list entry.
# The values are C source text, so a line break in a message id is written \\n here as it is in the id.

SINGULARS = {
    "User name: %s": "Nama pengguna: %s",
    "Device Role: %s": "Peran perangkat: %s",
    "no new messages": "tidak ada pesan baru",
    "1 of 1 nodes online": "1 dari 1 node online",
    "User name: ": "Nama pengguna: ",
    "Modem Preset: LONG FAST": "Preset modem: LONG FAST",
    "Channel: LongFast": "Kanal: LongFast",
    "Role: Client": "Peran: Client",
    "Screen Timeout: 60s": "Layar mati: 60s",
    "Screen Brightness: 60%": "Kecerahan layar: 60%",
    "Screen Calibration: default": "Kalibrasi layar: bawaan",
    "Input Control: none/none": "Kontrol input: tidak ada/tidak ada",
    "Message Alert Buzzer: on": "Buzzer peringatan pesan: aktif",
    "Language: English": "Bahasa: Indonesia",
    "Configuration Reset": "Atur ulang konfigurasi",
    "Reboot / Shutdown": "Mulai ulang / Matikan",
    "Group Channels": "Kanal grup",
    "no messages": "tidak ada pesan",
    "Settings": "Pengaturan",
    "Settings (advanced)": "Pengaturan (lanjutan)",
    "Locations Map": "Peta lokasi",
    "Locations Map (%d/%d)": "Peta lokasi (%d/%d)",
    "no chats": "tidak ada obrolan",
    "Node Options": "Opsi node",
    "Short Name": "Nama pendek",
    "Long Name": "Nama panjang",
    "<unset>": "<kosong>",
    "FrequencySlot: 1 (902.0MHz)": "Slot frekuensi: 1 (902.0MHz)",
    "Brightness: 60%": "Kecerahan: 60%",
    "Timeout: 60s": "Layar mati: 60s",
    "Mouse": "Mouse",
    "Keyboard": "Keyboard",
    "Message Alert": "Nada pesan",
    "NodeDB Reset\\nFactory Reset": "Reset NodeDB\\nReset pabrik",
    "Channel Name": "Nama kanal",
    "Pre-shared Key": "Kunci bersama",
    "New Message from\\n": "Pesan baru dari\\n",
    "Resync...": "Sinkronisasi...",
    "Screen Calibration: %s": "Kalibrasi layar: %s",
    "done": "selesai",
    "default": "bawaan",
    "Modem Preset: %s": "Preset modem: %s",
    "Channel: %s": "Kanal: %s",
    "Language: %s": "Bahasa: %s",
    "Theme: Dark": "Tema: Gelap",
    "Mesh Detector": "Detektor mesh",
    "Signal Scanner": "Pemindai sinyal",
    "Trace Route": "Lacak rute",
    "Neighbors": "Tetangga",
    "Statistics": "Statistik",
    "Packet Log": "Log paket",
    "Settings & Tools": "Pengaturan & Alat",
    "Node Search": "Cari node",
    "Screen Lock": "Kunci layar",
    "Lock PIN": "PIN kunci",
    "Ringtone": "Nada dering",
    "Zone": "Zona",
    "City": "Kota",
    "Unknown": "Tidak dikenal",
    "Offline": "Offline",
    "Public Key": "Kunci publik",
    "Active Chat": "Obrolan aktif",
    "Telemetry": "Telemetri",
    "Theme: %s": "Tema: %s",
    "Packet Statistics": "Statistik paket",
    "none": "tidak ada",
    "Default": "Bawaan",
    "Cancel": "Batal",
    "FrequencySlot: %d (%g MHz)": "Slot frekuensi: %d (%g MHz)",
    "Brightness: %d%%": "Kecerahan: %d%%",
    "Timeout: off": "Layar mati: mati",
    "Timeout: %ds": "Layar mati: %ds",
    "Stop": "Berhenti",
    "choose\\nnode": "pilih\\nnode",
    "choose target node": "pilih node tujuan",
    "heard: !%08x": "terdengar: !%08x",
    "Packet Log: %d": "Log paket: %d",
    "Screen Timeout: off": "Layar mati: mati",
    "Screen Timeout: %ds": "Layar mati: %ds",
    "Screen Brightness: %d%%": "Kecerahan layar: %d%%",
    "Screen Lock: %s": "Kunci layar: %s",
    "on": "aktif",
    "off": "mati",
    "Message Alert: %s": "Nada pesan: %s",
    "unknown": "tidak dikenal",
    "<no name>": "<tanpa nama>",
    "New message from \\n%s": "Pesan baru dari \\n%s",
    "Input Control: %s/%s": "Kontrol input: %s/%s",
    "Filtering ...": "Menyaring ...",
    "Filter: %d of %d nodes": "Filter: %d dari %d node",
    "now": "sekarang",
    "%d new message": "%d pesan baru",
    "%d new messages": "%d pesan baru",
    "Tools": "Alat",
    "Highlight": "Sorot",
    "choose node": "pilih node",
    "Primary Channel": "Kanal utama",
    "Secondary Channels": "Kanal sekunder",
    "Dark\\nLight": "Gelap\\nTerang",
    "Resync ...": "Sinkronisasi ...",
    "Rebooting ...": "Memulai ulang ...",
    "Shutting down ...": "Mematikan ...",
    "silent": "senyap",
    "WiFi: <not setup>": "WiFi: <belum diatur>",
    "LoRa TX off!": "LoRa TX mati!",
    "WiFi pre-shared Key": "Kata sandi WiFi",
    "<not set>": "<belum diatur>",
    "Banner & Sound": "Banner & Suara",
    "Banner only": "Banner saja",
    "Sound only": "Suara saja",
    "Lock: off/off": "Kunci: mati/mati",
    "Settings Lock": "Kunci pengaturan",
    "Lock: %s/%s": "Kunci: %s/%s",
    "Enter Text ...": "Ketik pesan ...",
    "!Enter Filter ...": "!Ketik filter ...",
    "Enter Filter ...": "Ketik filter ...",
    "region unset": "wilayah belum diatur",
    "no signal": "tidak ada sinyal",
    "Restoring messages ...": "Memuat pesan ...",
}

# Indonesian has no plural forms, the same text serves one and many
PLURALS = {
    "%d active chat(s)": "%d obrolan aktif",
    "%d of %d nodes online": "%d dari %d node online",
}


def c_block(keys):
    """The C source of the pack: id_singulars, id_plurals_other, id_plural_fn and id_lang. keys are the message ids of the library
    in their order, a message without a translation here keeps its English text."""
    out = ["static const lv_i18n_phrase_t id_singulars[] = {"]
    for k in keys:
        v = SINGULARS.get(k)
        if v is not None:
            out.append('    {"%s", "%s"},' % (k, v))
    out.append("    {NULL, NULL} // End mark")
    out.append("};")
    out.append("")
    out.append("static const lv_i18n_phrase_t id_plurals_other[] = {")
    for k, v in PLURALS.items():
        out.append('    {"%s", "%s"},' % (k, v))
    out.append("    {NULL, NULL} // End mark")
    out.append("};")
    out.append("")
    out.append("static uint8_t id_plural_fn(int32_t num)")
    out.append("{")
    out.append("    UNUSED(num);")
    out.append("    return LV_I18N_PLURAL_TYPE_OTHER;")
    out.append("}")
    out.append("")
    out.append('static const lv_i18n_lang_t id_lang = {.locale_name = "id",')
    out.append("                                       .singulars = id_singulars,")
    out.append("                                       .plurals[LV_I18N_PLURAL_TYPE_OTHER] = id_plurals_other,")
    out.append("                                       .locale_plural_fn = id_plural_fn};")
    out.append("")
    return "\n".join(out)
