# BeatVernier

[한국어](README.md) · **English** · **1.0 RC1** · Release candidate

See how early or late each bass note lands as you play. **−12 ms** means you played 12 milliseconds early. **+8 ms** means you played 8 milliseconds late.

Choose which beats you hear and how finely BeatVernier measures your playing. Try hearing only beats 2 and 4 while checking your timing against a sixteenth-note grid.

![BeatVernier practice view with mint bars above beats 2 and 4](docs/windows-0.7.png)

*Example from 0.7. The bars above the numbers mark audible clicks. The grid at the bottom sets the timing reference.*

## Your first practice session

**These steps use the Windows standalone app.** Extract the entire Windows package and run `BeatVernier.exe`. GitHub’s **Code → Download ZIP** contains source code. To build it yourself, see the [build commands](docs/build.md).

1. **Choose your input.** In Setup → Audio, select **DI** and the channel your bass is plugged into. For a laptop microphone, choose **MIC**.
2. **Check your sound.** Connect wired headphones and turn the volume down. To hear your bass through the app, select its input under **Monitor** and turn off Direct Monitor on your interface.
3. **Set the click.** Choose 80 BPM and **1/16** at the bottom. Shift-click **2** at the top, then click **4**.
4. **Press Start.** Wait for the four-beat count-in. Play steady eighth notes on one pitch for four bars. Then try a familiar bass line at the same tempo.

**Reading the display** · Dots to the left are early. Dots to the right are late. A wide spread can reveal uneven timing even when the average is near zero. Rests are unscored.

## Practice in your DAW

The **Windows x64 plug-in** is designed for DAWs that load **VST3 audio effects**. Plug-in scanning and monitoring vary by host. Compatibility has not been verified in every DAW.

1. Close your DAW and run `Install-VST3.cmd` from the extracted Windows VST3 package. Reopen your DAW and rescan for plug-ins.
2. Insert **BeatVernier** or **BeatVernier Click** as an effect on your bass audio track. Enable input monitoring and arm the track if required. Keep the plug-in window open while practicing.
3. **To play along with a song**, choose **DAW** and start playback. Scoring uses the tempo and musical position supplied by your DAW.
4. **To use the internal metronome**, press **+ CLICK**. This also works with playback stopped if your DAW continues processing audio on the track.

<details>
<summary>Plug-in missing after installation? Example for REAPER</summary>

In REAPER, open Preferences → Plug-ins → VST → Edit path list → Add. Add `%LOCALAPPDATA%\Programs\Common\VST3` and select **Re-scan**. In other DAWs, check the host’s VST3 search paths and scanning options.

</details>

Both plug-ins include a click. For existing projects, install the edition you originally used. **Turn off the internal click before recording the track output or rendering in real time.** It can be audible in the result.

**Other platforms** · On macOS 12 or later, install Xcode Command Line Tools and run `bash macos/build.command` from the repository root. Select your interface as the default input and allow microphone access. On Linux, see the [standalone, CLAP and VST3 build commands](docs/build.md). The Linux standalone provides a visual beat.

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

BeatVernier started as a way to check a note’s timing without stopping to zoom in on a waveform. RC1 still needs hands-on testing with Windows audio interfaces, VST3 hosts and Mac hardware.

<details>
<summary>Implementation, tests and credits</summary>

The [C++20 analysis engine](Timing.h) compares detected note onsets with the timing grid. The Windows standalone is about 340 KiB and each VST3 module is about 292 KiB. The plug-in reports zero additional samples of latency. Your interface and driver still contribute to monitoring latency.

[Design and benchmark notes in Korean](docs/background.md) · [Test results in Korean](docs/validation.md) · [Build commands](docs/build.md) · [Dependencies](cmake/Dependencies.cmake)

Thanks to Jakob Abeßer and Fraunhofer IDMT for publishing the [IDMT-SMT-Bass-Single-Track dataset](https://doi.org/10.5281/zenodo.7544099) used to evaluate bass onset detection. The recordings and annotations are not redistributed.

</details>

[Apache 2.0](LICENSE) · [Korean font license](docs/Hangul-OFL.txt)
