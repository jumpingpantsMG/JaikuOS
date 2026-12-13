#!/usr/bin/env python3
import subprocess, sys, re, os, json, html, urllib.request, urllib.parse, ssl
from html.parser import HTMLParser

SAVE_FILE = "jaiku_data.json"

def load_persistent_data():
    if os.path.exists(SAVE_FILE):
        try:
            with open(SAVE_FILE, "r") as f:
                return json.load(f)
        except Exception:
            pass
    return {}

def save_persistent_data(data):
    try:
        with open(SAVE_FILE, "w") as f:
            json.dump(data, f, indent=2)
    except Exception:
        pass

class StyledCSSParser(HTMLParser):
    def __init__(self, base_url):
        super().__init__()
        self.base_url = base_url
        self.skip = False
        self.in_title = False
        self.title = ""
        self.tag_stack = []
        self.class_stack = []
        self.cur_href = ""
        self.blocks = [] # (kind, text, href)
        self.buf = ""
        self.is_dark = False

    def flush(self):
        txt = " ".join(html.unescape(self.buf).split())
        self.buf = ""
        if not txt:
            return
        classes = " ".join(self.class_stack).lower()
        kind = "TXT"
        if any(t in ("h1",) for t in self.tag_stack) or "hero" in classes or "banner" in classes:
            kind = "HERO"
        elif any(t in ("h2", "h3") for t in self.tag_stack):
            kind = "H2"
        elif "a" in self.tag_stack and self.cur_href:
            if "btn" in classes or "button" in classes or "cta" in classes:
                kind = "BTN"
            else:
                kind = "LNK"
        elif any(t in ("article", "blockquote", "pre", "code") for t in self.tag_stack) or "card" in classes:
            kind = "CARD"
        elif "li" in self.tag_stack:
            txt = "• " + txt
        self.blocks.append((kind, txt, self.cur_href if kind in ("LNK", "BTN") else ""))

    def handle_starttag(self, tag, attrs):
        attr_dict = dict(attrs)
        cls = attr_dict.get("class", "") + " " + attr_dict.get("id", "") + " " + attr_dict.get("style", "")
        if tag in ("html", "body") and any(w in cls.lower() for w in ("dark", "#0", "#1", "black", "slate-9", "gray-9", "zinc-9")):
            self.is_dark = True
        if tag in ("script", "style", "svg", "head", "noscript"):
            self.skip = True
            return
        if tag == "title":
            self.in_title = True
            return
        if tag in ("h1", "h2", "h3", "h4", "p", "div", "section", "article", "li", "br", "tr", "a", "blockquote", "pre"):
            self.flush()
        if tag == "a":
            href = attr_dict.get("href", "")
            if href and not href.startswith("#") and not href.startswith("javascript:"):
                self.cur_href = urllib.parse.urljoin(self.base_url, href)
            else:
                self.cur_href = ""
        self.tag_stack.append(tag)
        self.class_stack.append(cls)

    def handle_endtag(self, tag):
        if tag in ("script", "style", "svg", "head", "noscript"):
            self.skip = False
            return
        if tag == "title":
            self.in_title = False
            return
        if tag in ("h1", "h2", "h3", "h4", "p", "div", "section", "article", "li", "tr", "a", "blockquote", "pre"):
            self.flush()
        if tag == "a":
            self.cur_href = ""
        while self.tag_stack:
            popped = self.tag_stack.pop()
            if self.class_stack:
                self.class_stack.pop()
            if popped == tag:
                break

    def handle_data(self, data):
        if self.in_title:
            self.title += html.unescape(data).strip()
        elif not self.skip:
            self.buf += data + " "

def fetch_fast_page(query_or_url):
    q = query_or_url.strip()
    if not q:
        q = "https://duckduckgo.com"
    elif "." not in q or " " in q:
        q = "https://duckduckgo.com" + urllib.parse.quote(q)
    elif not q.startswith("http://") and not q.startswith("https://"):
        q = "https://" + q

    print(f"[WEB] Styled CSS fetch: {q}", flush=True)
    try:
        ctx = ssl.create_default_context()
        ctx.check_hostname = False
        ctx.verify_mode = ssl.CERT_NONE
        req = urllib.request.Request(
            q,
            headers={"User-Agent": "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15"}
        )
        with urllib.request.urlopen(req, timeout=6, context=ctx) as resp:
            raw = resp.read(98304).decode("utf-8", errors="ignore")

        parser = StyledCSSParser(q)
        parser.feed(raw)
        parser.flush()

        theme_flag = "DARK" if parser.is_dark else "LIGHT"
        title = (parser.title or q)[:60].replace("|", "-").replace("~", "-")
        rows = []
        for kind, txt, href in parser.blocks:
            clean_t = txt.replace("|", "-").replace("~", "-")
            clean_h = href.replace("|", "%7C").replace("~", "%7E")
            max_c = 38 if kind == "HERO" else 74
            while clean_t and len(rows) < 40:
                rows.append(f"{kind}~{clean_t[:max_c]}~{clean_h}")
                clean_t = clean_t[max_c:]
            if len(rows) >= 40:
                break

        if not rows:
            rows = ["CARD~Dynamic JavaScript app — click 'Chrome' above for full graphics.~"]

        return f"OK|{theme_flag}|{title}|" + "|".join(rows)
    except Exception as e:
        err = str(e)[:50].replace("|", "-").replace("~", "-")
        return f"ERR|{err}"

