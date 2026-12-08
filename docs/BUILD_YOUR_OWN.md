# Build your own robot on Botacle

You don't have to build Key Buddy exactly as we did. You can give it a different body, different parts and your own behaviour, and still use the Botacle service for the hard part: listening, thinking and talking back. This guide explains what Botacle provides, what you build, and where to change the firmware.

New to all this? Build the reference Key Buddy from the [README](../README.md) first. Once it talks, come back here and start changing things.

## Who does what

| You build and own | Botacle runs for you |
|---|---|
| The hardware: board, mic, speaker, screen, buttons, battery, case | Speech recognition, the AI model and the voice |
| This firmware, and any changes you make to it | Memory, characters, alarms and check-ins planned in conversation |
| The robot's shape and personality on the device: faces, lights, sounds | Your robot's page at botacle.com: chat, settings, history, usage |
| | Accounts, pairing and plans |

The robot holds no API keys. It records your voice, streams it to `api.botacle.com` over one encrypted WebSocket, and plays the answer that comes back. When the AI wants the robot to *do* something, the service sends a small **tool** message and the firmware runs it.

The Botacle service itself (server, prompts, voice pipeline, billing) is **not** part of this repository and is not open source. You use it through your account and plan, like any Botacle robot.

## What your robot needs

| Part | Required? | Notes |
|---|---|---|
| ESP32-S3 with **8 MB PSRAM** (e.g. DevKitC-1 N16R8) | Yes | Audio buffers live in PSRAM. Boards without PSRAM won't work. |
| I2S microphone (INMP441 or similar) | Yes | |
| I2S amplifier + speaker (MAX98357A, 3 W 4 Ω) | Yes | |
| A talk button | Yes | The board's BOOT button works. |
| 128×64 SSD1306 OLED (I2C) | Recommended | It shows the face, the setup password and status. A different screen means rewriting `faces.h`. |
| Extra button (volume, sleep) | Optional | Set its pin to `-1` if you leave it out. |
| LiPo + charger, battery divider | Optional | Battery level shows when wired. |

Other chips (ESP32 without S3, Raspberry Pi, phones) are not supported today.

## Step 1: wire it your way

Open `AiBuddy/AiBuddy.ino`. The first section, **YOUR WIRING**, holds every pin. Change the numbers to match your board, and use `-1` for any part you didn't fit. Avoid GPIO 0, 3, 45, 46 (boot), 19, 20 (USB), 26 to 37 (flash and PSRAM on N16R8) and 43, 44 (serial).

## Step 2: give it a body

The case is yours to design: 3D print it, laser-cut it, put it in a toy or a lamp. Tips from our own builds:

- Keep the microphone hole close to the INMP441 and away from the speaker, or Buddy hears itself.
- Give the speaker a closed back chamber and a grille in front. It gets much louder and fuller.
- Leave a gap or vents near the ESP32. The firmware has a chip temperature guard, but cooler is better.
- Make the talk button easy to reach: it is how people start every conversation.

## Step 3: make it yours in the firmware

| You want to… | Change this |
|---|---|
| Restyle the eyes and mouth | `AiBuddy/faces.h` (drawing) and `face.h` (when each face shows). Keep the expression names: the AI asks for them by name. |
| Make "turn on the light" drive your own LEDs | The `set_light` branch of `runTool()` in `AiBuddy.ino` |
| Change talk-window length, volume steps, mic level, screen sleep | `AiBuddy/config.h` (every setting has a comment) |
| Add a button | Create another `Button`, sample it in `sampleButtons()`, handle `press()` in `loop()` |
| Add a sound or chime | `AiBuddy/audio.h` |

### Tools the AI can call

These are the actions the service can ask your robot to do. You can change **what** each one does on your hardware. A brand-new tool name won't be called, because the AI only knows this list.

| Tool | What the reference firmware does |
|---|---|
| `set_face` | Shows an expression on the OLED |
| `set_light` | Sets the status light: `on`, `off`, `blink` or `heartbeat` |
| `set_volume` | Sets the speaker volume |
| `set_alarm`, `list_alarms`, `cancel_alarm` | Alarms and timers kept on the device (they ring offline too) |
| `device_status` | Reports battery, Wi-Fi, temperature and firmware version |
| `install_update` | Not used by the DIY firmware (it updates over USB only) |

Want a new tool for your robot? Tell us on Discord. Tools that are useful to many builders may be added to the service.

## Step 4: build, flash, connect

1. Build and flash with `./flash.sh` (see the [README](../README.md#install) for the toolchain).
2. Join the **Buddy-Setup** Wi-Fi with the password on the screen and pick your network.
3. Sign in at [botacle.com](https://botacle.com), tap **Add a buddy** and type the 6-character pair code on the setup page.
4. Choose a plan. Your robot appears on your account, with its own page, like any Key Buddy.

## Rules of the road

- **Keep the connection as it is.** Leave `SERVER_HOST`, the certificate check and the device identity code in place. They keep your robot and your account safe. The way the robot talks to the service is not a public API yet and can change between releases, so build on this firmware rather than writing your own client, and update when a new release comes out.
- **One robot, one identity.** Each robot makes its own secret on first boot. Don't copy flash images between robots.
- **Never share a binary built with your `secrets.h`.** Anyone could read your Wi-Fi password from it.
- **Name your robot your own way.** You can say it runs on Botacle or uses the Key Buddy firmware. Please don't sell or present it as an official Botacle or Key Buddy product, or use our logo as your product's logo.
- The [Botacle terms](https://botacle.com/terms) apply to the service, just as for our own robots.

## Show us your build

Post photos, videos and questions in our [Discord](https://discord.gg/DgcJ95b4z), and tag us on [Instagram](https://www.instagram.com/botacleofficial/), [X](https://x.com/botacleofficial), [TikTok](https://www.tiktok.com/@botacle) or [YouTube](https://www.youtube.com/@botacle). Bugs go in [Issues](https://github.com/botacle/keybuddy-firmware/issues); security problems go through [SECURITY.md](../SECURITY.md).

## License

The firmware is open source under the [MIT License](../LICENSE.md): use it, change it and share it, even in a robot you sell, as long as you keep the copyright notice. It covers this repository only; the Botacle service is not included. For the names and logos, see [TRADEMARKS.md](../TRADEMARKS.md).
