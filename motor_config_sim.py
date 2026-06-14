#!/usr/bin/env python3
"""
TMC5160 Register Okuma/Yazma Araci  (SIMULASYON / Windows versiyonu)

motor_config.py ile ayni arayuz; ancak CAN donanimi olmadan da calisir.
Amac: Windows'ta arayuzun ekran goruntusunu (SS) alabilmek.

CAN bulunamazsa otomatik SIMULASYON moduna gecer: yazilan degerler sadece
hafizada tutulur, gercek donanimla HICBIR iletisim kurulmaz.

Calistirma (Windows):
  pip install windows-curses
  python motor_config_sim.py
  (--sim ile simulasyon zorlanabilir)
"""

import curses
import struct
import time
import sys

# python-can yalnizca gercek donanim (socketcan) icin gerekli.
# Windows'ta SS almak icin kurulu olmasa da calisir.
try:
    import can
    HAVE_CAN = True
except ImportError:
    HAVE_CAN = False

    class _FakeCan:
        """python-can yokken reg_read/reg_write'in calismasi icin minik shim."""
        class CanError(Exception):
            pass

        class Message:
            def __init__(self, arbitration_id=0, data=None, is_extended_id=False):
                self.arbitration_id = arbitration_id
                self.data = bytes(data) if data is not None else b""
                self.is_extended_id = is_extended_id

    can = _FakeCan()

CAN_CHANNEL = "can0"
CAN_TX_ID = 0x101
CAN_RX_ID = 0x201
READ_TRIGGER = 0xA1
WRITE_TRIGGER = 0xA0
READ_TIMEOUT = 0.5

# ── Bitfield Tanimlari ─────────────────────────────────────────────────
# Her bitfield: (isim, baslangic_bit, bit_genisligi, aciklama)
# TMC5160_Bits.h dosyasiyla birebir eslesir.

