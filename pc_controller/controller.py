import argparse
import os
import struct
import sys
import time
import serial

# --- Protokol Sabitleri (STM32 protocol.h ile birebir uyumlu) ---
SOF1 = 0xAA
SOF2 = 0x55
CRC32_POLY = 0x04C11DB7
CRC32_INIT = 0xFFFFFFFF
HEARTBEAT_PERIOD_S = 0.05  # 50 ms (20 Hz) -> STM32 500 ms timeout'a dusmez

# --- WASD Rover Kontrol Haritasi: (fl, fr, rl, rr) [0..255] ---
KEY_MAP = {
    "w": ("ILERI",      (255, 255, 255, 255)),
    "s": ("YAVAS/GERI", (80,  80,  80,  80)),
    "a": ("SOLA DON",   (60,  255, 60,  255)),
    "d": ("SAGA DON",   (255, 60,  255, 60)),
    " ": ("DUR",        (0,   0,   0,   0)),
}


def stm32_crc32_mpeg2(data: bytes) -> int:
    """
    STM32F4 donanimsal CRC-32/MPEG-2 hesaplayici.
    Ilk 12 byte'i little-endian 3 adet uint32_t word olarak isler
    (HAL_CRC_Calculate(&hcrc, crcWords, 3U) ile birebir aynidir).
    """
    if len(data) % 4 != 0:
        raise ValueError("Veri uzunlugu 4 byte'in kati olmalidir.")

    crc = CRC32_INIT
    words = struct.unpack(f"<{len(data) // 4}I", data)

    for word in words:
        crc ^= word
        for _ in range(32):
            if crc & 0x80000000:
                crc = ((crc << 1) ^ CRC32_POLY) & 0xFFFFFFFF
            else:
                crc = (crc << 1) & 0xFFFFFFFF

    return crc


def build_packet(seq: int, fl: int, fr: int, rl: int, rr: int, corrupt_crc: bool = False) -> bytes:
    """16 byte binary LedCmdPacket_t olusturur."""
    payload = struct.pack(
        "<BBHHHHH",
        SOF1,
        SOF2,
        seq & 0xFFFF,
        fl & 0xFFFF,
        fr & 0xFFFF,
        rl & 0xFFFF,
        rr & 0xFFFF,
    )
    crc = stm32_crc32_mpeg2(payload)
    if corrupt_crc:
        crc ^= 0x00000001  # Bilerek 1 bit boz (CRC hata testi icin)

    return payload + struct.pack("<I", crc)


class KeyReader:
    """Windows (msvcrt) ve Linux (termios) icin bloklamayan anlik tus okuyucu."""

    def __init__(self):
        self.is_windows = os.name == "nt"
        self._old_settings = None

    def __enter__(self):
        if not self.is_windows:
            import termios
            import tty
            self._fd = sys.stdin.fileno()
            self._old_settings = termios.tcgetattr(self._fd)
            tty.setcbreak(self._fd)
        return self

    def __exit__(self, exc_type, exc_val, exc_tb):
        if not self.is_windows and self._old_settings is not None:
            import termios
            termios.tcsetattr(self._fd, termios.TCSADRAIN, self._old_settings)

    def read_key(self):
        if self.is_windows:
            import msvcrt
            if msvcrt.kbhit():
                ch = msvcrt.getch()
                try:
                    return ch.decode("utf-8").lower()
                except UnicodeDecodeError:
                    return None
            return None
        else:
            import select
            dr, _, _ = select.select([sys.stdin], [], [], 0)
            if dr:
                return sys.stdin.read(1).lower()
            return None


def main():
    parser = argparse.ArgumentParser(description="STM32 Rover LED PWM UART Kontrolcusu")
    parser.add_argument("--port", required=True, help="Seri port (orn. COM3 veya /dev/ttyACM0)")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (varsayilan: 115200)")
    args = parser.parse_args()

    print(f"[INFO] {args.port} @ {args.baud} bps aciliyor...")
    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.05)
    except serial.SerialException as exc:
        print(f"[HATA] Port acilamadi: {exc}")
        sys.exit(1)

    print("--------------------------------------------------")
    print(" W: Ileri | S: Yavas | A: Sol | D: Sag | Space: Dur")
    print(" E: Bozuk CRC Testi  | Q: Cikis (500ms Timeout Testi)")
    print("--------------------------------------------------")

    seq = 0
    mode_name = "DUR"
    targets = (0, 0, 0, 0)
    next_send = time.monotonic()

    try:
        with KeyReader() as reader:
            while True:
                key = reader.read_key()
                if key is not None:
                    if key == "q":
                        print("\n[INFO] Cikis yapildi. STM32 500 ms icinde SafeStop'a gecmeli.")
                        break
                    elif key == "e":
                        bad_pkt = build_packet(seq, *targets, corrupt_crc=True)
                        ser.write(bad_pkt)
                        seq = (seq + 1) & 0xFFFF
                        print(f"\n[TEST] Bozuk CRC paketi gonderildi (seq={seq - 1})")
                    elif key in KEY_MAP:
                        mode_name, targets = KEY_MAP[key]

                now = time.monotonic()
                if now >= next_send:
                    pkt = build_packet(seq, *targets)
                    ser.write(pkt)
                    sys.stdout.write(
                        f"\r[TX] seq={seq:5d} | mod={mode_name:<10} | "
                        f"FL={targets[0]:3d} FR={targets[1]:3d} RL={targets[2]:3d} RR={targets[3]:3d}"
                    )
                    sys.stdout.flush()
                    seq = (seq + 1) & 0xFFFF
                    next_send = now + HEARTBEAT_PERIOD_S

                time.sleep(0.005)
    except KeyboardInterrupt:
        print("\n[INFO] Ctrl+C ile durduruldu.")
    finally:
        ser.close()


if __name__ == "__main__":
    main()