# ESP32-C3 Mini Desk Companion Robot

An autonomous, battery-powered interactive desktop companion robot built around the **ESP32-C3** microcontroller. It combines an expressive **1.3" SH1106G OLED** face, a **VL53L0X Time-of-Flight (ToF)** laser rangefinder for room scanning and active person tracking, a **2-axis Pan/Tilt SG90 servo gimbal**, and a **TTP223 capacitive touch** gesture engine with dual personality modes (**Robo Mode** & **Puppy Mode**).

![ESP32-C3 Mini Desk Robot](robot_front.jpg)

> **Photos & Demo Videos:** More build photos (side view, rear dual-servo mount, sad expression) and live **demo videos** are available in the [`images/`](images/) folder:
> - [`images/demo.mp4`](images/demo.mp4) — Live action demo video 1
> - [`images/demo_2.mp4`](images/demo_2.mp4) — Live action demo video 2
> - [`images/side_view.jpg`](images/side_view.jpg) — Side profile & pan/tilt assembly
> - [`images/back_servos.jpg`](images/back_servos.jpg) — Rear 2-DOF SG90 gimbal & wiring
> - [`images/sad_expression.jpg`](images/sad_expression.jpg) — Sad expression HUD (`29cm`, `89%` battery)
> - [`docs/technical_reference.pdf`](docs/technical_reference.pdf) — Complete hardware & firmware technical reference PDF

---

## What the Project Does