def get_wifi_iface():
    out = subprocess.check_output(["networksetup", "-listallhardwareports"], text=True)
    m = re.search(r"Hardware Port: Wi-Fi\nDevice: (en\d+)", out)
    return m.group(1) if m else "en0"

def scan_real_wifi():
    ssids = []
    iface = get_wifi_iface()
    try:
        out = subprocess.check_output(["ipconfig", "getsummary", iface], text=True, timeout=3, stderr=subprocess.DEVNULL)
        m = re.search(r"SSID\s*:\s*(.+)", out)
        if m:
            cur = m.group(1).strip()
            if cur and cur != "<redacted>":
                ssids.append(cur)
    except Exception:
        pass
    try:
        out = subprocess.check_output(["networksetup", "-listpreferredwirelessnetworks", iface], text=True, timeout=3)
        for line in out.splitlines()[1:]:
            name = line.strip()
            if name and name not in ssids:
                ssids.append(name)
    except Exception:
        pass
    while len(ssids) < 4:
        ssids.append(f"WiFi-Network-{len(ssids)+1}")
    return "|".join(ssids[:4])

def join_real_wifi(ssid, password):
    iface = get_wifi_iface()
    try:
        cmd = ["networksetup", "-setairportnetwork", iface, ssid]
        if password:
            cmd.append(password)
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=15)
        if res.returncode == 0 and "Failed" not in res.stdout and "Error" not in res.stdout:
            ip_res = subprocess.run(["ipconfig", "getifaddr", iface], capture_output=True, text=True)
            ip = ip_res.stdout.strip() or "192.168.1.100"
            return f"OK|{ip}"
        err = (res.stdout + res.stderr).strip().splitlines()[0] if (res.stdout + res.stderr).strip() else "Auth Failed"
        return f"ERR|{err[:36]}"
    except Exception as e:
        return f"ERR|{str(e)[:36]}"

def main():
    state = load_persistent_data()
    qemu_cmd = [
        "qemu-system-aarch64", "-M", "virt", "-cpu", "cortex-a72", "-m", "512M",
        "-kernel", "kernel8.img", "-serial", "stdio",
        "-device", "ramfb",
        "-device", "virtio-keyboard-device,bus=virtio-mmio-bus.0",
        "-device", "virtio-tablet-device,bus=virtio-mmio-bus.1",
        "-netdev", "user,id=net0",
        "-device", "virtio-net-device,netdev=net0,bus=virtio-mmio-bus.2"
    ]
    proc = subprocess.Popen(qemu_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)

    def send_to_qemu(msg):
        if proc.poll() is None:
            try:
                proc.stdin.write(msg)
                proc.stdin.flush()
            except BrokenPipeError:
                pass

    for raw_line in proc.stdout:
        clean = raw_line.strip()
        if clean == "@@WIFI_SCAN@@":
            send_to_qemu(f"@@SCAN_RES:{scan_real_wifi()}@@\n")
        elif clean.startswith("@@WIFI_JOIN:") and clean.endswith("@@"):
            payload = clean[12:-2]
            parts = payload.split(":", 1)
            ssid = parts[0]
            pw = parts[1] if len(parts) > 1 else ""
            send_to_qemu(f"@@JOIN_RES:{join_real_wifi(ssid, pw)}@@\n")
        elif clean.startswith("@@FAST_WEB:") and clean.endswith("@@"):
            q = clean[11:-2]
            send_to_qemu(f"@@FAST_RES:{fetch_fast_page(q)}@@\n")
        elif clean.startswith("@@CHROME_POP:") and clean.endswith("@@"):
            url = clean[13:-2]
            if not url.startswith("http"):
                url = "https://" + url
            subprocess.Popen(["open", "-a", "Google Chrome", url], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        elif clean.startswith("@@SAVE_KV:") and clean.endswith("@@"):
            kv = clean[10:-2]
            if "=" in kv:
                k, v = kv.split("=", 1)
                state[k] = v
                save_persistent_data(state)
        elif clean.startswith("@@LOAD_KV:") and clean.endswith("@@"):
            k = clean[10:-2]
            val = state.get(k, "")
            send_to_qemu(f"@@KV_RES:{val}@@\n")
        else:
            print(raw_line, end="", flush=True)

    try:
        proc.stdin.close()
    except Exception:
        pass

if __name__ == "__main__":
    main()
