# Wireless Two-Player Pong — Arduino Uno + ESP32

**Homework 4 | Robotics**  
**Authors:** Deivydas Tamulis and Dovydas Čepas

A wireless Pong game built with two Arduino Uno R3 player stations. Each player controls a paddle with a potentiometer and sees the game on an 8×8 LED matrix. An ESP32 at each station bridges the local UART connection to Wi-Fi.

## Features

- Two-player gameplay with seven paddle positions and mirrored displays that put each player's own paddle on the left.
- Ready buttons at startup and score reset during play.
- Ball acceleration after paddle returns, a wave animation after a miss, and a match that stops at five points.
- Interrupt-driven button capture and game timing scheduled with `millis()`.
- Score storage in the host Uno's EEPROM.

## Circuit

![Both assembled Pong stations with their Uno boards, ESP32 boards, and breadboards](Project%20wirings/IMG_1605.jpg)

The assembled prototype uses a full-size ESP32 development board at one station and a blue WeMos ESP32 board at the other.

![One-station wiring diagram for the Arduino Uno, MAX7219, potentiometer, button, and ESP32 UART](Project%20wirings/Screenshot%202026-11-30%20230612.png)

Both stations use the same wiring. Each needs an Arduino Uno R3, an ESP32 with GPIO16 and GPIO17 available, a MAX7219 8×8 matrix, a potentiometer, a push button, three 1 kΩ resistors, a breadboard, and jumper wires.

### Components and pin assignments

| Component or signal | Connection per station | Purpose |
| --- | --- | --- |
| MAX7219 LED matrix | Uno D3 → DIN, D6 → CLK, D5 → CS/LOAD. VCC → Uno 5 V, GND → common ground | Displays the game |
| Potentiometer | Wiper → Uno A0. Outer terminals → Uno 5 V and GND | Moves the paddle |
| Push button | Uno D2 → button → GND, using `INPUT_PULLUP` | Marks the player ready or resets the score |
| Uno-to-ESP32 UART | Uno D11 (TX) → resistor divider → ESP32 GPIO16 (RX) | Steps the Uno's 5 V TX signal down to about 3.3 V |
| ESP32-to-Uno UART | ESP32 GPIO17 (TX) → Uno D10 (RX) | Returns incoming Wi-Fi messages to the Uno |
| Board power and ground | Power each board over USB and tie the Uno and ESP32 grounds together within each station | Supplies power and gives UART a shared reference |

Put one 1 kΩ resistor between D11 and the GPIO16 junction. Connect two more 1 kΩ resistors in series from that junction to GND.

### Prototype photos

| WeMos ESP32 station | ESP32 development board station |
| --- | --- |
| ![Player station with a blue WeMos ESP32 and a breadboard-mounted matrix, potentiometer, and push button](Project%20wirings/IMG_1607.jpg) | ![Player station with a full-size ESP32 development board and breadboard-mounted controls](Project%20wirings/IMG_1608.jpg) |

| Uno header and jumpers | UART voltage divider |
| --- | --- |
| ![Arduino Uno R3 digital header with jumpers for the display, button, and serial link](Project%20wirings/IMG_1609.jpg) | ![Three 1 kΩ resistors on the breadboard forming the Uno TX voltage divider](Project%20wirings/IMG_1611.jpg) |

| WeMos UART labels | Development board UART labels |
| --- | --- |
| ![WeMos ESP32 header labeled IO16, IO17, and GND](Project%20wirings/IMG_1612.jpg) | ![ESP32 development board wired at the RX2, TX2, and GND header](Project%20wirings/IMG_1613.jpg) |

`IO16` and `IO17` on the WeMos correspond to `RX2` and `TX2` on the development board shown here.

## How it works

The host Uno runs ball movement, collisions, animations, and scoring. It sends an `S` message with the current game state over UART to its ESP32. That board forwards the message by UDP to the other ESP32, which relays it to the second Uno. The second Uno draws the mirrored view and replies with an `I` message containing its paddle position, ready flag, and reset request.

