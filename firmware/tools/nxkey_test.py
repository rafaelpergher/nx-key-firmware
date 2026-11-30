#!/usr/bin/env python3
"""NX-KEY - collaudo del token collegato al PC (solo lettura, non modifica il token).

  python3 nxkey_test.py                 trova il token e legge stato e numero di serie dell'ATECC608B
  python3 nxkey_test.py --port /dev/tty.usbmodemXXXX
  python3 nxkey_test.py --dfu           (firmware di sviluppo) riavvia il token nel bootloader USB per riprogrammarlo

Richiede pyserial:  pip3 install pyserial
"""
import argparse, glob, struct, sys, time

SOF_REQ, SOF_RSP = 0xA5, 0x5A
STATI = {0: "vuoto (da emettere)", 1: "emesso", 2: "PIN bloccato"}
ESITI = ["OK", "trama errata", "comando sconosciuto", "PIN errato", "PIN bloccato", "serve il PIN",
         "non emesso", "gia' emesso", "certificato non valido", "errore ATECC608B", "autorizzazione non valida"]


def crc16(d):
    c = 0xFFFF
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def trova_porta():
    p = sorted(glob.glob("/dev/tty.usbmodem*") + glob.glob("/dev/ttyACM*"))
    if not p:
        sys.exit("Token non trovato: collegarlo e verificare che il LED lampeggi.")
    return p[0]


def comando(s, cmd, payload=b""):
    body = struct.pack("<BH", cmd, len(payload)) + payload
    s.reset_input_buffer()
    s.write(bytes([SOF_REQ]) + body + struct.pack("<H", crc16(body)))
    h = s.read(4)
    if len(h) < 4 or h[0] != SOF_RSP:
        sys.exit("Nessuna risposta dal token.")
    n = struct.unpack("<H", h[2:4])[0]
    rest = s.read(n + 2)
    if len(rest) < n + 2 or struct.unpack("<H", rest[n:])[0] != crc16(h[1:] + rest[:n]):
        sys.exit("Risposta del token incompleta o con CRC errato.")
    return h[1], rest[:n]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--dfu", action="store_true")
    a = ap.parse_args()
    import serial
    port = a.port or trova_porta()
    with serial.Serial(port, 115200, timeout=2) as s:
        time.sleep(0.1)
        if a.dfu:
            st, _ = comando(s, 0x7E)
            if st != 0:
                sys.exit("Il firmware installato non e' di sviluppo: usare l'ST-Link sul TC2030.")
            print("Token riavviato nel bootloader USB. Ora:  dfu-util -a 0 -s 0x08000000:leave -D nx-key.bin")
            return
        st, d = comando(s, 0x01)
        if st != 0:
            sys.exit("INFO rifiutato: " + ESITI[st] if st < len(ESITI) else str(st))
        print(f"Porta            {port}")
        print(f"Protocollo       v{d[0]}")
        print(f"Stato            {STATI.get(d[1], d[1])}")
        print(f"Tentativi PIN    {d[2]}")
        sn = d[4:13]
        if sn == bytes(9):
            print("ATECC608B        NON RISPONDE (controllare U4, R3 e saldature SDA/SCL)")
        else:
            print(f"ATECC608B        OK, seriale {sn.hex().upper()}")
        if d[1] != 0:
            serial_no, cid = struct.unpack("<II", d[16 + 8:16 + 16])
            nome = d[16 + 24:16 + 48].split(b"\0")[0].decode(errors="replace")
            print(f"Token            NXK-{serial_no:05d}  cliente {cid}  tecnico {nome}")


if __name__ == "__main__":
    main()