BITFIELDS = {
    0x00: [  # GCONF
        ("recalibrate",            0,  1, "Mikrostep tablosunu yeniden kalibre et"),
        ("faststandstill",         1,  1, "Hizli durma modu (0=normal, 1=hizli)"),
        ("en_pwm_mode",            2,  1, "StealthChop modu (0=SpreadCycle, 1=PWM)"),
        ("multistep_filt",         3,  1, "Coklu adim filtresi (pulse girisinde)"),
        ("shaft",                  4,  1, "Motor yonu (0=normal, 1=ters)"),
        ("diag0_error",            5,  1, "DIAG0 pini hata cikisi"),
        ("diag0_otpw",             6,  1, "DIAG0 sicaklik uyarisi cikisi"),
        ("diag0_stall",            7,  1, "DIAG0 StallGuard cikisi"),
        ("diag1_stall",            8,  1, "DIAG1 StallGuard cikisi"),
        ("diag1_index",            9,  1, "DIAG1 index pulse cikisi"),
        ("diag1_onstate",         10,  1, "DIAG1 chopper acik cikisi"),
        ("diag1_steps_skipped",   11,  1, "DIAG1 atlanan adim cikisi"),
        ("diag0_int_pushpull",    12,  1, "DIAG0 push-pull (0=open drain)"),
        ("diag1_poscomp_pushpull",13,  1, "DIAG1 push-pull (0=open drain)"),
        ("small_hysteresis",      14,  1, "Step filtre histerezisi (0=1/2, 1=1/16)"),
        ("stop_enable",           15,  1, "Acil durus girisi aktif"),
        ("direct_mode",           16,  1, "SPI direkt akim kontrolu"),
        ("test_mode",             17,  1, "Test modu (KULLANMAYIN)"),
    ],
    0x01: [  # GSTAT
        ("reset",                  0,  1, "IC reset bayragi (1 yaz=temizle)"),
        ("drv_err",                1,  1, "Surucu hatasi (kisa/asiri sicak)"),
        ("uv_cp",                  2,  1, "Charge pump dusuk gerilim"),
    ],
    0x04: [  # IOIN
        ("refl_step",              0,  1, "REFL / STEP pini durumu"),
        ("refr_dir",               1,  1, "REFR / DIR pini durumu"),
        ("encb_dcen_cfg4",         2,  1, "ENCB / DCEN / CFG4 pini"),
        ("enca_dcin_cfg5",         3,  1, "ENCA / DCIN / CFG5 pini"),
        ("drv_enn",                4,  1, "DRV_ENN pini (0=surucu aktif)"),
        ("enc_n_dco_cfg6",         5,  1, "ENC_N / DCO / CFG6 pini"),
        ("sd_mode",                6,  1, "SD_MODE pini"),
        ("swcomp_in",              7,  1, "SWCOMP_IN pini"),
        ("version",               24,  8, "IC versiyon numarasi"),
    ],
    0x10: [  # IHOLD_IRUN
        ("ihold",                  0,  5, "Durma akimi (0-31, yuksek=fazla akim)"),
        ("irun",                   8,  5, "Calisma akimi (0-31, yuksek=fazla akim)"),
        ("iholddelay",            16,  4, "Akim dusurme gecikmesi (0-15)"),
    ],
    0x11: [  # TPOWERDOWN
        ("tpowerdown",             0,  8, "Durma akimina gecis suresi (0-255)"),
    ],
    0x12: [  # TSTEP
        ("tstep",                  0, 20, "Olculen adim suresi (clock)"),
    ],
    0x13: [  # TPWMTHRS
        ("tpwmthrs",               0, 20, "PWM esik hizi (0=devre disi)"),
    ],
    0x20: [  # RAMPMODE
        ("rampmode",               0,  2, "0=konum, 1=hiz(+), 2=hiz(-), 3=bekleme"),
    ],
    0x22: [  # VACTUAL
        ("vactual",                0, 24, "Anlik hiz (signed, microstep/t)"),
    ],
    0x34: [  # SW_MODE
        ("stop_l_enable",          0,  1, "Sol limit switch aktif"),
        ("stop_r_enable",          1,  1, "Sag limit switch aktif"),
        ("pol_stop_l",             2,  1, "Sol switch polaritesi (0=low aktif)"),
        ("pol_stop_r",             3,  1, "Sag switch polaritesi (0=low aktif)"),
        ("swap_lr",                4,  1, "Sol/sag switch'leri degistir"),
        ("latch_l_active",         5,  1, "Sol switch tetiklenince pozisyon kaydet"),
        ("latch_l_inactive",       6,  1, "Sol switch birakilinca pozisyon kaydet"),
        ("latch_r_active",         7,  1, "Sag switch tetiklenince pozisyon kaydet"),
        ("latch_r_inactive",       8,  1, "Sag switch birakilinca pozisyon kaydet"),
        ("en_latch_encoder",       9,  1, "Encoder latch aktif"),
        ("sg_stop",               10,  1, "StallGuard durdurma aktif"),
        ("en_softstop",           11,  1, "Yumusak durdurma (rampa ile)"),
    ],
    0x35: [  # RAMP_STAT
        ("status_stop_l",          0,  1, "Sol limit switch durumu"),
        ("status_stop_r",          1,  1, "Sag limit switch durumu"),
        ("status_latch_l",         2,  1, "Sol latch durumu"),
        ("status_latch_r",         3,  1, "Sag latch durumu"),
        ("event_stop_l",           4,  1, "Sol switch olayi (1 yaz=temizle)"),
        ("event_stop_r",           5,  1, "Sag switch olayi (1 yaz=temizle)"),
        ("event_stop_sg",          6,  1, "StallGuard durdurma olayi"),
        ("event_pos_reached",      7,  1, "Hedefe ulasildi olayi"),
        ("velocity_reached",       8,  1, "Hedef hiza ulasildi"),
        ("position_reached",       9,  1, "Hedef konuma ulasildi"),
        ("vzero",                 10,  1, "Hiz sifir"),
        ("t_zerowait_active",     11,  1, "Sifir bekleme sureci aktif"),
        ("second_move",           12,  1, "Ikinci hareket bayragi"),
        ("status_sg",             13,  1, "StallGuard durumu"),
    ],
    0x6C: [  # CHOPCONF
        ("toff",                   0,  4, "Off-time (1-15, 0=surucu kapali)"),
        ("hstrt",                  4,  3, "Histerezis baslangic (SpreadCycle)"),
        ("hend",                   7,  4, "Histerezis bitis (-3..12)"),
        ("fd3",                   11,  1, "Fast decay MSB"),
        ("disfdcc",               12,  1, "Fast decay karsilastirici devre disi"),
        ("chm",                   14,  1, "Chopper modu (0=spread, 1=constant)"),
        ("tbl",                   15,  2, "Blank time (0-3, gurultu filtresi)"),
        ("vhighfs",               18,  1, "Yuksek hizda tam adim gecisi"),
        ("vhighchm",              19,  1, "Yuksek hizda chopper mod degisimi"),
        ("tpfd",                  20,  4, "Pasif fast decay suresi (0-15)"),
        ("mres",                  24,  4, "Mikrostep (0=256, 1=128..8=1)"),
        ("intpol",                28,  1, "256x interpolasyon (0=kapali, 1=acik)"),
        ("dedge",                 29,  1, "Cift kenar step (step/dir modu)"),
        ("diss2g",                30,  1, "GND kisa devre korumasi devre disi"),
        ("diss2vs",               31,  1, "VS kisa devre korumasi devre disi"),
    ],
    0x6F: [  # DRV_STATUS
        ("sg_result",              0, 10, "StallGuard sonucu (0=maks yuk)"),
        ("s2vsa",                 12,  1, "Kisa devre A fazinda (VS'e)"),
        ("s2vsb",                 13,  1, "Kisa devre B fazinda (VS'e)"),
        ("stealth",               14,  1, "StealthChop aktif"),
        ("fsactive",              15,  1, "Tam adim modu aktif"),
        ("cs_actual",             16,  5, "Anlik akim olcegi (0-31)"),
        ("stallguard",            24,  1, "StallGuard bayragi"),
        ("ot",                    25,  1, "ASIRI SICAKLIK! (>150C)"),
        ("otpw",                  26,  1, "Sicaklik uyarisi (>120C)"),
        ("s2ga",                  27,  1, "Kisa devre A fazinda (GND'e)"),
        ("s2gb",                  28,  1, "Kisa devre B fazinda (GND'e)"),
        ("ola",                   29,  1, "Acik devre A fazi"),
        ("olb",                   30,  1, "Acik devre B fazi"),
        ("stst",                  31,  1, "Motor duruyor (standstill)"),
    ],
    0x70: [  # PWMCONF
        ("pwm_ofs",                0,  8, "PWM offset (0-255)"),
        ("pwm_grad",               8,  8, "PWM gradyan (0-255)"),
        ("pwm_freq",              16,  2, "PWM frekans (0=2/1024, 1=2/683, 2=2/512, 3=2/410)"),
        ("pwm_autoscale",         18,  1, "Otomatik akim olcekleme"),
        ("pwm_autograd",          19,  1, "Otomatik gradyan ayari"),
        ("freewheel",             20,  2, "Serbest donme (0=normal, 1=freewheel, 2=LS, 3=HS)"),
        ("pwm_reg",               24,  4, "PWM regulasyon hizi (1-15)"),
        ("pwm_lim",               28,  4, "PWM sinir degeri"),
    ],
}

