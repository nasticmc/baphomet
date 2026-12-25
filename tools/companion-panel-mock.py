#!/usr/bin/env python3
"""A pretend Baphomet web companion, for working on the pages without a device.

    python3 tools/companion-panel-mock.py [--port 8080]

then open http://127.0.0.1:8080/. With --setup-network it
starts with no Wi-Fi saved, as on the open setup network, and answers phones'
connectivity checks the way the captive portal does (landing page at /portal). It serves
src/helpers/web/companion/*.html straight from disk (reload to see edits) and answers
the same /login, /api/command and /api/farscape requests as the firmware, with made-up
contacts and a message heard every few seconds. Not used by the firmware build.
"""
import argparse
import hashlib
import json
import pathlib
import random
import re
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

from animal_catalogue import ANIMALS, PET_EDITIONS, TILES
from release_version import versions

SERENITY, MESHCORE = versions()
BUILD = "heltec_v4_companion_radio_web"
OTA_SIZE = 6553600
ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGES = ROOT / "src/helpers/web/companion"
MAX_TEXT_LEN = 160
HISTORY = 400
MAX_CONTACTS = 350

lock = threading.Lock()
dev = {
    "boot": random.randint(1, 2**31),
    "rev": 0,
    "cfg": 0,             # bumped when the channels or settings are saved, by anyone (MyMesh::saveChannels/savePrefs)
    "ctr": 0,             # bumped when the contacts are saved (MyMesh::saveContacts)
    "rd": 0,              # read marks shared by every browser and the device's screen (FarscapeWeb::markRead)
    "reads": {"floor": 0, "c": {}, "d": {}},
    "seq": 0,
    "name": "Baphomet Test",
    "key": hashlib.sha256(b"self").hexdigest(),
    "password": "",
    "token": "",
    "ssid": "HomeNet",
    "setup_allowed": True,
    "ap_always": False,
    "ap_pwd": "",
    "connect_at": 0,      # when a newly saved Wi-Fi counts as connected (a few seconds, as on a device)
    "linger_until": 0,    # the setup network stays up a while for whoever set Wi-Fi up from it
    "setup_network": False,
    "portal_done": set(),
    "tz": 0,
    "channels": [{"i": 0, "name": "Public"}, {"i": 1, "name": "#local"}],
    "manual_add": False,
    "app_connected": False,
    "radio": {"freq": 915.0, "bw": 250.0, "sf": 10, "cr": 5, "tx": 22, "minTx": -9, "maxTx": 22,
              "hash": 1, "repeat": False, "minFreq": 150, "maxFreq": 960,
              "bandwidths": [7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000]},
    "autoadd_config": 0,
    "autoadd_hops": 0,
    "history": [],
    # the MQTT bridge (FARSCAPE_MQTT_BRIDGE builds: the T-Deck); "unlocked" is the hidden /mqtt page being on
    "mqtt": {"unlocked": False, "enabled": False, "host": "", "port": 1883, "username": "", "password": "",
             "secret": "LVSITANOS", "delay": 500, "source": "sent", "toLora": True},
}
NAMES = ["Alice", "Bob 🚲", "Desk Node", "Hilltop Repeater", "Cafe Room", "Weather Sensor", "Carol"]
TYPES = [1, 1, 1, 2, 3, 4, 1]
CONTACTS = [
    {"key": hashlib.sha256(n.encode()).hexdigest(), "name": n, "type": t,
     "heard": int(time.time()) - random.randint(60, 90000), "direct": random.random() < 0.5, "fav": n == "Alice"}
    for n, t in zip(NAMES, TYPES)
]
CHATTER = ["anyone on?", "heard you 5/5", "@[Baphomet Test] are you there?", "testing from the hill",
           "rain on the way", "morning all", "great signal today, three hops to the coast"]


dev["away"] = None
dev["lastReply"] = ""
display = [60, 0, 0, 0, 0, 1, 1, 0]


def add(**m):
    dev["seq"] += 1
    dev["rev"] += 1
    m.update(seq=dev["seq"], rev=dev["rev"])
    m.setdefault("ts", int(time.time()))
    m.setdefault("out", False)
    if not m["out"]:
        m.update(rssi=-91, snr=6.25, hops=2, received=m["ts"])
    dev["history"].append(m)
    away = dev["away"]
    if (away and not m["out"] and not m["text"].startswith("[Auto] ")
            and any(c["key"] == m.get("peer") and c["type"] == 1 for c in CONTACTS)
            and away["to"] in ("all", "d" + m["peer"])):
        add(peer=m["peer"], name=dev["name"], text="[Auto] " + away["text"], out=True, st="pending")
        if not away["always"]:
            dev["away"] = None
        dev["lastReply"] = "Reply submitted to radio"
        dev["cfg"] += 1
    del dev["history"][:-HISTORY]
    return m


def touch(m):
    dev["rev"] += 1
    m["rev"] = dev["rev"]


