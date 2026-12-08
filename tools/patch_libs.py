# Patches the WebSockets library (Markus Sattler) so a bad link cannot freeze
# Buddy. flash.sh runs it before every build; safe to run again.
#   python3 tools/patch_libs.py [libraries folder]
# Without a folder it asks arduino-cli where your sketchbook is, then tries
# ~/Documents/Arduino and ~/Arduino.
#   1. The talk socket's TLS handshake gives up after 8 s. The library makes
#      its own WiFiClientSecure, whose default is 120 s: on a stalled link the
#      first connect blocked loop() until the 60 s watchdog restarted Buddy.
#   2. WEBSOCKETS_TCP_TIMEOUT 5000 -> 3000 ms: the longest a half-received
#      frame or a full send buffer may hold up loop() (the mic uplink checks
#      for room first, see TalkSocket::canSend in AiBuddy.ino).
import os, re, subprocess, sys

def candidates():
    if len(sys.argv) > 1:
        yield sys.argv[1]
        return
    cli = os.environ.get("ARDUINO_CLI") or "arduino-cli"
    try:
        user = subprocess.run([cli, "config", "get", "directories.user"], capture_output=True, text=True, timeout=20).stdout.strip()
        if user:
            yield os.path.join(user, "libraries")
    except Exception:
        pass
    home = os.path.expanduser("~")
    yield os.path.join(home, "Documents", "Arduino", "libraries")
    yield os.path.join(home, "Arduino", "libraries")

src = next((os.path.join(d, "WebSockets", "src") for d in candidates()
            if os.path.exists(os.path.join(d, "WebSockets", "src", "WebSocketsClient.cpp"))), None)
if not src:
    sys.exit("patch_libs: WebSockets library not found. Install it (arduino-cli lib install WebSockets) "
             "or pass your libraries folder: python3 tools/patch_libs.py <folder>")

client = os.path.join(src, "WebSocketsClient.cpp")
header = os.path.join(src, "WebSockets.h")
MARK = "/* buddy: handshake timeout */"

c = open(client).read()
if MARK not in c:
    anchor = "            _client.tcp = _client.ssl;\n"
    if anchor not in c:
        sys.exit("patch_libs: anchor not found in WebSocketsClient.cpp (library changed?)")
    c = c.replace(anchor, anchor + "#if defined(ESP32)\n            _client.ssl->setHandshakeTimeout(8); " + MARK + "\n#endif\n", 1)
    open(client, "w").write(c)
    print("patch_libs: handshake timeout set")

h = open(header).read()
h2 = re.sub(r"#define WEBSOCKETS_TCP_TIMEOUT \(\d+\)", "#define WEBSOCKETS_TCP_TIMEOUT (3000)", h, count=1)
if h2 != h:
    open(header, "w").write(h2)
    print("patch_libs: TCP timeout 3000 ms")
print("patch_libs: ok (" + src + ")")