# ── Register Tanimi ─────────────────────────────────────────────────────
# (adres, isim, aciklama, okunabilir, yazilabilir)
REGISTERS = [
    (0x00, "GCONF",         "Genel konfigürasyon (PWM modu, yön, DIAG pinleri)",  True,  True),
    (0x01, "GSTAT",         "Hata durum bayraklari (reset, drv_err, uv_cp)",      True,  True),
    (0x04, "IOIN",          "Pin durumlari (REFL, REFR, ENN, step, dir vs.)",     True,  False),
    (0x0B, "GLOBAL_SCALER", "Global akim olcekleme (0=maks, 1-255 arasi)",        False, True),
    (0x10, "IHOLD_IRUN",    "Durma/calisma akimi (ihold, irun, iholddelay)",      False, True),
    (0x11, "TPOWERDOWN",    "Durma akimina gecis suresi",                          False, True),
    (0x12, "TSTEP",         "Olculen adim suresi (hiz olcumu icin)",              True,  False),
    (0x13, "TPWMTHRS",      "StealthChop/SpreadCycle gecis hiz esigi",            False, True),
    (0x14, "TCOOLTHRS",     "CoolStep & StallGuard aktif hiz esigi",              False, True),
    (0x15, "THIGH",         "Yuksek hiz modu esigi",                               False, True),
    (0x20, "RAMPMODE",      "Rampa modu (0=konum, 1=hiz+, 2=hiz-, 3=bekleme)",   True,  True),
    (0x21, "XACTUAL",       "Anlik pozisyon (microstep)",                          True,  True),
    (0x22, "VACTUAL",       "Anlik hiz (microstep/t)",                             True,  False),
    (0x23, "VSTART",        "Baslangic hizi",                                      False, True),
    (0x24, "A1",            "Ilk ivmelenme degeri",                                False, True),
    (0x25, "V1",            "Ilk hedef hiz (S-rampa icin)",                        False, True),
    (0x26, "AMAX",          "Maksimum ivmelenme",                                  False, True),
    (0x27, "VMAX",          "Maksimum hiz",                                        False, True),
    (0x28, "DMAX",          "Maksimum yavaslanma",                                 False, True),
    (0x2A, "D1",            "Ilk yavaslanma degeri",                               False, True),
    (0x2B, "VSTOP",         "Durma hizi (>0 olmali!)",                             False, True),
    (0x2C, "TZEROWAIT",     "Yon degistirmede bekleme suresi",                     False, True),
    (0x2D, "XTARGET",       "Hedef pozisyon (microstep)",                          True,  True),
    (0x34, "SW_MODE",       "Referans switch ayarlari ve polariteleri",            True,  True),
    (0x35, "RAMP_STAT",     "Rampa durum bayraklari (hedefe ulasti vs.)",          True,  True),
    (0x36, "XLATCH",        "Switch tetikleme aninda kaydedilen pozisyon",         True,  False),
    (0x38, "ENCMODE",       "Encoder modu ayarlari",                               True,  True),
    (0x39, "X_ENC",         "Encoder pozisyonu",                                   True,  True),
    (0x3A, "ENC_CONST",     "Encoder sabiti (microstep/encoder adim)",             False, True),
    (0x6C, "CHOPCONF",      "Chopper ayarlari (toff, mikrostep, interpolasyon)",   True,  True),
    (0x6D, "COOLCONF",      "CoolStep & StallGuard ayarlari",                      False, True),
    (0x6F, "DRV_STATUS",    "Surucu durumu (stall, akim, sicaklik, kisa devre)",  True,  False),
    (0x70, "PWMCONF",       "StealthChop PWM ayarlari",                            True,  True),
    (0x71, "PWM_SCALE",     "PWM olcekleme degeri (otomatik ayar sonucu)",         True,  False),
    (0x72, "PWM_AUTO",      "Otomatik PWM parametreleri",                           True,  False),
    (0x73, "LOST_STEPS",    "Kaybedilen adim sayisi",                              True,  False),
]