def mqtt_reply():
    """As MyMesh::handleBridgeApi's GET reply."""
    m = dev["mqtt"]
    connected = m["enabled"] and bool(m["host"]) and wifi_connected()
    state = ("off" if not m["enabled"] else "no broker set" if not m["host"] else "connected" if connected
             else "waiting for Wi-Fi")
    return {"enabled": m["enabled"], "host": m["host"], "port": m["port"], "username": m["username"],
            "password": bool(m["password"]), "secret": "" if m["secret"] == "LVSITANOS" else m["secret"], "delay": m["delay"], "source": m["source"],
            "toLora": m["toLora"], "repeat": False, "topic": "meshcore/bridge/packets", "wifi": wifi_connected(),
            "connected": connected, "state": state, "sent": 12 if connected else 0, "received": 30 if connected else 0,
            "rejected": 0}


def mqtt_apply(text):
    """As applyBridgeText: "key=value" lines onto a copy of the settings. Returns (settings, error)."""
    m = dict(dev["mqtt"])
    for line in text.split("\n"):
        line = line.rstrip("\r")
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        printable = all(ord(c) >= 0x20 and ord(c) != 0x7f for c in v)
        if k == "enabled":
            m["enabled"] = v[:1] == "1"
        elif k == "host":
            if not re.fullmatch(r"[A-Za-z0-9._-]*", v) or len(v) >= 64:
                return None, "use a host name or address only, without http:// or a port"
            m["host"] = v
        elif k == "port":
            n = int(v) if v.isdigit() else 0
            if not 1 <= n <= 65535:
                return None, "use a port from 1 to 65535"
            m["port"] = n
        elif k == "username":
            if len(v.encode()) >= 65 or not printable:
                return None, "username too long"
            m["username"] = v
        elif k == "password":
            if len(v.encode()) >= 96 or not printable:
                return None, "password too long"
            m["password"] = v
        elif k == "secret":
            if len(v.encode()) >= 16 or not printable:
                return None, "use a bridge secret of up to 15 characters"
            m["secret"] = v or "LVSITANOS"  # empty: the default
        elif k == "delay":
            n = int(v) if v.isdigit() else -1
            if not 0 <= n <= 10000:
                return None, "use a delay from 0 to 10000 ms"
            m["delay"] = n
        elif k == "source":
            if v not in ("sent", "heard"):
                return None, "source is sent or heard"
            m["source"] = v
        elif k == "toLora":
            m["toLora"] = v[:1] == "1"
    return m, None


def wifi_connected():
    return bool(dev["ssid"]) and time.time() >= dev["connect_at"]


def setup_network_up():
    if dev["ap_always"]:
        return True
    return dev["setup_allowed"] and (not wifi_connected() or time.time() < dev["linger_until"])


# ---------- the captive portal: what a phone's connectivity check gets back, as WebPanelServer.cpp answers it
APPLE_SUCCESS = "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>"
PROBES = {
    "/hotspot-detect.html": (200, "text/html", APPLE_SUCCESS),
    "/library/test/success.html": (200, "text/html", APPLE_SUCCESS),
    "/generate_204": (204, None, ""),
    "/gen_204": (204, None, ""),
    "/connecttest.txt": (200, "text/plain", "Microsoft Connect Test"),
    "/ncsi.txt": (200, "text/plain", "Microsoft NCSI"),
    "/success.txt": (200, "text/plain", "success\n"),
    "/canonical.html": (200, "text/html",
                        '<meta http-equiv="refresh" content="0;url=https://support.mozilla.org/kb/captive-portal"/>'),
}


