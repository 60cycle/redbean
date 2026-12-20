# Local changes to JUCE

The patches apply to JUCE 8.0.15 (https://github.com/juce-framework/JUCE), in either order.
Apply each with `git -C third_party/JUCE8 apply ../../plugin/patches/<name>.patch`.

1. `juce8-linux-webview.patch`: the Linux WebView loads WebKitGTK, GTK and their libraries by the names they have on
   every system (`libwebkit2gtk-4.1.so.0`, `libgtk-3.so.0`, ...). JUCE 8.0.15 asks for `libwebkit2gtk-4.1.so`,
   `libgtk-3.so`, ...: names that only the development packages install. Without them the WebView stays empty, and so did the editor
   on every machine the plugin was not built on. JUCE 9 has the same change.

2. `juce8-jack-buffer-size.patch`: the JACK device offers buffer sizes from 32 to 2048 samples and asks the server for
   the one chosen (`jack_set_buffer_size`). JUCE 8.0.15 only lists the server's current size. JACK changes the size
   for the whole server; PipeWire's JACK keeps it for as long as the app runs. When the size changes while the app
   runs (asked for here, by another client or by the server's settings), the device restarts its callback at the new
   size: JUCE 8.0.15 went on with buffers prepared for the old one.
