"""
Bagimsiz CAN simulasyon scripti (GUI'siz).

main_screen.py icindeki start_simulation akisini birebir taklit eder:
- maps = load_or_compute()
- Her sim_move_to(x, y):
    * X ekseni 0x102, Y ekseni 0x103 ID'sine hedef konum gonderilir
      (STM firmware formati: big-endian int32 konum + 0x98 tetik)
    * hareket suresi = distance / 0.4 ms  (+ 500 ms auto_wait)
- Her aspirate: 400 ms (+ 500 ms)
- Her dispense: 300 ms (+ 500 ms)

Sadece 0x102 (X) ve 0x103 (Y) CAN ID'leri uretilir. Her gonderilen paket
`cansend can0 102#XXXXXXXXXXXXXXXX` tarzinda da yazdirilir.

Kullanim:
    python can_sim_standalone.py
    python can_sim_standalone.py --interface socketcan --channel can0
    python can_sim_standalone.py --speed 5.0 --no-bus   # sadece cansend cikti
"""

import argparse
import math
import struct
import time

import can


X_ID = 0x102          # X ekseni kartinin CAN ID'si (STM NODE_RX_ID)
Y_ID = 0x103          # Y ekseni kartinin CAN ID'si (STM NODE_RX_ID)
X_DIR = -1            # X eksen yonu: -1 = ters cevrildi, +1 = duz
X_START_COORD = 309   # simulasyonun ilk X konumu (liss); ters yonde ayni yerden baslamak icin

# STM firmware konum komutu (main.c App_Test_Process ile birebir ayni):
#   byte[0..3] = big-endian signed int32 hedef konum
#   byte[7]    = 0x98 tetik bayti
TRIGGER_BYTE = 0x98


# ======================== ZAMANLAMA AYARLARI (ms) ========================
# Asagidaki degerleri degistirerek komutlar arasindaki bosluklari
# artirip azaltabilirsin. Buyut = daha yavas, kucult = daha hizli.
#
# Tum degerler `--speed` argumanina bolunur. Ornegin --speed 2.0 ile
# her sure yariya iner. --speed 0.5 ile iki kat uzar.

MOVE_SPEED_PX_PER_MS = 0.4   # Hareket hizi: px/ms. Kucult = yavas hareket.
                             # Sure = mesafe / bu deger.

AFTER_MOVE_WAIT_MS      = 400   # Her hareket bittikten sonraki bekleme
AFTER_ASPIRATE_WAIT_MS  = 400   # Her aspirate sonrasi bekleme
AFTER_DISPENSE_WAIT_MS  = 400   # Her dispense sonrasi bekleme

ASPIRATE_DURATION_MS = 600   # Aspirate animasyonunun kendi suresi
DISPENSE_DURATION_MS = 500   # Dispense animasyonunun kendi suresi

BETWEEN_X_Y_MS       = 50    # 0x001 (X) ile 0x002 (Y) gonderimi arasi
EXTRA_STEP_GAP_MS    = 150   # Her adim (sim_move_to / aspirate / dispense)
                             # arasinda ekstra sabit bosluk

# Koordinat olcek carpani. Gonderilen konum = round(koordinat * COORD_SCALE) + 100.
# Buyut = adimlar buyur. 25 secildi:
#   - en kucuk anlamli hamle (grid kuyu araligi) ~= 440 microstep (~27 tam adim)
#   - gonderilen en buyuk deger ~= 20600 microstep (~6.4 tur)
# Daha da buyutmek istersen sadece bu sayiyi artir (30, 40, ...).
# CLI'den --coord-scale ile gecici olarak da override edilebilir.
COORD_SCALE = 25.0
# =========================================================================


def encode_position(val: int) -> list:
    """STM firmware'inin bekledigi 8 baytlik konum cercevesi:
        byte[0..3] = big-endian signed int32 hedef konum
        byte[4..6] = 0
        byte[7]    = 0x98 (tetik)
    Ornek: val=100 -> 00 00 00 64 00 00 00 98 -> '0000006400000098'
    Negatif konumlar iki's complement ile dogru kodlanir.
    """
    pos = struct.pack(">i", int(val))            # 4 bayt, big-endian, isaretli
    return list(pos) + [0x00, 0x00, 0x00, TRIGGER_BYTE]