# ── CAN Iletisim ───────────────────────────────────────────────────────

def reg_read(bus, reg_addr):
    data = bytes([reg_addr, 0, 0, 0, 0, 0, 0, READ_TRIGGER])
    msg = can.Message(arbitration_id=CAN_TX_ID, data=data, is_extended_id=False)
    try:
        bus.send(msg)
    except can.CanError:
        return None
    deadline = time.time() + READ_TIMEOUT
    while time.time() < deadline:
        resp = bus.recv(timeout=READ_TIMEOUT)
        if resp and resp.arbitration_id == CAN_RX_ID and len(resp.data) >= 5:
            if resp.data[0] == reg_addr:
                return struct.unpack(">I", resp.data[1:5])[0]
    return None


def reg_write(bus, reg_addr, value):
    val_bytes = struct.pack(">I", value & 0xFFFFFFFF)
    data = bytes([reg_addr]) + val_bytes + bytes([0, 0, WRITE_TRIGGER])
    msg = can.Message(arbitration_id=CAN_TX_ID, data=data, is_extended_id=False)
    try:
        bus.send(msg)
    except can.CanError:
        return False
    deadline = time.time() + READ_TIMEOUT
    while time.time() < deadline:
        resp = bus.recv(timeout=READ_TIMEOUT)
        if resp and resp.arbitration_id == CAN_RX_ID and len(resp.data) >= 5:
            if resp.data[0] == reg_addr:
                return True
    return False


# ── Simulasyon Bus (CAN olmadan, sadece SS icin) ───────────────────────

class _MockMessage:
    def __init__(self, arbitration_id, data):
        self.arbitration_id = arbitration_id
        self.data = data


class MockBus:
    """Gercek CAN yokken kullanilan sahte bus.

    Windows'ta arayuzun ekran goruntusunu alabilmek icin var. Yazilan
    degerleri sadece hafizada tutar, okumada geri verir; gercek donanimla
    HICBIR iletisim kurmaz.
    """

    # Ekranda anlamli gozuksun diye birkac tipik baslangic degeri
    _DEFAULTS = {
        0x00: 0x00000004,  # GCONF: en_pwm_mode
        0x04: 0x30000040,  # IOIN: version=0x30
        0x10: 0x00061608,  # IHOLD_IRUN
        0x12: 0x000FFFFF,  # TSTEP
        0x34: 0x00000003,  # SW_MODE: iki limit switch aktif
        0x35: 0x00000400,  # RAMP_STAT: vzero
        0x6C: 0x10410150,  # CHOPCONF
        0x6F: 0x81000000,  # DRV_STATUS: standstill + cs_actual
        0x70: 0xC40C001E,  # PWMCONF
    }

    def __init__(self):
        self._regs = dict(self._DEFAULTS)
        self._queue = []

    def send(self, msg):
        data = bytes(msg.data)
        reg_addr = data[0]
        trigger = data[7] if len(data) >= 8 else 0
        if trigger == WRITE_TRIGGER:
            self._regs[reg_addr] = struct.unpack(">I", data[1:5])[0]
        val = self._regs.get(reg_addr, 0)
        resp = bytes([reg_addr]) + struct.pack(">I", val) + bytes([0, 0, 0])
        self._queue.append(_MockMessage(CAN_RX_ID, resp))

    def recv(self, timeout=None):
        if self._queue:
            return self._queue.pop(0)
        return None

    def shutdown(self):
        pass


