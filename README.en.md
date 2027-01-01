# BeatVernier

[한국어](README.md) · **English** · **1.0 RC2** · Release candidate

See how early or late each bass note lands as you play. **−12 ms** means you played 12 milliseconds early. **+8 ms** means you played 8 milliseconds late.

Choose which beats you hear and how finely BeatVernier measures your playing. Try hearing only beats 2 and 4 while checking your timing against a sixteenth-note grid.

![BeatVernier practice view with mint bars above beats 2 and 4](docs/windows-0.7.png)

*Example from 0.7. The bars above the numbers mark audible clicks. The grid at the bottom sets the timing reference.*

## Your first practice session

**Windows 10 or 11 x64** · Close your DAW, run `BeatVernier-Setup.exe` and select **English**. The standalone app and VST3 are checked by default. The desktop shortcut is optional. Launch BeatVernier from Start.

**macOS 12+** · Open `BeatVernier.dmg` on Intel or Apple Silicon. Drag the app to Applications. In Finder, press Shift-Command-G and copy the plug-in to `~/Library/Audio/Plug-Ins/VST3`. Create the folder if necessary. [Installation guide](macos/Install.txt)

Windows code signing and Apple notarization are pending. Your OS may block this test build. GitHub’s **Code → Download ZIP** contains [source code](docs/build.md).

1. **Choose your input.** In Setup → Audio, select **DI** and the channel your bass is plugged into. For a laptop microphone, choose **MIC**.
2. **Check your sound.** Connect wired headphones and turn the volume down. To hear your bass through the app, select its input under **Monitor** and turn off Direct Monitor on your interface.
3. **Set the click.** Choose 80 BPM and **1/16** at the bottom. Shift-click **2** at the top, then click **4**.
4. **Press Start.** Wait for the four-beat count-in. Play steady eighth notes on one pitch for four bars. Then try a familiar bass line at the same tempo.

**Reading the display** · Dots to the left are early. Dots to the right are late. A wide spread can reveal uneven timing even when the average is near zero. Rests are unscored.

## Practice in your DAW

Your Windows x64 or macOS DAW must support **VST3 audio effects**. AU for Logic Pro and GarageBand is not included.

1. Install the VST3 as described above. Reopen your DAW and rescan for plug-ins.
2. Insert **BeatVernier** as an effect on your bass audio track. Enable input monitoring and arm the track if required. Keep the plug-in window open while practicing.
3. **To play along with a song**, choose **DAW** and start playback. Scoring uses the tempo and musical position supplied by your DAW.
4. **To use the internal metronome**, press **+ CLICK**. This also works with playback stopped if your DAW continues processing audio on the track.

<details>
<summary>Plug-in missing after installation? Example for REAPER</summary>

In REAPER, open Preferences → Plug-ins → VST → Edit path list → Add. Add `%LOCALAPPDATA%\Programs\Common\VST3` and select **Re-scan**. In other DAWs, check the host’s VST3 search paths and scanning options.

</details>

RC2 includes **BeatVernier** with its own click. Keep the separate **BeatVernier Click** plug-in if older projects use it. **Turn off the internal click before recording the track output or rendering in real time.** It can be audible in the result.

On Linux, see the [standalone, CLAP and VST3 build commands](docs/build.md).

## Try a different exercise

| Goal | What to do |
|---|---|
| Keep time with just the downbeat | Shift-click **1** at the top. |
| Hold the tempo through silence | Enable **GAP** in Setup → Rhythm. The click drops out every fourth bar. |
| Explore swing | Select **SWING** at the bottom. Adjust the split from 55% to 67% in Rhythm. Click the center to restore 2:1. |
| Play behind the beat | Set **TARGET** to **+10 ms**. A note 10 ms after the beat will read 0 ms. |

## Save and compare sessions

Choose **Summary / Export** in the options menu to save a CSV, Markdown or text report, or copy a coaching prompt. Save before starting another session or closing the plug-in window.

Save [trends.html](tools/trends.html) locally, open it in a browser and select multiple CSV reports to compare weekly timing consistency and the percentage of notes within ±10 ms of your target. The tool’s labels are in Korean. It reads both English and Korean exports. BeatVernier does not record raw audio or automatically upload your logs.

[Report an issue](https://github.com/beomsangkim/BeatVernier/issues/new) · [Detailed guide in Korean](docs/guide.md)

## Development and testing

BeatVernier started as a way to check a note’s timing without stopping to zoom in on a waveform. RC2 still needs hands-on testing with Windows audio interfaces, VST3 hosts and Mac hardware.

<details>
<summary>Implementation, tests and credits</summary>

The [C++20 analysis engine](Timing.h) compares detected note onsets with the timing grid. The Windows standalone is about 340 KiB and each VST3 module is about 292 KiB. The plug-in reports zero additional samples of latency. Your interface and driver still contribute to monitoring latency.

[Design and benchmark notes in Korean](docs/background.md) · [Test results in Korean](docs/validation.md) · [Build commands](docs/build.md) · [Dependencies](cmake/Dependencies.cmake)

Thanks to Jakob Abeßer and Fraunhofer IDMT for publishing the [IDMT-SMT-Bass-Single-Track dataset](https://doi.org/10.5281/zenodo.7544099), and to Hegel Pedroza et al. for publishing [Guitar-TECHS](https://zenodo.org/records/14963133) (ICASSP 2025, `CC BY 4.0`), used to evaluate bass and electric guitar onset detection. The recordings and annotations are not redistributed.

</details>

[Apache 2.0](LICENSE) · [Korean font license](docs/Hangul-OFL.txt)
