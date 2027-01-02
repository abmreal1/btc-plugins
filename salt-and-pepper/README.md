# Salt & Pepper, Crown and Vyno Snap

Seven plugins by **BTC Studios**, built on the same framework as the rest of the BTC line (C++17, JUCE 7.0.12). VST3 and AU on Mac, VST3 on Windows.

| Plugin | What it does |
|---|---|
| **Salt Shaker** | One big knob: three-band compression and clipping in four flavours, with level match |
| **Double Pinch** | Up to four extra takes from one, each with its own delay, detune, pan and level |
| **Pepper Crack** | Harmonic exciter with tune, colour and a "hear what's added" button |
| **Slow Cure** | Fast optical-style leveller |
| **Crown Opto** | Slower tube-style optical leveller |
| **Crown G1** | Compressor and expander with a curve you can drag, sidechain and key filter |
| **Vyno Snap** | Drop a screenshot of any plugin; get presets for the BTC plugins that do the same job |

Every one has the Vyno.ai button, which measures the track on your computer and sets the plugin up, and links to the Vyno Mix Assistant. When the DAW passes on track names, Vyno.ai also sees which other BTC plugins share the track and does less of a job that is already being done.

**Vyno Snap** sends the picture to Anthropic, with the user's own API key, only when they read one. Without a key, Copy question and Paste answer do the same through the Claude app.

## Build and test

    cmake -B build -DSP_TESTS=ON && cmake --build build -j4
    build/test_SlowCure_artefacts/Release/test_SlowCure .

`Assets/catalog.json` is the list of settings Vyno Snap may use. After changing a plugin's parameters, rebuild it with `tools/make_catalog.py`.

## Licences

JUCE is used under the GPLv3, so these plugins and this source are GPLv3 too. Fonts (Nunito, Fredoka, Pacifico) are SIL Open Font License. The sound code, presets and artwork are original: no other company's code, presets, samples or measurements are included, and these are not emulations endorsed by anyone.