The robot sits on your desk as an interactive companion:
- **Scans & Tracks:** Sweeps an 8-point room pattern looking for a person (up to 150 cm in search mode, tightening to 100 cm once locked on so background room motion doesn't steal focus). If you shift left or right out of the laser cone, it quickly sweeps locally around the last radar return (`±14°` / `±28°`) using your last movement direction, and if you leave the room, it starts a full 8-point room search from the last radar angle before starting the sleep countdown.
- **Reacts to Close Proximity (`< 9 cm`):** Widens eyes, smiles, or winks dynamically in Robo Mode (or shows an excited panting face with floating hearts in Puppy Mode).
- **Responds to Touch Gestures:** Recognizes multi-taps (1 to 8+), long holds (3 s / 6 s), combo gestures, and a secret `Tap → Hold → Tap` switch between **Robo Mode** and **Puppy Mode**. After every gesture's unique head tilt/pan animation, the head smoothly returns to its previous locked room position.
- **Protects Power & Sleeps:** Sequences only one servo at a time with decoupling capacitors and soft stepping (`1.5°` / `22 ms`) to eliminate brownouts on single-cell 18650 power, monitors battery percentage via a 2:1 resistor divider, and enters deep power-save sleep (`80 MHz`, laser off, dimmed OLED) after inactivity.

---

## Bill of Materials (BOM)

| Category | Component | Specification / Model | Qty | Role in System |
| :--- | :--- | :--- | :---: | :--- |
| **Microcontroller** | ESP32-C3 | RISC-V single-core Wi-Fi/BLE MCU (`160 MHz` active / `80 MHz` sleep) | 1 | Main state machine, native LEDC PWM servo control, I²C master, ADC battery monitor |
| **Display** | OLED Display | 1.3" `128×64` Monochrome I²C OLED (`SH1106G`, addr `0x3C`) | 1 | Renders procedural eyes, Robo/Puppy modes, distance HUD, battery meter, and animations |
| **Proximity Sensor** | ToF Laser Sensor | `VL53L0X` Time-of-Flight IR rangefinder (`0x29`, Long Range mode) | 1 | Dynamic `150 cm` room search, `100 cm` desk lock-on, and `< 9 cm` close-proximity interaction |
| **Touch Interface** | Capacitive Touch Sensor | `TTP223` digital touch module (Active-HIGH) | 1 | Multi-tap (`1–8+`), hold (`3 s` / `6 s`), combo (`4+ taps + 2 s hold`), and `Tap → Hold → Tap` mode toggle |
| **Actuators** | Micro Servo Motors | `SG90` 9g `180°` analog micro servos (Pan & Tilt) | 2 | 2-DOF head tracking (`66°–114°` Pan, `60°–110°` Tilt), scheduled strictly one motor at a time |
| **Battery & Charging** | Li-Ion Cell & Charger | `3.7 V` (`4.2 V` max) `18650` Li-ion cell + `TP4056` USB-C charging/protection module | 1 | Rechargeable portable power source with under-voltage protection |
| **Voltage Regulation** | 5 V Boost Converter | DC-DC Step-Up Boost Module (`3.7 V → 5.0 V`) | 1 | Supplies stable `5 V` rail for the SG90 servos and TTP223 |
| **Brownout Protection** | Decoupling Capacitors | `100 µF` electrolytic capacitors (`16 V` or `25 V` rated) + `0.1 µF` ceramic | 2+ | Placed across the servo `5 V` rail and ADC sense to absorb startup/stall current spikes |
| **Voltage Divider** | Precision Resistors | `100 kΩ` (`1/4 W`, 1% tolerance) resistors (`R1` and `R2`) | 2 | Halves `V_BAT` (`~3.0–4.2 V`) to `1.5–2.1 V` for safe 12-bit ADC reading (`DIVIDER_RATIO = 2.025`) |
| **Prototyping** | Perfboard & Headers | Hand-soldered perfboard, pin headers, `22–26 AWG` wire, custom enclosure | 1 set | Structural wiring harness and modular sensor mounting |

---

## Pinout & Hardware Architecture

The hardware separates high-current servo actuation on a regulated **5 V boost rail** (`18650 → TP4056 → 5 V Step-Up + 100 µF decoupling caps`) from sensitive **3.3 V I²C logic**, sharing a common ground across all modules.

| ESP32-C3 Pin | Signal / Bus | Connected Component | Firmware & Electrical Notes |
| :--- | :--- | :--- | :--- |
| **`GPIO 0`** | `ADC1_CH0` | Battery Voltage Divider Midpoint (`R1`/`R2`) | Sampled only when both servos are idle (`≥ 400 ms` after motor stop) |
| **`GPIO 3`** | `LEDC PWM (50 Hz)` | **Pan Servo** (`SG90` Signal) | Constrained to `66°–114°` (`90°` center); PWM released when idle |
| **`GPIO 4`** | `LEDC PWM (50 Hz)` | **Tilt Servo** (`SG90` Signal) | Constrained to `60°–110°` (`< 90°` tilts up, `> 90°` tilts down) |
| **`GPIO 5`** | `I2C SDA (400 kHz)` | `SH1106G` OLED (`0x3C`) + `VL53L0X` (`0x29`) | Shared I²C data line (`3.3 V` logic) |
| **`GPIO 6`** | `I2C SCL (400 kHz)` | `SH1106G` OLED (`0x3C`) + `VL53L0X` (`0x29`) | Shared I²C clock line (`3.3 V` logic) |
| **`GPIO 7`** | Digital Input | `TTP223` Capacitive Touch `OUT` | Debounced (`20 ms` press / `55 ms` release); active-HIGH |
| **`3V3` / `GND`** | Power & Ground | OLED, `VL53L0X`, `R2` Ground | Common ground shared across `3.3 V` logic, `18650`, and `5 V` boost rail |

---

## Touch Gesture Reference

All touch interactions on `GPIO 7` include a `3.5 s` post-touch proximity grace period, custom OLED animations in both Robo and Puppy modes, and automatic return to the pre-gesture locked pan/tilt position once finished:

| Touch Gesture | Screen Expression | Robo Mode vs. Puppy Mode | Head Motion & Timing |
| :--- | :--- | :--- | :--- |
| **1 Tap** | Happy (`^ ^`) | Curved happy arches / floppy ears + fast-wagging tongue | Cheerful nod (`74° → 84° → 72° → 82° → 70°`) for `2.2 s` |
| **2 Taps** | Playful Wink | Left eye open, right eye winking / glossy puppy eye + wink | Playful tilt (`78°`) + side glance (`+5°` Pan) for `2.2 s` |
| **3 Taps** | Pulsing Heart Eyes | Large pulsing hearts / floppy ears + pulsing hearts + tongue | High look-up (`62°`) + gentle sway (`±4°` Pan) for `3.8 s` |
| **4 Taps** | Angry Face | Furrowed V-brows + steam puffs / growling zig-zag mouth | Grumpy downward tilt (`102°`) + pounce (`±4°` Pan) for `2.8 s` |
| **5–7 Taps** | `LEVIOSA!` Spell | Swish-and-flick wand with sparkles + flying broomstick | Floating look-up (`61°`) + sweeping Pan (`±7°`) for `10 s` |
| **4+ Taps + 2 s Hold** | `LUMOS!` Spell | Angled wand igniting a pulsing light orb + beams | High shine-up (`62°`) + aiming Pan (`±5°`) for `10 s` |
| **8+ Taps** | Harry Potter Titles | Lightning-bolt logo, serif subtitles & animated emblems (`1/8–8/8`) | Cinema look-up (`66°`) stepping across Pan (`82°–98°`) for `20.8 s` |
| **Direct Hold 3 s** | Clapping Hands | Animated clapping hands with impact sparks & happy eyes | Celebration look-up (`64°`) for `3.8 s` |
| **Direct Hold 6 s** | Birthday Celebration | `HAPPY BIRTHDAY DHRITI ♥` banner (`5 s`) + party blower (`4.2 s`) | Celebration look-up (`64°`) shifting Pan `86° → 95°` (`9.2 s`) |
| **Tap → Hold → Tap** | Mode Switch | Toggles **Robo Mode** ↔ **Puppy Mode** (`P` badge in HUD) | Attentive look-up (`68°`) for `1.6 s` |

---

## Key Firmware Features

- **Brownout-Safe Single-Motor Scheduler:** Only one servo (`MOTOR_PAN` or `MOTOR_TILT`) moves at a time with `1.5° / 22 ms` stepping, `120 ms` axis cooldown (`150 ms` on early lock stop), and immediate PWM release (`0` duty) at target.
- **Pose-Preserving Touch Gestures:** Captures the locked room-scan pan & tilt before any gesture starts and cleanly restores it once the animation completes.
- **Active Lost-Beam Tracking & Smart Room Search:** Tracks side-to-side movement using a fast local sweep (`±14°`, `±28°`) around the last radar return (`lastRadarPan`) biased by `lastTrackDir`. If the person leaves completely, the 8-point room scan starts from the angle closest to `lastRadarPan` before starting the sleep timer.
- **Multi-Stage Inactivity & Sleep:** Waits for a full room scan if no person is locked on (or `30 s` untouched when locked on), then runs `Sad (16 s) → Sad Down with laser off (8 s) → Yawn (2.8 s) → Power-Save Sleep` (`80 MHz` CPU, `1 FPS` OLED at min contrast, touch wake-up).
- **Low-Battery Protection:** Triggers a flashing `LOW BATTERY! Plug USB-C to charge` warning and disables servos when battery voltage stays `≤ 3.55 V`.

---

## Flashing with Arduino IDE

1. Open [`firmware/mini_desk_robot.ino`](firmware/mini_desk_robot.ino) in **Arduino IDE** (let Arduino IDE create the enclosing sketch folder if prompted).
2. Install the **esp32** board package by Espressif Systems and select **`ESP32C3 Dev Module`**.
3. Set **Tools → USB CDC On Boot → `Enabled`** (for Serial output over native USB).
4. Install these libraries via **Library Manager**:
   - `Adafruit GFX Library`
   - `Adafruit SH110X`
   - `Adafruit_VL53L0X`
5. Select your COM port (hold `BOOT`, tap `RST`, release `BOOT` if the board is blank/bootlooping) and click **Upload**.

---

## Repository Structure

```text
mini-desk-robot/
├── README.md                              # Project overview, BOM, pinout & gesture guide
├── LICENSE                                # MIT License
├── robot_front.jpg                        # Main hero photo
├── firmware/
│   └── mini_desk_robot.ino                # Final Arduino C++ firmware
├── images/
│   ├── back_servos.jpg                    # Rear pan-tilt servo assembly photo
│   ├── demo.mp4                           # Demo video 1 of the robot in action
│   ├── demo_2.mp4                         # Demo video 2 of the robot in action
│   ├── sad_expression.jpg                 # Sad face expression photo
│   └── side_view.jpg                      # Side profile photo
└── docs/
    └── technical_reference.pdf            # Hardware & firmware technical reference
```