def cansend_line(channel: str, arb_id: int, data: list) -> str:
    id_str = f"{arb_id:03X}"
    data_str = "".join(f"{b:02X}" for b in data)
    return f"cansend {channel} {id_str}#{data_str}"


class Simulator:
    def __init__(self, bus, channel: str, speed_multiplier: float = 1.0,
                 coord_scale: float = 1.0):
        self.bus = bus
        self.channel = channel
        self.speed = speed_multiplier
        self.coord_scale = coord_scale
        self.cur_x = 0.0
        self.cur_y = 0.0

    def _adj(self, ms: float) -> float:
        return ms / self.speed

    def _sleep_ms(self, ms: float):
        if ms > 0:
            time.sleep(ms / 1000.0)

    def _send(self, arb_id: int, val: int, label: str):
        data = encode_position(val)
        if self.bus is not None:
            try:
                self.bus.send(can.Message(arbitration_id=arb_id,
                                          data=data, is_extended_id=False))
            except can.CanError as e:
                print(f"CAN send error ({label}): {e}")
        print(f"CAN TX -> ID: 0x{arb_id:03X}  {label}: {val:>6}  |  {cansend_line(self.channel, arb_id, data)}")

    def send_can_position(self, x: float, y: float):
        # X ters cevrilince baslangici (liss) ayni yerde tutmak icin offset ekle
        x_off = int(round(2 * X_START_COORD * self.coord_scale)) if X_DIR < 0 else 0
        x_val = int(round(x * self.coord_scale * X_DIR)) + 100 + x_off
        y_val = int(round(y * self.coord_scale)) + 100
        self._send(X_ID, x_val, "X")
        self._sleep_ms(self._adj(BETWEEN_X_Y_MS))
        self._send(Y_ID, y_val, "Y")

    def sim_move_to(self, x, y):
        self.send_can_position(float(x), float(y))
        distance = math.hypot(float(x) - self.cur_x, float(y) - self.cur_y)
        move_ms = self._adj(distance / MOVE_SPEED_PX_PER_MS)
        self._sleep_ms(move_ms)
        self._sleep_ms(self._adj(AFTER_MOVE_WAIT_MS))
        self._sleep_ms(self._adj(EXTRA_STEP_GAP_MS))
        self.cur_x = float(x)
        self.cur_y = float(y)

    def aspirate(self, amount_ul):
        self._sleep_ms(self._adj(ASPIRATE_DURATION_MS))
        self._sleep_ms(self._adj(AFTER_ASPIRATE_WAIT_MS))
        self._sleep_ms(self._adj(EXTRA_STEP_GAP_MS))

    def dispense(self, amount_ul):
        self._sleep_ms(self._adj(DISPENSE_DURATION_MS))
        self._sleep_ms(self._adj(AFTER_DISPENSE_WAIT_MS))
        self._sleep_ms(self._adj(EXTRA_STEP_GAP_MS))


# ======================== KOORDINAT HARITALARI ===========================
# map.py ve coords.npz'ye bagimlilik yok. map.py'deki builder fonksiyonlari
# plain Python ile ayni mantigi uretir. Maps'deki degerler coords.npz ile
# birebir ayni olmalidir.

def _lerp(a, b, t):
    return (a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]))

def _build_linear(top, bottom, count):
    """2 nokta arasi linear interpolasyon (reagent/sample arraylari icin)."""
    return [_lerp(top, bottom, i / (count - 1)) for i in range(count)]

def _build_dilute(tl, tr, bl, rows=12, cols=8):
    """Dilute plate: tl/tr/bl ile tanimli 2D grid."""
    step_x = ((tr[0] - tl[0]) / (cols - 1), (tr[1] - tl[1]) / (cols - 1))
    step_y = ((bl[0] - tl[0]) / (rows - 1), (bl[1] - tl[1]) / (rows - 1))
    grid = [[None] * cols for _ in range(rows)]
    for i in range(rows):
        for j in range(cols):
            grid[i][j] = (tl[0] + j * step_x[0] + i * step_y[0],
                          tl[1] + j * step_x[1] + i * step_y[1])
    return grid

