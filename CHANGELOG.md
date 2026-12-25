# Changelog

What changed for people who use Redbean, newest first. Each release has one section, `## <version> (<date>)`;
its text becomes the release notes.

## 0.3.2 (2026-12-25)

- Redbean needs less of your processor: running the unit takes about 30 % less CPU time while you play. That leaves more room before a small buffer starts to click.
- The busiest moments got cheaper too. A preset change costs about a third less at its peak, and saving a tone on the unit about two thirds less. Until now a save cost more than playing, for the few seconds it lasts.
- The sound is unchanged: in the tests Redbean puts out the same samples as 0.3.1, bit for bit.
- These figures were measured on Linux with an x86-64 processor. Windows and macOS have the same changes, but nothing was measured there.

## 0.3.1 (2026-12-21)

- Without audio, for example with your audio interface unplugged, the display no longer asks for a firmware you have already installed. It now says *NO AUDIO, CHECK AUDIO SETTINGS*. Plug the interface back in, or choose another device in your DAW's audio settings (in the standalone app: *Options → Audio/MIDI Settings*).
- Loading the firmware again, as the display asked, replaced the presets you had saved with the factory ones. If your firmware is installed, there is no need to load it again.
- *Load tone* and *Save tone* also tell you when audio is missing, instead of asking for the firmware.

## 0.3.0 (2026-12-21)

- The buttons on Redbean's panel now light up as they do on the unit: COMP, STOMP, MOD and DELAY while their effect is on, CAB/A.I.R. while a cab is loaded, EDIT in edit mode, TUNE in the tuner, and SAVE blinks while a tone is saved.
- TAP flashes on the beat while the delay or the modulation follows the tempo. Until now it looked lit all the time.
- The lights go out when the unit's firmware stops and come back when it runs again.

## 0.2.0 (2026-12-20)

- The standalone app on Linux lets you choose the buffer size with JACK, from 32 to 2048 samples, under *Options → Audio/MIDI Settings*. Until now it offered only the size your system happened to run at, with PipeWire usually 1024 samples (21 ms), which feels slow to play through. A smaller size responds sooner; if you hear clicks, take the next size up. With PipeWire the size holds while Redbean runs and goes back when you close it. A JACK server keeps it until something changes it.
- If another app or your system changes the buffer size while Redbean runs, Redbean now follows it and keeps playing at the new size.
- The sample rate with JACK is still your system's: JACK sets it for all apps at once.
- The plugin in your DAW is unchanged: there your DAW's audio settings decide the buffer size.

## 0.1.3 (2026-12-20)

- Lower latency: Redbean now adds 1.3 ms at 48 kHz (64 samples), down from about 3 ms. It was holding back more sound than it needed to.
- Your DAW is now told the whole delay. Until now it was told 99 samples at 48 kHz while the sound came about 149 late, so a Redbean track sat about 1 ms behind the others. Now it lines up, for example when you blend it with the dry guitar track or a second amp.

## 0.1.2 (2026-12-19)

- On macOS the standalone app now asks for access to your audio input the first time it starts. Until now macOS gave it silence on every input, your audio interface included, without ever asking. Click *Allow*; if you said no, turn Redbean on under *System Settings → Privacy & Security → Microphone*. The plugin in your DAW gets its input from the DAW and is unchanged.
- The scroll wheel turns the knobs and the selectors on macOS, with a trackpad and a Magic Mouse too: one step a notch, the way you scroll, also with natural scrolling. Shift+wheel still makes fine steps.
- Redbean has moved to github.com/60cycle/redbean, and your DAW now lists it under the maker *60 Cycle*. Your projects and presets load as before. The update check looks there from now on.

## 0.1.1 (2026-12-12)

- Changes you make on the unit are kept when you close Redbean, even if you close it right after turning a knob. The unit stores its current sound only after about 7 seconds without changes, so until now the last tweaks before closing could be lost, and the knobs came back as the preset had them. Redbean now has it store them as it closes, in the standalone app and in your DAW alike.

## 0.1.0 (2026-12-12)

- The standalone app on Windows can now use ASIO: choose it under *Options → Audio/MIDI Settings* for your audio interface's own driver and the lowest latency. It lists the ASIO drivers installed on your system, such as your interface maker's or ASIO4ALL.
- The standalone app on Linux can now use JACK for low latency. On systems with PipeWire, install its JACK layer (`pipewire-jack` on Debian and Ubuntu) and choose JACK in the audio settings.
- The plugin in your DAW is unchanged: there your DAW's audio settings decide the latency.

## 0.0.2 (2026-12-12)

- Installers: a setup program for Windows, an installer package for macOS and a `.deb` for Debian and Ubuntu put the plugin where your DAW finds it and the app in your menu. The zips are still there, to copy by hand or run in place; on other Linux systems, `install.sh` from the zip installs it for you.
- On macOS you now allow the installer once, in System Settings (Privacy & Security, Open Anyway), and that's all. The Terminal command is only needed for the zip.
- On Windows, the installer adds Microsoft Edge WebView2, which draws Redbean's window, where it is missing.
- Redbean tells you when a newer version is out: *Update* in the top bar opens its release page, × skips that version. Nothing is downloaded or installed by itself. It asks GitHub at most once a day, only while a Redbean window is open; the README says how to turn it off.
- Redbean has its own icon.

## 0.0.1 (2026-12-11)

- First release, a proof of concept. Redbean runs the PODxt's own firmware, version 3.01, so the sound is the unit's. It comes as a VST3 plugin for Windows, macOS and Linux, an Audio Unit on macOS, and a standalone app.
- Add the firmware update file once, by clicking the unit's display or dropping the file on the window. Every instance finds it from then on. Until then, a simple stand-in amp plays.
- The front panel works as on the unit. The eight amp knobs, the pedals, the effect switches and tap tempo are host parameters you can automate, and MIDI from your host reaches the unit.
- Presets you save on the unit are kept, in every project and every new instance.
- Limits: one instance takes a large share of one CPU core. Model packs, the USB audio and the foot controller are not supported.
