#!/usr/bin/env python3
"""Dog robot CLI — usage: python3 dog.py F5 B2 P R1 L3 RC+ RC-"""

import base64
import glob
import json
import os
import re
import sys
import threading
import time
import requests

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))

def _read_dog_name():
    secrets = os.path.join(SCRIPT_DIR, "include", "secrets.h")
    try:
        for line in open(secrets):
            m = re.search(r'#define\s+DOG_NAME\s+"([^"]+)"', line)
            if m:
                return m.group(1)
    except FileNotFoundError:
        pass
    return "dog-robot"

HOST    = _read_dog_name() + ".local"
SSE_URL = f"http://{HOST}/sse"
MSG_URL = f"http://{HOST}/message"

DIRECTIONS = {"F": "forward", "B": "backward", "L": "left", "R": "right"}

# ── SSE state ─────────────────────────────────────────────────────────────────

received   = {}
sse_ready  = threading.Event()
_lock      = threading.Lock()

def sse_reader():
    try:
        with requests.get(SSE_URL, headers={"Accept": "text/event-stream"},
                          stream=True, timeout=(10, 120)) as resp:
            buf = ""
            for chunk in resp.iter_content(chunk_size=1, decode_unicode=True):
                buf += chunk
                if buf.endswith("\n\n"):
                    event_type, data = "", ""
                    for line in buf.strip().splitlines():
                        if line.startswith("event:"):
                            event_type = line[6:].strip()
                        elif line.startswith("data:"):
                            data = line[5:].strip()
                    buf = ""
                    if event_type == "endpoint":
                        sse_ready.set()
                    elif event_type == "message" and data:
                        msg = json.loads(data)
                        with _lock:
                            received[msg.get("id")] = msg
    except Exception as e:
        print(f"[SSE error] {e}", file=sys.stderr)
        sse_ready.set()

def wait_for(req_id, timeout=15):
    deadline = time.time() + timeout
    while time.time() < deadline:
        with _lock:
            if req_id in received:
                return received[req_id]
        time.sleep(0.05)
    return None

def post(payload):
    requests.post(MSG_URL, json=payload, timeout=10)

# ── init ──────────────────────────────────────────────────────────────────────

def mcp_init():
    threading.Thread(target=sse_reader, daemon=True).start()
    if not sse_ready.wait(timeout=10):
        sys.exit("Could not connect to dog at " + HOST)
    time.sleep(0.2)
    post({"jsonrpc":"2.0","id":0,"method":"initialize",
          "params":{"protocolVersion":"2024-11-05","capabilities":{},
                    "clientInfo":{"name":"dog-cli","version":"1"}}})
    wait_for(0, timeout=5)
    post({"jsonrpc":"2.0","method":"notifications/initialized"})
    time.sleep(0.1)

# ── commands ──────────────────────────────────────────────────────────────────

_next_id = 1

def walk(direction, steps):
    global _next_id
    req_id = _next_id
    _next_id += 1
    label = f"{direction}×{steps}"
    print(f"  {label}...", end=" ", flush=True)
    post({"jsonrpc":"2.0","id":req_id,"method":"tools/call",
          "params":{"name":"walk","arguments":{"direction":direction,"steps":steps}}})
    resp = wait_for(req_id, timeout=steps * 2.5 + 5)
    if resp and "result" in resp:
        print("ok")
    elif resp and "error" in resp:
        print(f"error: {resp['error']['message']}")
    else:
        print("timeout")

def next_pic_path():
    existing = glob.glob(os.path.join(SCRIPT_DIR, "pic*.jpg"))
    nums = []
    for p in existing:
        m = re.search(r"pic(\d+)\.jpg$", p)
        if m:
            nums.append(int(m.group(1)))
    n = max(nums) + 1 if nums else 1
    return os.path.join(SCRIPT_DIR, f"pic{n:04d}.jpg")

def walk_angle(angle, steps):
    global _next_id
    req_id = _next_id
    _next_id += 1
    label = f"W{angle}°×{steps}"
    print(f"  {label}...", end=" ", flush=True)
    post({"jsonrpc":"2.0","id":req_id,"method":"tools/call",
          "params":{"name":"walk_angle","arguments":{"angle":angle,"steps":steps}}})
    resp = wait_for(req_id, timeout=steps * 2.5 + 5)
    if resp and "result" in resp:
        print("ok")
    elif resp and "error" in resp:
        print(f"error: {resp['error']['message']}")
    else:
        print("timeout")

def set_espnow_rc(enabled):
    global _next_id
    req_id = _next_id
    _next_id += 1
    label = "enable" if enabled else "disable"
    print(f"  espnow_rc {label}...", end=" ", flush=True)
    post({"jsonrpc":"2.0","id":req_id,"method":"tools/call",
          "params":{"name":"set_espnow_rc","arguments":{"enabled":enabled}}})
    resp = wait_for(req_id, timeout=5)
    if resp and "result" in resp:
        print(f"ok (espnow_rc={resp['result']['espnow_rc']})")
    elif resp and "error" in resp:
        print(f"error: {resp['error']['message']}")
    else:
        print("timeout")

def take_picture():
    global _next_id
    req_id = _next_id
    _next_id += 1
    print(f"  picture...", end=" ", flush=True)
    post({"jsonrpc":"2.0","id":req_id,"method":"tools/call",
          "params":{"name":"take_picture","arguments":{}}})
    resp = wait_for(req_id, timeout=10)
    if resp and "error" in resp:
        print(f"error: {resp['error']['message']}")
        return
    if not resp:
        print("timeout")
        return
    try:
        data = resp["result"]["content"][0]["data"]
        path = next_pic_path()
        with open(path, "wb") as f:
            f.write(base64.b64decode(data))
        print(f"saved {os.path.basename(path)}")
    except Exception as e:
        print(f"error: {e}")

def parse_commands(args):
    cmds = []
    for token in args:
        upper = token.upper()
        if upper == "P":
            cmds.append(("picture", 1))
        elif upper == "RC+":
            cmds.append(("rc", True))
        elif upper == "RC-":
            cmds.append(("rc", False))
        else:
            m = re.fullmatch(r"[Ww](\d+)(?:[Xx](\d+))?", token)
            if m:
                angle = int(m.group(1))
                steps = int(m.group(2)) if m.group(2) else 1
                if angle > 360:
                    sys.exit(f"Bad angle '{angle}' — must be 0–360")
                cmds.append(("angle", (angle, steps)))
                continue
            m = re.fullmatch(r"([FfBbLlRr])(\d+)", token)
            if not m:
                sys.exit(f"Bad command '{token}' — expected F/B/L/R+steps, W<angle>[x<steps>], P, RC+, or RC-")
            letter, steps = m.group(1).upper(), int(m.group(2))
            cmds.append((DIRECTIONS[letter], steps))
    return cmds

# ── main ──────────────────────────────────────────────────────────────────────

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: dog.py <commands...>  e.g.  dog.py F5 P B2 R1 RC+ RC-")
        print("  F/B/L/R + number = walk  |  P = take picture  |  RC+ / RC- = enable/disable ESP-NOW RC")
        sys.exit(1)

    cmds = parse_commands(sys.argv[1:])

    print(f"Connecting to {HOST}...")
    mcp_init()
    print(f"Running {len(cmds)} command(s):")

    for cmd, arg in cmds:
        if cmd == "picture":
            take_picture()
        elif cmd == "rc":
            set_espnow_rc(arg)
        elif cmd == "angle":
            walk_angle(*arg)
        else:
            walk(cmd, arg)

    print("Done.")