At boot, the matrices show a waiting symbol until they receive valid peer messages. Press both buttons to mark the stations ready. Once the host sees both ready flags, play starts after a short pause. Turn the potentiometer to move your two-pixel paddle. A miss awards the opponent a point, triggers a wave animation, and then shows the score. The final score stays on screen when either player reaches five. Press either button during play or after a win to reset the score.

## Building and running

1. Install the Arduino AVR Boards and Espressif ESP32 board packages in Arduino IDE. Install the `LedControl` library through Library Manager. `SoftwareSerial` and `EEPROM` come with the AVR core, and `WiFi` and `WiFiUdp` come with the ESP32 core.
2. Open the [Uno sketch](arduino_uno_kodas/arduino_uno_kodas.ino). Select **Arduino Uno** and upload with `HOST = true` to station A. Set `HOST = false` and upload to station B.
3. Open the [ESP32 sketch](esp_kodas/esp_kodas.ino). Select the board and USB port for each ESP32. Upload with `HOST = true` to station A and `HOST = false` to station B. Both sketches are checked in with `HOST = false`.
4. Power station A, then station B. ESP32 A creates the `PongTest` access point and ESP32 B joins it. The network name and password are set in the ESP32 sketch.
5. Press both ready buttons and turn the potentiometers to play. Use the Uno Serial Monitor at 9600 baud to see accepted button events and the host's restored score. Use 115200 baud on the ESP32 monitors to see Wi-Fi startup and the first forwarded messages.

## Technical details

| Setting | Value |
| --- | --- |
| Uno Timer0 | Arduino AVR core default fast PWM mode with prescaler 64. At 16 MHz, the counter ticks every 4 µs and overflows every 1.024 ms. The core overflow ISR maintains `millis()`. |
| Button ISR | D2 falling edge calls `buttonISR()`, which only sets a volatile flag. The main loop atomically consumes it and applies a 150 ms debounce interval. |
| UART | 9600 baud, 8N1. A maximum-length 26-byte state line, including CRLF, takes about 27 ms on one UART link. |
| Wi-Fi transport | UDP port 4210. Host AP at `192.168.4.1`, station B at `192.168.4.50`. |
| Host state updates | Scheduled every 40 ms. The host pauses play after 600 ms without a valid reply. |
| Ball movement | One step every 220 ms at the start of a point. Each paddle return reduces the interval by 10 ms down to 120 ms. |
| Ready pause | 400 ms after both players are ready |
| Wave and score display | Nine 80 ms wave frames (720 ms total), then 1,200 ms of score display between points |
| EEPROM layout | Host Uno byte at address `0` stores `10 * scoreA + scoreB`. Each digit must be in the range 0–5. |

The host uses `EEPROM.update()` after each point and on score reset. At boot it restores valid scores and uses 0–0 if the stored byte is invalid. The ball position and ready flags start fresh at boot.

## Test results and limitations

- The project report records a successful `PONG` reply on a local Uno–ESP32 UART link and a successful round trip through both Uno–ESP32 pairs over Wi-Fi.
- The timing values are firmware settings. End-to-end input latency remains unmeasured, and the second player's local paddle can move on screen before the host receives its new position.
- Score retention across a power cycle and reconnection still need hardware verification. The host can show the waiting symbol after a timeout, while the second station keeps its last frame until a new message arrives.
- The UART reads can wait up to the configured 30 ms timeout for the next byte of an incomplete line. The ESP32 client also waits for Wi-Fi during startup.

## Project files

- [Arduino Uno sketch](arduino_uno_kodas/arduino_uno_kodas.ino) — gameplay, display, input interrupt, and EEPROM.
- [ESP32 sketch](esp_kodas/esp_kodas.ino) — Wi-Fi setup and UART-to-UDP forwarding.
- [Project report](Wireless_Two_Player_Pong.pdf) — one-page design, timing, and test note with a photo appendix.
- [Wiring and prototype photos](Project%20wirings/) — circuit diagram and assembly photos.
