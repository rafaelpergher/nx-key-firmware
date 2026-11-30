#!/usr/bin/env python3
"""NX-KEY - strumento Nexus (PC offline): chiave radice, clienti, emissione token, revoche.

  nxkey_tool.py init-root                         crea la chiave radice (una sola volta) e nxk_root_pub.c
  nxkey_tool.py customer --cid 1001 --name "Cliente Demo"
  nxkey_tool.py issue --cid 1001 --tech "Mario Rossi" --pin 4821 --port /dev/tty.usbmodemXXX [--revoke] [--days 730]
  nxkey_tool.py revoke --serial 123               segna il token come revocato nel registro
  nxkey_tool.py revfile --cid 1001                file firmato da mettere sulla chiavetta di aggiornamento
  nxkey_tool.py reset-auth --port ...             rimette vuoto un token tornato in fabbrica (nuova chiave, nuovo numero)
  nxkey_tool.py list

La chiave radice (nexus_root.pem) resta SOLO sul PC offline. Le schede contengono solo la chiave pubblica.
"""
import argparse, datetime, getpass, hashlib, json, os, secrets, struct, sys
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature, Prehashed
from cryptography.hazmat.primitives import hashes, serialization

HERE = os.path.dirname(os.path.abspath(__file__))
STORE = os.environ.get("NXKEY_STORE", os.path.join(HERE, "nexus_keys"))
CERT_MAGIC, REV_MAGIC = 0x314B584E, 0x524B584E
F_REVOKE, F_TEST = 0x01, 0x02
SOF_REQ, SOF_RSP = 0xA5, 0x5A
CMD = dict(INFO=1, PIN=2, AUTH=3, SETPIN=4, FACT_INIT=0x10, FACT_CERT=0x11, FACT_RESET=0x12)
EPOCH = datetime.date(2000, 1, 1)


# ---------------------------------------------------------------- crittografia
def days(d=None):
    return ((d or datetime.date.today()) - EPOCH).days

def pub_raw(key):
    n = key.public_key().public_numbers()
    return n.x.to_bytes(32, "big") + n.y.to_bytes(32, "big")

def sign_raw(priv, data):
    """firma ECDSA P-256 su SHA-256(data) in formato r|s (come uECC e ATECC608B)"""
    der = priv.sign(hashlib.sha256(data).digest(), ec.ECDSA(Prehashed(hashes.SHA256())))
    r, s = decode_dss_signature(der)
    return r.to_bytes(32, "big") + s.to_bytes(32, "big")

def make_cert(priv, serial, cid, flags, issued, expires, name, company, pub):
    body = struct.pack("<IBBHIIII", CERT_MAGIC, 1, flags, 0, serial, cid, issued, expires)
    body += name.encode()[:24].ljust(24, b"\0") + company.encode()[:24].ljust(24, b"\0") + pub + bytes(8)
    assert len(body) == 144
    return body + sign_raw(priv, body)

def make_revfile(priv, cid, seq, serials):
    d = struct.pack("<IBBHII", REV_MAGIC, 1, 0, len(serials), cid, seq) + b"".join(struct.pack("<I", s) for s in serials)
    return d + sign_raw(priv, d)

def reset_auth(priv, atecc_sn):
    return sign_raw(priv, b"NXK-RSET" + atecc_sn)

def pin_record(pin):
    salt = secrets.token_bytes(16)
    return salt, hashlib.sha256(salt + pin.encode()).digest()

def crc16(d):
    c = 0xFFFF
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


# ---------------------------------------------------------------- archivio (PC offline)
def load_root():
    pem = open(os.path.join(STORE, "nexus_root.pem"), "rb").read()
    pw = os.environ.get("NXKEY_PASS") or getpass.getpass("Password chiave radice: ")
    return serialization.load_pem_private_key(pem, pw.encode() or None)

def reg_load():
    p = os.path.join(STORE, "registro.json")
    return json.load(open(p)) if os.path.exists(p) else {"next_serial": 1, "customers": {}, "tokens": {}, "rev_seq": {}}

def reg_save(r):
    json.dump(r, open(os.path.join(STORE, "registro.json"), "w"), indent=2, ensure_ascii=False)

def c_array(name, b):
    rows = ",\n    ".join(", ".join(f"0x{x:02X}" for x in b[i:i + 16]) for i in range(0, len(b), 16))
    return f"#include <stdint.h>\nconst uint8_t {name}[{len(b)}] = {{\n    {rows}\n}};\n"


# ---------------------------------------------------------------- token reale (USB CDC)
class Token:
    def __init__(self, port):
        import serial
        self.s = serial.Serial(port, 115200, timeout=2)

    def cmd(self, c, payload=b""):
        f = bytes([SOF_REQ, c]) + struct.pack("<H", len(payload)) + payload
        self.s.write(f + struct.pack("<H", crc16(f[1:])))
        h = self.s.read(4)
        if len(h) != 4 or h[0] != SOF_RSP:
            raise IOError("nessuna risposta dal token")
        n = struct.unpack("<H", h[2:4])[0]
        rest = self.s.read(n + 2)
        if crc16(h[1:] + rest[:n]) != struct.unpack("<H", rest[n:])[0]:
            raise IOError("CRC errato")
        return h[1], rest[:n]


