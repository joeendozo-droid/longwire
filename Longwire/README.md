# Longwire: beam instrument (VST3 / AU / Standalone)

Longwire is a physical model of the "beam" family of instruments: a long metal beam strung with low piano wire over magnetic pickups, played by striking, rubbing and bending. Its main lineage is Mickey Hart's Beam. It is not a sample library. Every sound is synthesized in real time.

## What's modeled
- **Played wire**: a digital waveguide string for each MIDI note, with 8 voices. Loss and stiffness filters give the piano-wire inharmonicity.
- **Sympathetic bank**: 13 open wires tuned to D (D Unison / D Octaves / Fifths / Off) with a per-wire detune. They ring along with whatever you play and beat against each other.
- **Beam body**: inharmonic free-bar modes that give the metallic clang of the beam itself.
- **Two pickups**: a movable position plus a spread control that offsets the second pickup for stereo. The pickup comb filtering and coil roll-off are modeled.
- **Strike**: mallet hardness (from felt to metal rod) and strike position.
- **Scrape**: friction noise with stick-slip flutter while a key is held. The **mod wheel** adds more scrape.
- **Slide / Dive**: each note starts N semitones away and glides into pitch. The **pitch wheel** bends everything, ±12 st by default (Bend knob).
- **Amp**: Drive, Sub (one octave down), Tone.
- **Space**: a long, dark FDN reverb.

Sustain pedal (CC64) is supported. The beam's home register is around **D1 (MIDI 26)**.

Presets: Init Beam, Space Drone, Metal Rod Strike, The Dive, Rub & Scrape, Growl, Fifths Choir.

## Building

### Easiest: GitHub builds it for you (Mac + Windows)
1. Create a new GitHub repo and push this folder to it.
2. Open the **Actions** tab. The "Build Longwire" workflow runs automatically.
3. Download the `Longwire-macOS` artifact. Copy:
   - `Longwire.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
   - `Longwire.component` → `~/Library/Audio/Plug-Ins/Components/` (Logic)
4. The build is ad-hoc signed, not notarized. If macOS blocks it, run:
   `xattr -cr ~/Library/Audio/Plug-Ins/VST3/Longwire.vst3 ~/Library/Audio/Plug-Ins/Components/Longwire.component`
   For Logic, run `killall -9 AudioComponentRegistrar` and then rescan in the Plugin Manager.

### Locally on a Mac
You need Xcode command-line tools and CMake (`brew install cmake`). Then run:
```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release -j
```
JUCE downloads automatically on the first configure.

### Offline demo renderer
`g++ -O2 -std=c++17 tools/render_demo.cpp -o render && ./render demo.wav`