def chatter():
    while True:
        time.sleep(random.uniform(4, 9))
        with lock:
            if random.random() < 0.7:
                add(ch=random.choice(dev["channels"])["i"], name=random.choice(["Alice", "Bob 🚲", "Carol"]),
                    text=random.choice(CHATTER))
            else:
                c = random.choice([c for c in CONTACTS if c["type"] == 1])
                add(peer=c["key"], name=c["name"], text=random.choice(CHATTER))
            for m in dev["history"]:  # acks arrive for pending direct messages
                if m.get("st") == "pending" and random.random() < 0.8:
                    m["st"] = "delivered" if random.random() < 0.8 else "unconfirmed"
                    touch(m)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def send(self, code, body, ctype="application/json; charset=utf-8"):
        data = body if isinstance(body, bytes) else (body if isinstance(body, str) else json.dumps(body)).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def send_page(self, name):
        """As sendCachedPage: the browser keeps the page and asks each time whether it changed."""
        data = (PAGES / name).read_bytes()
        tag = '"' + hashlib.sha256(data).hexdigest()[:16] + '"'
        same = tag in self.headers.get("If-None-Match", "")
        self.protocol_version = "HTTP/1.1"  # as the radio answers; browsers ignore an ETag from HTTP/1.0
        self.send_response(304 if same else 200)
        self.send_header("Connection", "close")
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("ETag", tag)
        self.send_header("Content-Length", "0" if same else str(len(data)))
        self.end_headers()
        if not same:
            self.wfile.write(data)

    def authed(self):
        return dev["token"] and self.headers.get("X-Auth-Token") == dev["token"]

    def redirect(self, where):
        self.send_response(303)
        self.send_header("Location", where)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", "0")
        self.end_headers()

    def portal_answer(self, path):
        """As WebPanelServer::answerPortalRequest: True when answered. The mock has no setup
        network, so any Host other than its own address (127.0.0.1, localhost) counts as
        another site's while --setup-network is on and the setup network is up."""
        if not dev["setup_network"] or not setup_network_up():
            return False
        host = (self.headers.get("Host") or "").split(":")[0].lower()
        own = self.server.server_address[0]
        if not host or host in (own, "localhost") or host.endswith(".local"):
            return False
        port = self.server.server_address[1]
        if self.client_address[0] in dev["portal_done"]:
            apple = host.endswith("apple.com") or host.endswith("appleiphonecell.com")
            probe = PROBES.get(path) or (PROBES["/hotspot-detect.html"] if apple else None)
            if probe:
                code, ctype, text = probe
                if code == 204:
                    self.send_response(204)
                    self.send_header("Cache-Control", "no-store")
                    self.end_headers()
                else:
                    self.send(code, text.encode(), ctype)
                return True
            where = "http://%s:%d/" % (own, port)
        else:
            where = "http://%s:%d/portal" % (own, port)
        self.send_response(302)
        self.send_header("Location", where)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", "0")
        self.end_headers()
        return True

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/" and self.portal_answer(url.path):
            return
        if url.path == "/":
            return self.send_page("login.html")
        if url.path == "/portal":
            return self.send(200, (PAGES / "portal.html").read_bytes(), "text/html; charset=utf-8")
        if url.path == "/app":
            return self.send_page("app.html")
        if url.path == "/mqtt":
            if not dev["mqtt"]["unlocked"]:
                return self.send(404, b"Not found", "text/plain")
            return self.send(200, (PAGES / "mqtt.html").read_bytes(), "text/html; charset=utf-8")
        if url.path == "/baphomet.svg":
            return self.send(200, (ROOT / "docs/_assets/baphomet.svg").read_bytes(), "image/svg+xml")
        if url.path == "/favicon.ico":
            return self.send(200, (ROOT / "docs/_assets/baphomet.png").read_bytes(), "image/png")
        if url.path == "/api/farscape":
            return self.api(False, parse_qs(url.query), b"")
        if self.portal_answer(url.path):
            return
        self.send(404, b"Not found", "text/plain")

    def do_POST(self):
        url = urlparse(self.path)
        body = self.body()
        if url.path == "/portal":
            if dev["setup_network"] and setup_network_up():
                dev["portal_done"].add(self.client_address[0])
            return self.redirect("/portal?done=1")
        if url.path == "/login":
            if body.decode() != dev["password"]:
                return self.send(401, b"Bad password", "text/plain")
            if not dev["token"]:
                dev["token"] = "%032X" % random.getrandbits(128)
            return self.send(200, dev["token"].encode(), "text/plain")
        if url.path == "/mock/app-rename":
            # mock only: a MeshCore app renames the first contact (CMD_ADD_UPDATE_CONTACT), with no sign-in
            with lock:
                CONTACTS[0]["name"] = body.decode() or "Renamed"
                dev["ctr"] += 1
            return self.send(200, {"ok": True})
        if url.path == "/mock/app-channel":
            # mock only: a MeshCore app sets a channel (CMD_SET_CHANNEL), with no sign-in, for checking the page picks it up
            with lock:
                used = {c["i"] for c in dev["channels"]}
                i = next(i for i in range(40) if i not in used)
                dev["channels"].append({"i": i, "name": body.decode() or "#from-app"})
                dev["cfg"] += 1
            return self.send(200, {"ok": True, "i": i})
        if url.path == "/mock/mqtt-unlock":
            # mock only: the T-Deck's hidden Device row (type "skippy" there), ?on=0 or 1, with no sign-in
            on = parse_qs(url.query).get("on", ["1"])[0] == "1"
            with lock:
                dev["mqtt"]["unlocked"] = on
            return self.send(200, {"ok": True})
        if not self.authed():
            return self.send(401, b"Unauthorized", "text/plain")
        if url.path == "/api/command":
            return self.send(200, self.cli(body.decode()).encode(), "text/plain")
        if url.path == "/api/farscape":
            return self.api(True, parse_qs(url.query), body)
        if url.path == "/api/firmware-update":
            build = self.headers.get("X-Firmware-Build")
            digest = self.headers.get("X-Firmware-SHA256")
            if (build or digest) and (build != BUILD or digest != hashlib.sha256(body).hexdigest()):
                return self.send(400, b"Wrong board or checksum", "text/plain")
            if not 0 < len(body) <= OTA_SIZE or body[0] != 0xe9:
                return self.send(400, b"Invalid firmware", "text/plain")
            return self.send(200, b"OK", "text/plain")
        self.send(404, b"Not found", "text/plain")

    def cli(self, cmd):
        with lock:
            if cmd.startswith("set "):
                dev["cfg"] += 1
            for key, field in (("invert", "screenInvert"), ("auto_off_blank", "screenOff")):
                if cmd.startswith("set ui." + key + " "):
                    dev[field] = int(cmd.split()[-1] == "1")
                    return "> now " + str(dev[field])
            if cmd.startswith("set name "):
                dev["name"] = cmd[9:][:31]
                return "OK"
            if cmd.startswith("set wifi.ssid "):
                was_up = setup_network_up()
                dev["ssid"] = cmd[14:]
                dev["connect_at"] = time.time() + 4
                # as on a device: the setup network stays a few minutes for whoever is on it
                dev["linger_until"] = time.time() + 300 if was_up else 0
                return "OK - connecting to " + dev["ssid"]
            if cmd.startswith("set wifi.pwd"):
                return "OK"
            if cmd == "set wifi.clear":
                dev["ssid"] = ""
                return "OK - Wi-Fi forgotten"
            if cmd == "set setup.ap always":
                if len(dev["ap_pwd"]) < 8:
                    return "Err - set setup.ap.pwd first (8 to 63 characters)"
                dev["ap_always"] = True
                dev["setup_allowed"] = True
                return "OK - the device's network stays on"
            if cmd in ("set setup.ap on", "set setup.ap off"):
                dev["setup_allowed"] = cmd.endswith("on")
                dev["ap_always"] = False
                return "OK"
            if cmd.startswith("set setup.ap.pwd"):
                pwd = cmd[17:]
                if not pwd and dev["ap_always"]:
                    return "Err - turn off always first (set setup.ap on)"
                if pwd and not (8 <= len(pwd) <= 63 and all(0x20 <= ord(c) <= 0x7E for c in pwd)):
                    return "Err - use 8 to 63 characters (letters, digits, symbols)"
                dev["ap_pwd"] = pwd
                return "OK"
            if cmd == "get web.tz":
                return "> UTC" + tz_text(dev["tz"])
            if cmd.startswith("set web.tz "):
                m = re.fullmatch(r"([+-]?)(\d+)(?::(\d\d))?", cmd[11:])
                minutes = None
                if m:
                    minutes = (int(m.group(2)) * 60 + int(m.group(3) or 0)) * (-1 if m.group(1) == "-" else 1)
                if minutes is None or int(m.group(3) or 0) % 15 or int(m.group(3) or 0) >= 60 or not -720 <= minutes <= 840:
                    return "Err - use hours from UTC, like +10, -5 or +5:30"
                dev["tz"] = minutes
                return "OK"
            if cmd == "clear web.password":
                dev["password"] = dev["token"] = ""
                return "OK - password removed"
            if cmd.startswith("set web.password "):
                pwd = cmd[17:]
                if not 4 <= len(pwd) <= 32:
                    return "Err - use 4 to 32 characters"
                dev["token"] = ""
                dev["password"] = pwd
                return "OK - sign in again with the new password"
            if cmd == "reboot":
                if dev["away"] and not dev["away"]["always"]:
                    dev["away"] = None
                dev["lastReply"] = ""
                dev["boot"] = random.randint(1, 2**31)
                dev["history"].clear()
                dev["rev"] = dev["seq"] = 0
                return "OK"
        return "Unknown command"

    def api(self, post, q, body):
        if not self.authed():
            return self.send(401, b"Unauthorized", "text/plain")
        op = q.get("op", [""])[0]
        arg = lambda k, d=None: q.get(k, [d])[0]
        with lock:
            if post and op == "display":
                try:
                    values = [int(arg(k, "")) for k in "timeout font privacy start end dashboard step partial".split()]
                    if values[6] < 1 or any(not 0 <= v <= maximum for v, maximum in
                                             zip(values, (3600, 2, 1, 23, 23, 1, 60, 255))):
                        raise ValueError
                except ValueError:
                    return self.send(400, {"error": "Invalid display settings"})
                display[:] = values
                return self.send(200, {"ok": True})
            if post and op == "rollback":
                if body != BUILD.encode():
                    return self.send(400, {"error": "Wrong build"})
                return self.send(200, {"ok": True})
            if post and op == "away":
                mode, to = arg("mode"), arg("to", "")
                if mode == "off":
                    dev["away"] = None
                elif dev["away"]:
                    return self.send(409, {"error": "Turn off the current auto-reply in Settings first"})
                elif (mode not in ("once", "always") or not body or len(body) + 7 > MAX_TEXT_LEN
                      or b"\0" in body or body.decode("utf-8", "ignore").encode() != body):
                    return self.send(400, {"error": "Check reply mode and message length"})
                elif not (mode == "always" and to == "all") and not any(
                        to == "d" + c["key"] and c["type"] == 1 for c in CONTACTS):
                    return self.send(400, {"error": "Choose a saved companion"})
                else:
                    dev["away"] = {"to": to, "always": mode == "always", "text": body.decode()}
                dev["lastReply"] = ""
                dev["cfg"] += 1
                return self.send(200, {"ok": True})
            if not post and op == "presets":
                source = (ROOT / "src/helpers/ui/tdeck/RadioPresets.h").read_text()
                rows = re.findall(r'\{"([^"]+)", ([\d.]+)f, ([\d.]+)f, (\d+), (\d+), (\d+)\}', source)
                return self.send(200, [[name, float(freq), float(bw), int(sf), int(cr), int(size)]
                                       for name, freq, bw, sf, cr, size in rows])
            if post and op == "radio":
                radio = dev["radio"]
                limits = {"freq": (150000, radio["maxFreq"] * 1000), "bw": (7800, 500000), "sf": (5, 12),
                          "cr": (5, 8), "tx": (radio["minTx"], radio["maxTx"]), "hash": (1, 3), "repeat": (0, 1)}
                values = {}
                for key, (low, high) in limits.items():
                    raw = arg(key, "")
                    if len(raw) > 9 or not re.fullmatch(r"-?[0-9]+", raw) or not low <= int(raw) <= high:
                        return self.send(400, {"error": "Invalid radio settings"})
                    values[key] = int(raw)
                if values["bw"] not in radio["bandwidths"]:
                    return self.send(400, {"error": "Invalid radio settings"})
                if values["repeat"] and values["freq"] not in (433000, 869495, 918000):
                    return self.send(400, {"error": "Turn off client repeat for this frequency"})
                values["repeat"] = bool(values["repeat"])
                values["freq"] /= 1000
                values["bw"] /= 1000
                if any(radio[k] != v for k, v in values.items()):
                    radio.update(values)
                    dev["cfg"] += 1
                return self.send(200, {"ok": True})
            if not post and op == "diagnostics":
                tick = int(time.monotonic()) % 86400
                learned = sum(c["direct"] for c in CONTACTS)
                data = dict(boot=dev["boot"], uptime=tick, rx=100+tick//2, tx=20+tick//7, errors=3,
                            failed=1, rxDirect=28, rxFlood=72+tick//2, txDirect=17, txFlood=3+tick//7,
                            dupDirect=2, dupFlood=31, rxMs=65157, txMs=3121, budget=1795000,
                            budgetMax=1800000, queued=0, free=16, offline=2, offlineMax=16, flags=0, cad=1,
                            noise=-108, heap=97000, minHeap=68000, mv=3936, app=0, wifi=-63,
                            build=BUILD, version=SERENITY, mesh=MESHCORE, saved=len(CONTACTS),
                            capacity=MAX_CONTACTS, repeaters=sum(c["type"] == 2 for c in CONTACTS),
                            local=learned//2, routed=learned-learned//2, unknown=len(CONTACTS)-learned,
                            recent=sum(c["heard"] > time.time()-86400 for c in CONTACTS), clock=1,
                            incoming=24, channels=8, pending=1, delivered=11, unconfirmed=1, sendFailed=0,
                            events=[[1,0,4,2,97,-91,6.25],[8,1,3,-1,6,0,0],[9,0,2,-1,36,-115,-7.5],
                                    [27,0,5,0,54,-80,9],[74,2,8,3,46,0,0]])
                data.update({k: dev["radio"][k] for k in ("freq","bw","sf","cr","hash","repeat")})
                data["power"] = dev["radio"]["tx"]
                return self.send(200, data)
            if post and op == "wifi-power":
                if arg("mode") not in ("0","1","2"):
                    return self.send(400,{"error":"Invalid Wi-Fi power mode"})
                dev["powerSave"] = ("none","min","max")[int(arg("mode"))]
                return self.send(200,{"ok":True})
            if op == "pet":
                edition = dev.get("edition",0)
                available = [0] if edition == 4 else [i for i in ANIMALS if not edition or i>>8 == edition-1]
                p = dev.setdefault("pet", dict(enabled=0,host=0,food=60,happy=75,dirt=1,age=15,colour=0,
                    adoption=0,card=0,round=0,wins=0,correct=0,depth=1,meal=0,bonus=0,edition=edition,species=available[0],guestSpecies=0,genes=[0,6,6],
                    stage="Fry",status="Home",sleep=0,phase=0,guest=0,guestColour=4,returning=0,events=8,generation=1,pending=0,canHatch=0,canBreed=0))
                if post:
                    a = arg("action")
                    if a=="enable": p["enabled"]=1
                    elif not p["enabled"]: return self.send(409,{"error":"Enable the pet first"})
                    elif a=="disable" and not (p["phase"] or p["guest"]): p.update(enabled=0,host=0)
                    elif a in ("host","close"): p["host"]=int(a=="host")
                    elif a=="feed":
                        p["food"]=min(100,p["food"]+20)
                        if not p["meal"]: p.update(meal=60,happy=min(100,p["happy"]+3))
                    elif a=="clean":
                        if p["dirt"]: p.update(dirt=0,happy=min(100,p["happy"]+3))
                    elif a=="depth": p["depth"]^=1
                    elif a=="adopt" and any(c["key"]==body.decode() and "🥚" in c["name"] for c in CONTACTS):
                        p.update(adoption=2,status="Choose egg in app")
                    elif a=="cancelEgg": p.update(adoption=0,status="Adoption closed")
                    elif a=="game": p.update(card=5,round=0,wins=0,correct=0)
                    elif a in ("higher","lower") and p["card"] and p["round"]<5:
                        nxt=random.choice([i for i in range(1,10) if i!=p["card"]])
                        win=int((nxt>p["card"])==(a=="higher"))
                        p.update(card=nxt,round=p["round"]+1,wins=p["wins"]+win,correct=win,
                                 happy=min(100,p["happy"]+win))
                    elif a=="colour":
                        p["colour"]=(p["colour"]+1)%6
                        p["genes"][0]=p["colour"]
                    elif a=="species" and edition!=4 and not (p["phase"] or p["pending"] or p["guest"]):
                        if not body.isdigit() or len(body)>3: return self.send(409,{"error":"Invalid animal"})
                        value=int(body)
                        if 768<=value<=771:
                            if edition and value!=767+edition: return self.send(409,{"error":"Invalid habitat"})
                            value=random.choice([i for i in available if value==771 or i>>8==value-768])
                        if value not in available: return self.send(409,{"error":"Invalid animal"})
                        p["species"]=value
                    elif a in ("body","scales","eyes") and not p["phase"] and body.isdigit() and len(body)<=3:
                        if int(body)==7 or int(body)>247: return self.send(409,{"error":"Invalid colour"})
                        p["genes"][("body","scales","eyes").index(a)]=int(body)
                    elif a=="randomColours" and not p["phase"]:
                        p["genes"]=[random.randrange(8,248) for _ in range(3)]
                    elif a=="breed" and p["canBreed"]: p.update(pending=1,canBreed=0)
                    elif a=="hatch" and p["canHatch"]:
                        p.update(generation=p["generation"]+1,pending=0,canHatch=0,age=0,stage="Egg")
                    elif a=="visit": p.update(phase=3,status="Visiting")
                    elif a=="return" and p["guest"]: p.update(guest=0,canHatch=p["pending"])
                    elif a=="recover" and p["phase"]==5: p.update(phase=0,status="Recovered")
                    elif a=="recall": p.update(phase=0,status="Returned")
                    else: return self.send(409,{"error":"Unavailable"})
                shown = p["species"] if p["species"] in available else available[0]
                guest = p["guestSpecies"] if p["guestSpecies"] in available else 0
                result = dict(p, species=shown, guestSpecies=guest,
                         stage=("Baby" if shown else "Fry") if 5<=p["age"]<60 else p["stage"],
                         savedSpecies=p["species"], tile=TILES[shown].hex() if shown else "",
                         guestTile=TILES[guest].hex() if guest and p["guest"] else "",
                         canChange=int(p["enabled"] and not (p["phase"] or p["pending"] or p["guest"])))
                return self.send(200,result)
            if not post and op == "state":
                connected = wifi_connected()
                return self.send(200, {
                    "boot": dev["boot"], "rev": dev["rev"], "cfg": dev["cfg"], "name": dev["name"], "key": dev["key"],
                    "time": int(time.time()), "version": f"v{MESHCORE}-mock",
                    "build": BUILD, "otaSize": OTA_SIZE,
                    "display": display, "paper": True, "battery": 78, "mv": 3936, "uptime": 4530,
                    "signal": -63, "heap": 97000, "noise": -105, "storage": 780000, "rollback": True,
                    "away": dev["away"], "lastReply": dev["lastReply"],
                    "screenInvert": dev.get("screenInvert", 0), "screenOff": dev.get("screenOff", 0),
                    "serenityVersion": SERENITY, "radio": dev["radio"],
                    "wifi": {"powerSave": dev.get("powerSave","min"), "ssid": dev["ssid"], "connected": connected, "ip": "192.168.1.50" if connected else "",
                             "setupNetwork": setup_network_up(),
                             "setupNetworkAllowed": dev["setup_allowed"], "apName": "Baphomet-" + dev["key"][:4].upper(),
                             "apAlways": dev["ap_always"], "apPassword": len(dev["ap_pwd"]) >= 8},
                    "tz": dev["tz"],
                    "passwordRequired": bool(dev["password"]), "historySize": HISTORY,
                    "limits": {"direct": MAX_TEXT_LEN, "channel": MAX_TEXT_LEN - len(dev["name"].encode()) - 2},
                    "contacts": len(CONTACTS), "maxContacts": MAX_CONTACTS, "appConnected": dev["app_connected"],
                    "autoAdd": {"manual": dev["manual_add"], "config": dev["autoadd_config"],
                                "hops": dev["autoadd_hops"]},
                    "mqtt": {"unlocked": dev["mqtt"]["unlocked"]},
                    "channels": dev["channels"]})
            if op == "room-login":
                key = arg("key", "").lower()
                if not re.fullmatch("[a-f0-9]{64}", key):
                    return self.send(400, {"error": "Invalid room key"})
                if not any(c["key"] == key and c["type"] == 3 for c in CONTACTS):
                    return self.send(404, {"error": "Choose a saved room server"})
                room, attempt, ready, result = dev.get("room_login", ("", 0, 0, "idle"))
                if post:
                    if len(body) > 15 or b"\0" in body or body.decode("utf-8", "ignore").encode() != body:
                        return self.send(400, {"error": "Room passwords must be at most 15 UTF-8 bytes"})
                    if time.monotonic() < ready:
                        return self.send(409, {"error": "Another room login is pending"})
                    room, attempt, ready = key, attempt + 1, time.monotonic() + 0.5
                    result = "accepted" if body in (b"", b"cafe") else "rejected"
                    dev["room_login"] = room, attempt, ready, result
                if key != room:
                    return self.send(200, {"id": 0, "state": "idle"})
                return self.send(200, {"id": attempt, "state": "waiting" if time.monotonic() < ready else result})
            if not post and op == "contacts":
                off = int(arg("offset", 0))
                items = CONTACTS[off:off + 4]  # small pages, to exercise paging
                nxt = off + 4 if off + 4 < len(CONTACTS) else None
                return self.send(200, {"total": len(CONTACTS), "items": items, "next": nxt})
            if not post and op == "messages":
                since = int(arg("since", 0))
                items = sorted((({"seq": m["seq"], "rev": m["rev"], "del": True} if m.get("del") else m)
                                for m in dev["history"] if m["rev"] > since), key=lambda m: m["rev"])
                more = len(items) > 25
                items = items[:25]
                cursor = items[-1]["rev"] if items else since
                return self.send(200, {"boot": dev["boot"], "rev": dev["rev"], "cfg": dev["cfg"],
                                       "contacts": len(CONTACTS), "ctr": dev["ctr"], "rd": dev["rd"],
                                       "items": items, "cursor": cursor, "more": more})
            if not post and op == "reads":
                return self.send(200, dict(dev["reads"], rev=dev["rd"]))
            if post and op == "read":
                to, seq = arg("to", ""), int(arg("seq", "0") or 0)
                if not to or seq <= 0:
                    return self.send(400, {"error": "missing conversation or seq"})
                if seq <= dev["seq"]:
                    marks, k = (dev["reads"]["c"], to[1:]) if to[0] == "c" else (dev["reads"]["d"], to[1:17])
                    if marks.get(k, 0) < seq:
                        marks[k] = seq
                        dev["rd"] += 1
                return self.send(200, {"ok": True, "rd": dev["rd"]})
            if post and op == "send":
                to = arg("to", "")
                text = body.decode("utf-8")
                if to.startswith("c"):
                    limit = MAX_TEXT_LEN - len(dev["name"].encode()) - 2
                    if len(body) > limit:
                        return self.send(400, {"error": "text too long for one channel message"})
                    add(ch=int(to[1:]), name=dev["name"], text=text, out=True)
                else:
                    c = next((c for c in CONTACTS if c["key"] == to[1:]), None)
                    if not c:
                        return self.send(404, {"error": "no such contact"})
                    if len(body) > MAX_TEXT_LEN:
                        return self.send(400, {"error": "text too long for one message"})
                    add(peer=c["key"], name=c["name"], text=text, out=True, st="pending")
                return self.send(200, {"ok": True})
            if post and op == "channel-add":
                name = body.decode().split("\n")[0]
                used = {c["i"] for c in dev["channels"]}
                i = next(i for i in range(40) if i not in used)
                dev["channels"].append({"i": i, "name": name})
                dev["cfg"] += 1
                return self.send(200, {"ok": True, "i": i})
            if post and op == "channel-remove":
                i = int(arg("i", -1))
                dev["channels"] = [c for c in dev["channels"] if c["i"] != i]
                dev["cfg"] += 1
                return self.send(200, {"ok": True})
            if post and op == "contact-add":
                key, typ, name = (arg("key") or "").lower(), arg("type", "0"), body.decode("utf-8", "replace")
                if len(key) != 64 or any(ch not in "0123456789abcdef" for ch in key):
                    return self.send(400, {"error": "public key must be 64 hex digits"})
                if typ not in ("1", "2", "3", "4"):
                    return self.send(400, {"error": "type must be 1 to 4"})
                if not 1 <= len(body) <= 31 or any(ord(ch) < 0x20 for ch in name):
                    return self.send(400, {"error": "name must be 1 to 31 bytes of UTF-8"})
                if key == "0" * 64 or key == dev["key"]:
                    return self.send(400, {"error": "that public key can't be added"})
                if any(c["key"] == key for c in CONTACTS):
                    return self.send(409, {"error": "already in your contacts"})
                if len(CONTACTS) >= MAX_CONTACTS:
                    return self.send(409, {"error": "the contact list is full"})
                CONTACTS.append({"key": key, "name": name, "type": int(typ), "heard": 0, "direct": False, "fav": False})
                dev["ctr"] += 1
                return self.send(200, {"ok": True})
            if post and op == "contact-remove":
                key = (arg("key") or "").lower()
                if not any(c["key"] == key for c in CONTACTS):
                    return self.send(404, {"error": "no such contact"})
                CONTACTS[:] = [c for c in CONTACTS if c["key"] != key]
                dev["ctr"] += 1
                return self.send(200, {"ok": True})
            if post and op == "history-clear":
                to = arg("to", "")
                if to.startswith("c") and to[1:].isdigit():
                    match = lambda m: m.get("ch") == int(to[1:])
                elif to.startswith("d") and len(to) == 65:
                    match = lambda m: m.get("peer") == to[1:].lower()
                else:
                    return self.send(400, {"error": "bad conversation"})
                n = 0
                for m in dev["history"]:
                    if not m.get("del") and match(m):
                        for k in [k for k in m if k not in ("seq", "rev", "ts", "out")]:
                            del m[k]
                        m["del"] = True
                        touch(m)
                        n += 1
                return self.send(200, {"ok": True, "cleared": n})
            if post and op == "autoadd":
                try:
                    manual = arg("manual")
                    config = int(arg("config", dev["autoadd_config"]))
                    hops = int(arg("hops", dev["autoadd_hops"]))
                except ValueError:
                    return self.send(400, {"error": "bad settings"})
                if manual is None:
                    return self.send(400, {"error": "missing settings"})
                if not (0 <= config <= 31 and 0 <= hops <= 64):
                    return self.send(400, {"error": "bad settings"})
                dev["manual_add"] = manual == "1"
                dev["autoadd_config"], dev["autoadd_hops"] = config, hops
                dev["cfg"] += 1
                return self.send(200, {"ok": True})
            if post and op == "mqtt-unlock":
                if arg("on") is None:
                    return self.send(400, {"error": "missing on"})
                dev["mqtt"]["unlocked"] = arg("on") == "1"  # not saved on the device: hidden again after a restart
                return self.send(200, {"ok": True})
            if op == "mqtt":
                if not dev["mqtt"]["unlocked"]:
                    return self.send(404, {"error": "not found"})
                if not post:
                    return self.send(200, mqtt_reply())
                m, why = mqtt_apply(body.decode("utf-8", "replace"))
                if why is None and m["enabled"] and not m["host"]:
                    why = "set the broker's host first"
                if why is not None:
                    return self.send(400, {"error": why})
                dev["mqtt"] = m
                return self.send(200, {"ok": True})
            if post and op in ("advert", "clock"):
                return self.send(200, {"ok": True})
        self.send(404, b"Unknown op", "text/plain")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pets", choices=PET_EDITIONS, default="max")
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--quiet", action="store_true", help="no made-up traffic")
    ap.add_argument("--seed", type=int, help="repeatable made-up data (for screenshots)")
    ap.add_argument("--app-connected", action="store_true", help="report a MeshCore app as connected")
    ap.add_argument("--mqtt", action="store_true",
                    help="start with the hidden MQTT bridge page (/mqtt) on, as after typing skippy on a T-Deck")
    ap.add_argument("--setup-network", action="store_true",
                    help="start with no Wi-Fi saved, on the setup network, with its captive portal")
    args = ap.parse_args()
    dev["edition"] = PET_EDITIONS.index(args.pets)
    dev["app_connected"] = args.app_connected
    dev["mqtt"]["unlocked"] = args.mqtt
    if args.setup_network:
        dev["setup_network"] = True
        dev["ssid"] = ""
    if args.seed is not None:
        random.seed(args.seed)
        for c in CONTACTS:
            c["heard"] = int(time.time()) - random.randint(60, 90000)
    with lock:
        for i in range(12):
            add(ch=0, name=random.choice(["Alice", "Bob 🚲", "Carol"]), text=random.choice(CHATTER),
                ts=int(time.time()) - 3600 * (12 - i))
        add(peer=CONTACTS[0]["key"], name="Alice", text="hi from Alice", ts=int(time.time()) - 600)
    if not args.quiet:
        threading.Thread(target=chatter, daemon=True).start()
    print(f"Baphomet companion mock on http://127.0.0.1:{args.port}/")
    ThreadingHTTPServer(("127.0.0.1", args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
