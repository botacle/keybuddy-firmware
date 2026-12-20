# Key Buddy — DIY firmware

![Key Buddy by Botacle](docs/visuals/01_github_header_banner.png)

**[Website](https://botacle.com)** · [YouTube](https://www.youtube.com/@botacle) · [Instagram](https://www.instagram.com/botacleofficial/) · [X](https://x.com/botacleofficial) · [TikTok](https://www.tiktok.com/@botacle) · [LinkedIn](https://www.linkedin.com/company/botacle/) · [Facebook](https://www.facebook.com/profile.php?id=61597083701200) · [Reddit](https://www.reddit.com/user/botacle/) · [Discord](https://discord.gg/DgcJ95b4z)

**Key Buddy** is a small AI companion robot you can talk to. This is the open-source firmware for building your own, plus the 3D-printable case. The easiest build is a **Waveshare ESP32-S3 board in a printed Key Buddy case**; you can also wire one from separate parts. Flash it, link it to your account at **[botacle.com](https://botacle.com)**, choose a plan, and start talking.

## Watch Key Buddy
[![Watch on YouTube: A Tiny Robot's First Day on Earth | Meet Key Buddy](docs/visuals/10_video_thumbnail.jpg)](https://youtu.be/mlL3bSnriKA)

*▶ "A Tiny Robot's First Day on Earth". Click the picture to watch it on YouTube (made with AI).*

## What Key Buddy can do
- **Talk in real time.** Tap the button, speak, and Buddy answers out loud.
- **Help out.** Alarms, timers, reminders, weather, news and web search.
- **Remember you.** Your name, your preferences and past conversations.
- **Have a personality.** Different characters, voices and faces.
- **Look after itself.** Battery and temperature checks, and alarms still ring offline.

## How it works
[![How Key Buddy works: the robot, its firmware, the voice pipeline, the botacle.com cloud, what Buddy can do, and the website and AI agents](docs/visuals/09_system_architecture.png)](docs/visuals/09_system_architecture.svg)

The robot listens and speaks, the Botacle cloud does the thinking, and botacle.com links your buddy to your account and your AI tools. Click the picture for a zoomable version.

## The botacle.com website
Each Buddy has its own page at botacle.com, where you can:
- chat with Buddy by text, or ask it to do things (light, face, alarms)
- pick its character and voice
- see and edit what it remembers, plus its knowledge, calendar and contacts
- read past conversations
- see its usage and manage its plan
- change its settings

## Use it from your AI apps and coding agents
Your buddy also works with the AI apps and coding agents you already use, through the Botacle connector (`https://botacle.com/mcp`). Ask Claude Code, Codex or Antigravity to tell your buddy when the tests pass, have an AI app give Buddy a file or set up a skill, or leave a request by voice and hear the answer. **New in December 2026:** each coding agent connects with one secret key from botacle.com (no sign-in page), and each buddy chooses which agents it speaks for. See **[Use Key Buddy from AI apps and coding agents](docs/AI_APPS_AND_AGENTS.md)**.

## Plans
The AI runs on the Botacle service, so the robot needs an active plan to talk. The firmware holds no API keys. Every plan includes every voice and feature and the open-model brains (Gemma, GPT-OSS, GLM, DeepSeek); Plus and Ultra add OpenAI's GPT-4.1 and Google's Gemini, and Ultra also has GPT-5.5. Plans also differ in how much you can talk each day. See **[botacle.com/plans](https://botacle.com/plans)** for the current plans and prices.

You can also connect your own tools (MCP servers) to a buddy in the Console, so it can use them when you talk to it: see [docs/AI_APPS_AND_AGENTS.md](docs/AI_APPS_AND_AGENTS.md#connect-your-own-tools-to-your-buddy).

## Build your Key Buddy
There are two ways to build one:

1. **[With the Waveshare board](#build-it-with-the-waveshare-board)** (recommended): one board with the microphones, speaker chip and battery charger built in, a small screen, a speaker and a battery, in the printed Key Buddy case. Little wiring.
2. **[From separate parts](#build-it-from-separate-parts)**: an ESP32-S3 DevKit, a microphone, an amplifier and a screen on a breadboard or perfboard.

### Build it with the Waveshare board

![CAD preview of the Key Buddy case](hardware/images/case-preview.png)

| Part | Notes |
|---|---|
| **Waveshare ESP32-S3-CAM-OV5640** | ESP32-S3 with PSRAM, two microphones (ES7210), a speaker chip (ES8311), a battery charger and two buttons on the board |
| 0.96" **SSD1306 OLED** (I2C, 128×64) | The face. Plugs into the board's 4-pin I2C header (SDA GPIO 8, SCL GPIO 7) |
| Small speaker | On the board's speaker connector. The case has room for one up to 26 × 26 × 5 mm |
| 3.7 V LiPo battery | On the board's battery connector. The case has room for one up to 41 × 25 × 10 mm |
| **Printed case** | Body, back cover and two buttons: STL and STEP files, print settings and assembly steps in **[hardware/](hardware/)** |

> **About the camera:** the Waveshare ESP32-S3-CAM-OV5640 normally comes with an OV5640 camera. Key Buddy doesn't use it yet: the robot we sell ships without the camera, and the DIY firmware leaves it off. Camera features are coming soon.

> **Firmware support for this board is being added.** Until it lands, `./flash.sh` builds the separate-parts version only. Watch this repository for the release.

1. **Print** the case ([hardware/](hardware/)).
2. **Plug in** the OLED, the speaker and the battery.
3. **Flash** the firmware over USB-C (see [Install](#install)).
4. **Assemble:** buttons into the body, board and parts in, back cover on.

### Build it from separate parts
All parts are common and cheap (search the part names on Amazon or AliExpress).

![An early hand-wired Key Buddy on a perfboard, with each part and its pins labelled](docs/visuals/08_early_prototype_annotated.png)

*An early Key Buddy, hand-wired on a perfboard. The prototype used a touch pad for the extra button; the firmware expects a plain push button wired to GND.*

| Part | Notes |
|---|---|
| **ESP32-S3-DevKitC-1 N16R8** | ESP32-S3 with 16 MB flash and 8 MB PSRAM. The 8 MB PSRAM is required. |
| **INMP441** I2S microphone | The ear |
| **MAX98357A** I2S amplifier | Drives the speaker directly |
| Small speaker, 3 W, 4 Ω | On the amplifier's + and − terminals |
| 0.96" **SSD1306 OLED** (I2C, 128×64) | The face |
| Push button | Power and volume (the board's own BOOT button is the talk button) |
| Breadboard and jumper wires | Or solder it all on a perfboard |
| LiPo battery + TP4056 charger (optional) | Battery level is shown if you wire it (see the wiring block) |

#### Wiring
![Wiring diagram](docs/visuals/02_circuit_wiring_diagram.png)

| From | To ESP32-S3 |
|---|---|
| INMP441 **SCK / WS / SD** | GPIO **4 / 5 / 6** |
| INMP441 **L/R** | GND |
| MAX98357A **BCLK / LRC / DIN** | GPIO **15 / 16 / 7** |
| MAX98357A **SD** | GPIO **17** |
| OLED **SDA / SCL** | GPIO **8 / 9** |
| Button | GPIO **14** and GND |
| Power | INMP441 and OLED to **3V3**, MAX98357A to **5V**, all GNDs to **GND** |

**Using other pins?** Open `AiBuddy/AiBuddy.ino`. The first section, **YOUR WIRING**, lists every pin. Change the numbers there before building.

## Install

### Build and flash over USB
Install [arduino-cli](https://arduino.github.io/arduino-cli/), then the ESP32 core and libraries:

```bash
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install ArduinoJson@7.4.3 U8g2@2.36.19 WebSockets@2.7.2
./flash.sh
```

`flash.sh` first runs `tools/patch_libs.py`, which makes two small fixes to the WebSockets library so a weak Wi-Fi link can't freeze Buddy. If you build in the Arduino IDE instead, run `python3 tools/patch_libs.py` once after installing the libraries.

### Updates
This DIY firmware does **not** update over the air. When a new release comes out, use the same build and upload procedure. Keep the partition layout and leave flash erasure disabled to preserve settings. Writing a merged factory image at address 0x0 overwrites saved Wi-Fi networks and the device identity.

## First start
![Set up Key Buddy in 5 steps](docs/visuals/04_setup_and_pairing_flow.png)

1. **Wi-Fi.** Turn Buddy on. From your phone, join the **Buddy-Setup** Wi-Fi using the password on the OLED. Each robot generates and remembers its own setup password. Up to eight networks can be saved; when full, forget one before adding another. The setup page opens by itself (or go to `192.168.4.1`). Pick your Wi-Fi and type the password. You can save several networks, for example home and work, and Buddy joins whichever one is in range.
2. **Get a pair code.** Sign in at **[botacle.com](https://botacle.com)** and tap **Add a buddy**. You get a 6-character code like `K7M-4QX`. It works once, for 30 minutes.
3. **Link.** Once Wi-Fi is connected, type the code on the same setup page. Buddy joins your account.
4. **Choose a plan** on the website. Buddy says "All set!" when it's ready.
5. **Talk.** Tap **BOOT** and speak.

Hold BOOT for 3 seconds to open the setup page again.

## Buttons
| Button | Tap | Hold |
|---|---|---|
| **BOOT** (on the board) | Talk. While Buddy speaks: it stops and listens (your turn, same conversation). Otherwise: end the talk. The screen shows what each tap did (TALK, YOUR TURN, END TALK). | 3 s: Wi-Fi setup |
| **Your button** | Volume: low / mid / high | 2 s: sleep (hold again to wake) |

## Privacy and security
- **Its own identity.** On first boot, each robot makes its own random secret and keeps it on the device. Nothing secret is built into this firmware.
- **Encrypted connections.** Buddy checks the server's certificate, so a fake hotspot can't pretend to be the server.
- **New owner, clean start.** Linking a robot to a new account erases the last owner's memories, conversations and settings.
- **Reset.** Erase the flash (`esptool erase-flash`) and flash again. Buddy then starts as a new robot.

Found a security problem? See [SECURITY.md](SECURITY.md).

## Serial monitor
Run `./monitor.sh` (115200 baud), then type `help`. Useful commands: `boot` (same as a BOOT tap), `status`, `wifi`, `setup`, `checkin`, `soundtest` (checks the speaker and mic), `scan` (finds the OLED), `face <name>`.

## Contributing
Bug reports and ideas are welcome in **Issues**. Building your own robot? Read **[Build your own robot on Botacle](docs/BUILD_YOUR_OWN.md)**.

## Follow Botacle
Show us your build, ask questions and see what's coming next.

| Where | Link |
|---|---|
| Discord (help and builds) | [discord.gg/DgcJ95b4z](https://discord.gg/DgcJ95b4z) |
| YouTube | [@botacle](https://www.youtube.com/@botacle) |
| Instagram | [@botacleofficial](https://www.instagram.com/botacleofficial/) |
| X | [@botacleofficial](https://x.com/botacleofficial) |
| TikTok | [@botacle](https://www.tiktok.com/@botacle) |
| LinkedIn | [Botacle](https://www.linkedin.com/company/botacle/) |
| Facebook | [Botacle](https://www.facebook.com/profile.php?id=61597083701200) |
| Reddit | [u/botacle](https://www.reddit.com/user/botacle/) |
| Website | [botacle.com](https://botacle.com) |

## License
**Firmware: [MIT](LICENSE.md).** Use it, study it, change it and share it, including in projects you sell; just keep the copyright notice.

**3D case files (`hardware/`): [CC BY-NC-SA 4.0](hardware/LICENSE.md).** Print them, remix them and share them with credit ("Key Buddy shell by Botacle"), but don't sell them or prints of them; share remixes under the same license.

The licenses cover this repository only: the Botacle service it connects to is not part of this repository. It also gives no right to the Botacle or Key Buddy names and logos, so please name your own robot your own way (see [TRADEMARKS.md](TRADEMARKS.md)). Third-party notices are in [NOTICE](NOTICE).