# ---------------------------------------------------------------- comandi
def cmd_init_root(a):
    os.makedirs(STORE, exist_ok=True)
    p = os.path.join(STORE, "nexus_root.pem")
    if os.path.exists(p):
        sys.exit("La chiave radice esiste gia': non si rigenera (tutte le schede usano quella pubblica).")
    key = ec.generate_private_key(ec.SECP256R1())
    pw = os.environ.get("NXKEY_PASS") or getpass.getpass("Nuova password chiave radice: ")
    enc = serialization.BestAvailableEncryption(pw.encode()) if pw else serialization.NoEncryption()
    open(p, "wb").write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, enc))
    open(os.path.join(STORE, "nxk_root_pub.c"), "w").write(c_array("NXK_ROOT_PUB", pub_raw(key)))
    reg_save(reg_load())
    print("Chiave radice creata. nxk_root_pub.c va nel firmware della scheda e del token.")

def cmd_customer(a):
    r = reg_load()
    r["customers"][str(a.cid)] = a.name
    reg_save(r)
    print(f"Cliente {a.cid} = {a.name}")

def cmd_issue(a):
    r = reg_load()
    cid = 0 if a.test else a.cid
    company = "NEXUS COLLAUDO" if a.test else r["customers"].get(str(cid))
    if company is None:
        sys.exit("Cliente non registrato: usare prima 'customer'.")
    if not (4 <= len(a.pin) <= 8 and a.pin.isdigit()):
        sys.exit("PIN: da 4 a 8 cifre.")
    root = load_root()
    tok = Token(a.port)
    st, d = tok.cmd(CMD["FACT_INIT"])
    if st:
        sys.exit(f"Token non vuoto o errore ATECC (stato {st}). Per riemetterlo: reset-auth.")
    atecc_sn, pub = d[:9], d[9:73]
    serial = r["next_serial"]
    flags = (F_REVOKE if a.revoke else 0) | (F_TEST if a.test else 0)
    exp = days() + a.days if a.days else 0
    cert = make_cert(root, serial, cid, flags, days(), exp, a.tech, company, pub)
    salt, ph = pin_record(a.pin)
    st, _ = tok.cmd(CMD["FACT_CERT"], cert + salt + ph)
    if st:
        sys.exit(f"Il token ha rifiutato il certificato (stato {st}).")
    r["tokens"][str(serial)] = dict(cid=cid, tecnico=a.tech, cliente=company, flags=flags, emesso=str(datetime.date.today()),
                                    scadenza=str(EPOCH + datetime.timedelta(days=exp)) if exp else "", atecc=atecc_sn.hex(),
                                    revocato=False)
    r["next_serial"] = serial + 1
    reg_save(r)
    print(f"Token emesso: NXK-{serial:05d}  (incidere sulla PCB)  cliente {cid} {company}, tecnico {a.tech}")

def cmd_revoke(a):
    r = reg_load()
    t = r["tokens"].get(str(a.serial))
    if not t:
        sys.exit("Token sconosciuto.")
    t["revocato"] = True
    t["revoca_data"] = str(datetime.date.today())
    reg_save(r)
    print(f"NXK-{a.serial:05d} revocato. Generare il file con: revfile --cid {t['cid']}")

def cmd_revfile(a):
    r = reg_load()
    serials = sorted(int(s) for s, t in r["tokens"].items() if t["cid"] == a.cid and t["revocato"])
    seq = r["rev_seq"].get(str(a.cid), 0) + 1
    r["rev_seq"][str(a.cid)] = seq
    data = make_revfile(load_root(), a.cid, seq, serials)
    out = a.out or f"NXKREV_{a.cid}.bin"
    open(out, "wb").write(data)
    reg_save(r)
    print(f"{out}: {len(serials)} token revocati per il cliente {a.cid} (sequenza {seq})")

def cmd_reset_auth(a):
    tok = Token(a.port)
    st, d = tok.cmd(CMD["INFO"])
    sn = d[4:13]
    st, _ = tok.cmd(CMD["FACT_RESET"], reset_auth(load_root(), sn))
    print("Token rimesso vuoto: riemettere con 'issue' (nuova chiave e nuovo numero)." if st == 0 else f"Errore {st}")

def cmd_list(a):
    r = reg_load()
    for cid, n in r["customers"].items():
        print(f"cliente {cid}: {n}")
    for s, t in sorted(r["tokens"].items(), key=lambda x: int(x[0])):
        print(f"NXK-{int(s):05d}  cid {t['cid']:<6} {t['tecnico']:<24} {'REVOCATO' if t['revocato'] else ''}")

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="c", required=True)
    s.add_parser("init-root").set_defaults(f=cmd_init_root)
    q = s.add_parser("customer"); q.add_argument("--cid", type=int, required=True); q.add_argument("--name", required=True); q.set_defaults(f=cmd_customer)
    q = s.add_parser("issue"); q.add_argument("--cid", type=int, default=0); q.add_argument("--tech", required=True)
    q.add_argument("--pin", required=True); q.add_argument("--port", required=True); q.add_argument("--days", type=int, default=730)
    q.add_argument("--revoke", action="store_true"); q.add_argument("--test", action="store_true"); q.set_defaults(f=cmd_issue)
    q = s.add_parser("revoke"); q.add_argument("--serial", type=int, required=True); q.set_defaults(f=cmd_revoke)
    q = s.add_parser("revfile"); q.add_argument("--cid", type=int, required=True); q.add_argument("--out"); q.set_defaults(f=cmd_revfile)
    q = s.add_parser("reset-auth"); q.add_argument("--port", required=True); q.set_defaults(f=cmd_reset_auth)
    s.add_parser("list").set_defaults(f=cmd_list)
    a = p.parse_args()
    a.f(a)

if __name__ == "__main__":
    main()