def create_bus():
    """Gercek CAN bus'u dene; olmuyorsa simulasyon bus'una dus.

    Geri donus: (bus, sim_mode)
    """
    if not HAVE_CAN or sys.platform == "win32" or "--sim" in sys.argv:
        return MockBus(), True
    try:
        return can.interface.Bus(channel=CAN_CHANNEL, interface="socketcan"), False
    except Exception:
        return MockBus(), True


# ── Bitfield Yardimci Fonksiyonlari ────────────────────────────────────

def extract_field(reg_val, start_bit, width):
    mask = (1 << width) - 1
    return (reg_val >> start_bit) & mask


def set_field(reg_val, start_bit, width, field_val):
    mask = (1 << width) - 1
    reg_val &= ~(mask << start_bit)
    reg_val |= (field_val & mask) << start_bit
    return reg_val & 0xFFFFFFFF


def format_value(val):
    if val is None:
        return "TIMEOUT"
    signed = struct.unpack(">i", struct.pack(">I", val))[0]
    if signed < 0:
        return f"0x{val:08X} ({signed})"
    return f"0x{val:08X} ({val})"


# ── Gorsel Satirlar ────────────────────────────────────────────────────
# Ekrandaki her satir ya bir register baslik satiridir ya da bitfield satiri.
# expanded[reg_addr] = True ise o register'in bitfield'lari gosterilir.

ROW_REG = 0
ROW_FIELD = 1


def build_rows(expanded, cached_values):
    """Gorunen satirlarin listesini olustur."""
    rows = []
    for reg in REGISTERS:
        reg_addr = reg[0]
        rows.append((ROW_REG, reg))
        if expanded.get(reg_addr) and reg_addr in BITFIELDS:
            reg_val = cached_values.get(reg_addr)
            for field in BITFIELDS[reg_addr]:
                rows.append((ROW_FIELD, reg, field, reg_val))
    return rows


# ── Ana TUI ────────────────────────────────────────────────────────────

