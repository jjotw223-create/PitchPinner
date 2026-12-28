[README.md](https://github.com/user-attachments/files/36943527/README.md)
# PitchPin: real-time pitch correction (VST3 + standalone)

## Build
Windows: install Visual Studio 2022 ("Desktop development with C++"), CMake and Git.
macOS: install Xcode command line tools, CMake and Git.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Output: build/PitchPin_artefacts/Release/VST3/PitchPin.vst3
Copy it to C:\Program Files\Common Files\VST3 (Windows) or ~/Library/Audio/Plug-Ins/VST3 (macOS), then rescan in your DAW.

No compiler? Push this folder to a GitHub repo; the Actions tab builds Windows and macOS versions to download.
macOS may block unsigned downloads: xattr -cr PitchPin.vst3

## Controls
- Key, Scale: the notes the voice is pulled to
- Speed: 0 ms = hard robotic effect, 50-150 ms = natural
- Amount: how much of the correction is applied
- Voice: pitch detection range (High, Mid, Low)
- A4: reference tuning
- MIDI Target: follow the held MIDI note instead of the scale (last note wins)

## Limits
- One voice at a time (not chords or full mixes).
- Latency is 12.5 ms, reported to the host.
- No formant correction: large shifts change the vocal character.

## Licence note
JUCE has its own licence terms (AGPLv3 or commercial). Check them before distributing.