def _build_card(tl, tr, bl, rows_per_side=6, wells_per_row=8, gap_ratio=1/3):
    """Jel card: iki yan yana blok, toplam (2*rows_per_side) x wells_per_row."""
    X = (tr[0] - tl[0], tr[1] - tl[1])
    Y = (bl[0] - tl[0], bl[1] - tl[1])
    step_row = (Y[0] / (rows_per_side - 1), Y[1] / (rows_per_side - 1))
    block_vec = (X[0] / (2 + gap_ratio), X[1] / (2 + gap_ratio))
    gap_vec = (block_vec[0] * gap_ratio, block_vec[1] * gap_ratio)
    step_well = (block_vec[0] / (wells_per_row - 1),
                 block_vec[1] / (wells_per_row - 1))
    total_rows = rows_per_side * 2
    coords = [[None] * wells_per_row for _ in range(total_rows)]
    for i in range(rows_per_side):
        row_origin_left = (tl[0] + i * step_row[0], tl[1] + i * step_row[1])
        for j in range(wells_per_row):
            coords[i][j] = (row_origin_left[0] + j * step_well[0],
                            row_origin_left[1] + j * step_well[1])
        row_origin_right = (row_origin_left[0] + block_vec[0] + gap_vec[0],
                            row_origin_left[1] + block_vec[1] + gap_vec[1])
        right_idx = i + rows_per_side
        for j in range(wells_per_row):
            coords[right_idx][j] = (row_origin_right[0] + j * step_well[0],
                                    row_origin_right[1] + j * step_well[1])
    return coords

def build_maps():
    return {
        "liss": (309.0, 69.0),
        "wash": (300.0, -65.0),
        "s1":   _build_linear((140, 32), (141, 592), 16),
        "d1":   _build_dilute((282, 153), (405, 153), (282, 345)),
        "c1":   _build_card((520, -18), (820, -19), (520, 121)),
    }
# =========================================================================


def run_program(sim: Simulator):
    """main_screen.py::start_simulation icindeki akis."""
    maps = build_maps()

    sim.sim_move_to(*maps["liss"])
    sim.aspirate(1200)

    # Liss -> dilute plate
    for i in range(12):
        sim.sim_move_to(*maps["d1"][i // 8][i % 8])
        sim.dispense(100)

    # Sample -> dilute -> jel cards
    for i in range(12):
        sim.sim_move_to(*maps["s1"][i])
        sim.aspirate(100)

        sim.sim_move_to(*maps["d1"][i // 8][i % 8])
        sim.dispense(100)

        sim.aspirate(100)
        sim.dispense(100)
        sim.aspirate(100)
        sim.dispense(100)
        sim.aspirate(1000)

        for j in range(8):
            sim.sim_move_to(*maps["c1"][i][j])
            sim.dispense(1000 / 8)

        sim.sim_move_to(*maps["wash"])
        sim.aspirate(500)
        sim.dispense(500)
        sim.aspirate(500)
        sim.dispense(500)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--interface", default="socketcan",
                        help="python-can interface (socketcan, virtual, ...)")
    parser.add_argument("--channel", default="can0", help="CAN channel")
    parser.add_argument("--bitrate", type=int, default=500000)
    parser.add_argument("--speed", type=float, default=1.0,
                        help="Hiz carpani (1.0 = normal, 5.0 = 5x hizli)")
    parser.add_argument("--coord-scale", type=float, default=COORD_SCALE,
                        help="Koordinat olcek carpani (orn. 2.0 = tum x/y iki katina)")
    parser.add_argument("--no-bus", action="store_true",
                        help="CAN bus acma, sadece cansend satirlari yazdir")
    args = parser.parse_args()

    bus = None
    if not args.no_bus:
        try:
            bus = can.Bus(interface=args.interface, channel=args.channel,
                          bitrate=args.bitrate)
            print(f"CAN bus initialized: interface={args.interface} channel={args.channel}")
        except Exception as e:
            print(f"Error initializing CAN bus: {e}")
            print("Yalnizca cansend satirlarini yazdiriyorum (--no-bus modu).")
            bus = None

    sim = Simulator(bus=bus, channel=args.channel,
                    speed_multiplier=args.speed,
                    coord_scale=args.coord_scale)

    try:
        run_program(sim)
        print("Simulation finished.")
    except KeyboardInterrupt:
        print("\nStopped by user.")
    finally:
        if bus is not None:
            bus.shutdown()


if __name__ == "__main__":
    main()