def main(stdscr):
    curses.curs_set(0)
    curses.start_color()
    curses.use_default_colors()
    curses.init_pair(1, curses.COLOR_GREEN, -1)    # acik/aktif degerler
    curses.init_pair(2, curses.COLOR_YELLOW, -1)   # durum mesajlari
    curses.init_pair(3, curses.COLOR_RED, -1)       # hatalar / uyarilar
    curses.init_pair(4, curses.COLOR_CYAN, -1)      # aciklamalar
    curses.init_pair(5, curses.COLOR_MAGENTA, -1)   # bitfield isimleri

    bus, sim_mode = create_bus()

    cursor = 0
    scroll_offset = 0
    mode = "browse"  # browse | edit_reg | edit_field
    edit_buf = ""
    status_msg = ""
    status_time = 0
    cached_values = {}
    expanded = {}
    edit_field_info = None  # (reg_addr, field_name, start_bit, width)

    def set_status(msg):
        nonlocal status_msg, status_time
        status_msg = msg
        status_time = time.time()

    try:
        while True:
            rows = build_rows(expanded, cached_values)
            if cursor >= len(rows):
                cursor = max(0, len(rows) - 1)

            height, width = stdscr.getmaxyx()
            stdscr.erase()

            # ── Baslik ──
            title = " TMC5160 Register & Bitfield Araci "
            stdscr.addstr(0, 0, title, curses.A_BOLD | curses.color_pair(4))
            if sim_mode:
                try:
                    stdscr.addstr(0, len(title), "",
                                  curses.color_pair(3) | curses.A_BOLD)
                except curses.error:
                    pass
            stdscr.addstr(1, 0, "-" * min(width - 1, 80))

            # ── Yardim ──
            hy = 2
            if mode == "browse":
                help_lines = [
                    "UP/DOWN:Sec  ENTER:Ac/Kapa  R:Oku  A:Tumu Oku  W:Yaz  +/-:Arttir/Azalt  Q:Cik",
                    "Bitfield secili: W=bitfield yaz  +/-=1 arttir/azalt | Register: +/-=200",
                ]
                for i, hl in enumerate(help_lines):
                    try:
                        stdscr.addstr(hy + i, 0, hl[:width - 1], curses.A_DIM)
                    except curses.error:
                        pass
                hy += len(help_lines)
            else:
                try:
                    stdscr.addstr(hy, 0, "Deger gir (hex: 0x.. veya decimal), ENTER:Onayla  ESC:Iptal",
                                  curses.A_DIM)
                except curses.error:
                    pass
                hy += 1

            stdscr.addstr(hy, 0, "-" * min(width - 1, 80))
            hy += 1

            # ── Liste ──
            list_y = hy
            visible = height - list_y - 3
            if visible < 1:
                visible = 1

            if cursor < scroll_offset:
                scroll_offset = cursor
            elif cursor >= scroll_offset + visible:
                scroll_offset = cursor - visible + 1

            for i in range(visible):
                idx = scroll_offset + i
                if idx >= len(rows):
                    break
                row = rows[idx]
                y = list_y + i
                is_selected = (idx == cursor)
                attr_sel = curses.A_REVERSE if is_selected else 0

                if row[0] == ROW_REG:
                    _, reg = row
                    reg_addr, name, desc, readable, writable = reg
                    has_bits = reg_addr in BITFIELDS
                    is_exp = expanded.get(reg_addr, False)

                    # Expand ikonu
                    if has_bits:
                        icon = "[-]" if is_exp else "[+]"
                    else:
                        icon = "   "

                    # R/W bilgisi
                    if readable and writable:
                        rw = "RW"
                    elif readable:
                        rw = "R "
                    elif writable:
                        rw = " W"
                    else:
                        rw = "  "

                    val_str = ""
                    if reg_addr in cached_values:
                        v = cached_values[reg_addr]
                        if v is not None:
                            val_str = f"= 0x{v:08X} ({v})"
                        else:
                            val_str = "= TIMEOUT"

                    line = f" {icon} 0x{reg_addr:02X} {rw} {name:<15s} {val_str}"
                    try:
                        stdscr.addstr(y, 0, line[:width - 1], attr_sel | curses.A_BOLD)
                        # Aciklama
                        dx = len(line) + 1
                        rem = width - dx - 1
                        if rem > 5:
                            stdscr.addstr(y, dx, desc[:rem], curses.color_pair(4))
                    except curses.error:
                        pass

                elif row[0] == ROW_FIELD:
                    _, reg, field, reg_val = row
                    reg_addr = reg[0]
                    writable = reg[4]
                    fname, start, wid, fdesc = field

                    # Deger hesapla
                    if reg_val is not None:
                        fval = extract_field(reg_val, start, wid)
                        max_val = (1 << wid) - 1
                        if wid == 1:
                            val_part = f"= {fval}"
                            if fval:
                                val_color = curses.color_pair(1) | curses.A_BOLD
                            else:
                                val_color = curses.A_DIM
                        else:
                            val_part = f"= {fval} (0x{fval:X}, maks:{max_val})"
                            val_color = curses.color_pair(1)
                    else:
                        val_part = "= ?"
                        val_color = curses.A_DIM

                    bits_label = f"[{start + wid - 1}:{start}]" if wid > 1 else f"[{start}]"

                    # Satir: girinti + isim + bit araligi + deger
                    prefix = f"       {bits_label:>7s} "
                    name_part = f"{fname:<25s} "
                    line = prefix + name_part + val_part

                    try:
                        if is_selected:
                            stdscr.addstr(y, 0, line[:width - 1], curses.A_REVERSE)
                        else:
                            stdscr.addstr(y, 0, prefix[:width - 1])
                            nx = len(prefix)
                            stdscr.addstr(y, nx, name_part[:max(0, width - nx - 1)],
                                          curses.color_pair(5))
                            nx += len(name_part)
                            stdscr.addstr(y, nx, val_part[:max(0, width - nx - 1)], val_color)

                        # Aciklama (yer varsa)
                        dx = len(line) + 2
                        rem = width - dx - 1
                        if rem > 5 and not is_selected:
                            stdscr.addstr(y, dx, fdesc[:rem], curses.color_pair(4) | curses.A_DIM)
                    except curses.error:
                        pass

            # ── Edit satiri ──
            if mode in ("edit_reg", "edit_field"):
                ey = height - 3
                if mode == "edit_reg":
                    row = rows[cursor]
                    reg = row[1]
                    prompt = f" {reg[1]} (0x{reg[0]:02X}) yeni deger: {edit_buf}_"
                else:
                    fname = edit_field_info[1]
                    wid = edit_field_info[3]
                    max_val = (1 << wid) - 1
                    prompt = f" {fname} yeni deger (0-{max_val}): {edit_buf}_"
                try:
                    stdscr.addstr(ey, 0, prompt[:width - 1], curses.color_pair(2) | curses.A_BOLD)
                except curses.error:
                    pass

            # ── Durum mesaji ──
            if status_msg and (time.time() - status_time) < 4.0:
                try:
                    stdscr.addstr(height - 2, 0, f" {status_msg}"[:width - 1],
                                  curses.color_pair(2))
                except curses.error:
                    pass

            # ── Alt bilgi ──
            if cursor < len(rows):
                row = rows[cursor]
                if row[0] == ROW_REG:
                    reg = row[1]
                    info = f" [{cursor + 1}/{len(rows)}] {reg[1]}: {reg[2]}"
                else:
                    field = row[2]
                    info = f" [{cursor + 1}/{len(rows)}] {field[0]}: {field[3]}"
                try:
                    stdscr.addstr(height - 1, 0, info[:width - 1], curses.A_DIM)
                except curses.error:
                    pass

            stdscr.refresh()
            stdscr.timeout(100)
            key = stdscr.getch()
            if key == -1:
                continue

            # ── Edit Modu Input ──
            if mode in ("edit_reg", "edit_field"):
                if key == 27:  # ESC
                    mode = "browse"
                    edit_buf = ""
                    edit_field_info = None
                elif key in (10, 13):  # ENTER
                    if edit_buf:
                        try:
                            if edit_buf.startswith(("0x", "0X")):
                                new_val = int(edit_buf, 16)
                            else:
                                new_val = int(edit_buf)

                            if mode == "edit_reg":
                                row = rows[cursor]
                                reg = row[1]
                                ra = reg[0]
                                if new_val < 0:
                                    new_val = struct.unpack(">I", struct.pack(">i", new_val))[0]
                                ok = reg_write(bus, ra, new_val)
                                if ok:
                                    cached_values[ra] = new_val
                                    set_status(f"{reg[1]} <- 0x{new_val:08X} ({new_val})  OK")
                                else:
                                    set_status(f"{reg[1]} yazma TIMEOUT!")

                            elif mode == "edit_field":
                                ra, fname, start, wid = edit_field_info
                                max_fv = (1 << wid) - 1
                                if new_val < 0 or new_val > max_fv:
                                    set_status(f"{fname}: deger 0-{max_fv} araliginda olmali!")
                                else:
                                    old_reg = cached_values.get(ra)
                                    if old_reg is None:
                                        set_status(f"Once R ile register degerini okuyun!")
                                    else:
                                        new_reg = set_field(old_reg, start, wid, new_val)
                                        ok = reg_write(bus, ra, new_reg)
                                        if ok:
                                            cached_values[ra] = new_reg
                                            set_status(
                                                f"{fname} <- {new_val}  "
                                                f"(reg: 0x{new_reg:08X})  OK"
                                            )
                                        else:
                                            set_status(f"Yazma TIMEOUT!")
                        except ValueError:
                            set_status("Gecersiz deger!")
                    mode = "browse"
                    edit_buf = ""
                    edit_field_info = None
                elif key in (8, 127, curses.KEY_BACKSPACE):
                    edit_buf = edit_buf[:-1]
                elif 32 <= key < 127:
                    edit_buf += chr(key)
                continue

            # ── Browse Modu Input ──
            if key in (ord("q"), ord("Q")):
                break

            elif key == curses.KEY_UP:
                cursor = max(0, cursor - 1)
            elif key == curses.KEY_DOWN:
                cursor = min(len(rows) - 1, cursor + 1)
            elif key == curses.KEY_PPAGE:
                cursor = max(0, cursor - visible)
            elif key == curses.KEY_NPAGE:
                cursor = min(len(rows) - 1, cursor + visible)
            elif key == curses.KEY_HOME:
                cursor = 0
            elif key == curses.KEY_END:
                cursor = len(rows) - 1

            elif key in (10, 13):  # ENTER - expand/collapse
                if cursor < len(rows):
                    row = rows[cursor]
                    if row[0] == ROW_REG:
                        ra = row[1][0]
                        if ra in BITFIELDS:
                            expanded[ra] = not expanded.get(ra, False)

            elif key in (ord("r"), ord("R")):
                if cursor < len(rows):
                    row = rows[cursor]
                    # Hangi register'a ait?
                    if row[0] == ROW_REG:
                        reg = row[1]
                    else:
                        reg = row[1]
                    ra, name = reg[0], reg[1]
                    readable = reg[3]
                    if not readable:
                        set_status(f"{name} okunamaz (write-only)!")
                    else:
                        val = reg_read(bus, ra)
                        cached_values[ra] = val
                        if val is not None:
                            set_status(f"{name} = 0x{val:08X} ({val})")
                        else:
                            set_status(f"{name} okuma TIMEOUT!")

            elif key in (ord("a"), ord("A")):
                set_status("Tum registerlar okunuyor...")
                stdscr.refresh()
                count = 0
                for reg in REGISTERS:
                    if reg[3]:  # readable
                        val = reg_read(bus, reg[0])
                        cached_values[reg[0]] = val
                        if val is not None:
                            count += 1
                set_status(f"{count} register okundu")

            elif key in (ord("w"), ord("W")):
                if cursor < len(rows):
                    row = rows[cursor]
                    if row[0] == ROW_REG:
                        reg = row[1]
                        if not reg[4]:  # writable
                            set_status(f"{reg[1]} yazilamaz (read-only)!")
                        else:
                            mode = "edit_reg"
                            edit_buf = ""
                    elif row[0] == ROW_FIELD:
                        reg = row[1]
                        field = row[2]
                        if not reg[4]:
                            set_status(f"{reg[1]} yazilamaz (read-only)!")
                        elif cached_values.get(reg[0]) is None:
                            set_status(f"Once R ile {reg[1]} degerini okuyun!")
                        else:
                            fname, start, wid, _ = field
                            edit_field_info = (reg[0], fname, start, wid)
                            mode = "edit_field"
                            edit_buf = ""

            elif key in (ord("+"), ord("=")):
                if cursor < len(rows):
                    row = rows[cursor]
                    if row[0] == ROW_REG:
                        reg = row[1]
                        ra, name, _, readable, writable = reg
                        if not writable:
                            set_status(f"{name} yazilamaz!")
                        else:
                            current = cached_values.get(ra)
                            if current is None and readable:
                                current = reg_read(bus, ra)
                                cached_values[ra] = current
                            if current is not None:
                                new_val = (current + 200) & 0xFFFFFFFF
                                ok = reg_write(bus, ra, new_val)
                                if ok:
                                    cached_values[ra] = new_val
                                    set_status(f"{name}: {current} -> {new_val} (+200)")
                                else:
                                    set_status(f"{name} yazma TIMEOUT!")
                            else:
                                set_status(f"Once R ile degeri okuyun!")

                    elif row[0] == ROW_FIELD:
                        reg = row[1]
                        field = row[2]
                        ra = reg[0]
                        if not reg[4]:
                            set_status(f"{reg[1]} yazilamaz!")
                        else:
                            reg_val = cached_values.get(ra)
                            if reg_val is None:
                                set_status(f"Once R ile {reg[1]} degerini okuyun!")
                            else:
                                fname, start, wid, _ = field
                                max_fv = (1 << wid) - 1
                                cur_fv = extract_field(reg_val, start, wid)
                                new_fv = min(cur_fv + 1, max_fv)
                                new_reg = set_field(reg_val, start, wid, new_fv)
                                ok = reg_write(bus, ra, new_reg)
                                if ok:
                                    cached_values[ra] = new_reg
                                    set_status(f"{fname}: {cur_fv} -> {new_fv} (+1)")
                                else:
                                    set_status(f"Yazma TIMEOUT!")

            elif key in (ord("-"), ord("_")):
                if cursor < len(rows):
                    row = rows[cursor]
                    if row[0] == ROW_REG:
                        reg = row[1]
                        ra, name, _, readable, writable = reg
                        if not writable:
                            set_status(f"{name} yazilamaz!")
                        else:
                            current = cached_values.get(ra)
                            if current is None and readable:
                                current = reg_read(bus, ra)
                                cached_values[ra] = current
                            if current is not None:
                                new_val = (current - 200) & 0xFFFFFFFF
                                ok = reg_write(bus, ra, new_val)
                                if ok:
                                    cached_values[ra] = new_val
                                    set_status(f"{name}: {current} -> {new_val} (-200)")
                                else:
                                    set_status(f"{name} yazma TIMEOUT!")
                            else:
                                set_status(f"Once R ile degeri okuyun!")

                    elif row[0] == ROW_FIELD:
                        reg = row[1]
                        field = row[2]
                        ra = reg[0]
                        if not reg[4]:
                            set_status(f"{reg[1]} yazilamaz!")
                        else:
                            reg_val = cached_values.get(ra)
                            if reg_val is None:
                                set_status(f"Once R ile {reg[1]} degerini okuyun!")
                            else:
                                fname, start, wid, _ = field
                                cur_fv = extract_field(reg_val, start, wid)
                                new_fv = max(cur_fv - 1, 0)
                                new_reg = set_field(reg_val, start, wid, new_fv)
                                ok = reg_write(bus, ra, new_reg)
                                if ok:
                                    cached_values[ra] = new_reg
                                    set_status(f"{fname}: {cur_fv} -> {new_fv} (-1)")
                                else:
                                    set_status(f"Yazma TIMEOUT!")

    finally:
        bus.shutdown()


if __name__ == "__main__":
    curses.wrapper(main)
