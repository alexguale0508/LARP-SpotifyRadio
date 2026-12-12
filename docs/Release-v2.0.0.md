# Spotify Radio v2.0.0

The biggest update in the history of Spotify Radio is here.

What started as a simple Spotify integration now brings multiple music sources, native real-time metadata, personal listening devices, spatial audio, and a new visual identity to the game’s radio.

Built with the community, for the community.

## What’s new

### Multiple music sources

- Spotify desktop, YouTube Music through **YTMDesktop**, and local music.
- Change sources and select a music folder in the installer. Local playback supports shuffle, optional subfolders, and MP3, FLAC, WAV, M4A, AAC and WMA when the Windows codecs can decode them.
- YTMDesktop has a separate volume control and optional autoplay. Spotify and local music use the radio master level.

### Real-time native metadata

Song titles and artists now update in the original radio wheel while it stays open, when you skip a song or let it advance. All three sources feed the same metadata path. The media card is optional.

### Headphones, AirPods, portable radios and speakers

Listen through the character’s in-game headphones or AirPods in stereo, or tune a supported portable radio or speaker through the game’s interface. Portable playback stays at the tuning position, fades with distance, and supports power and low, medium, and high volume. The selected music source carries over between headphones, portable radios and vehicles.

### Spatial audio and loader compatibility

ViceHook and VISE share the same audio processing, gain, normalization and attenuation. The vehicle keeps its default exterior range of 35 meters, with smooth transitions as you enter or leave. One audio voice handles vehicle and personal playback to avoid duplicate sound. The mod, installer, and new station artwork were manually validated in VODKA.

### Experimental playback controls

Use **J** or **Square / Xbox X** for the previous song and **L** or **Circle / Xbox B** for the next while Spotify Radio is selected and the radio wheel is open. Play/pause defaults to **Ctrl+Alt+K**. Bindings are configurable in `SpotifyRadio.ini`. Controls may respond late or miss an input.

### Redesigned installer and station artwork

The standalone installer offers English and Spanish, explicit selection and migration between ViceHook and VISE, source and audio settings, diagnostics, updates, and uninstallation. The new station logo, application icons and installer palette use pink, turquoise and violet.

## Installation and known limitations

Use `SpotifyRadioSetup.exe` on Windows x64 with a supported game build and an already installed ViceHook or VISE. Close the runner before installing, updating, or changing loaders. Keep the original game backups if the installer reports a verification problem. Follow the [English and Spanish installation guide](https://github.com/alexguale0508/LARP-SpotifyRadio/blob/v2.0.0/INSTALL.txt).

- **Spotify desktop** needs local playback on **This computer** and a separate playback output that is physically inaudible. Keep the runner on its normal output.
- **YTMDesktop** requires the desktop app, unmuted, with manual assignment to an alternate inaudible output. Browser tabs are unsupported. Desktop controls and metadata can depend on the media session exposed by the app.
- **Local music** requires Windows Media Foundation and the appropriate codecs. It can play offline and needs no alternate output.
- Brief audio interruptions, temporary playback failures and missed controls are still possible. Behavior varies with game build, source, loader and audio device. Linux and Proton support is deferred.

Please report reproducible issues with your game build, mod loader and version, music source and steps. Use the installer’s diagnostics export when possible. [GitHub Issues](https://github.com/alexguale0508/LARP-SpotifyRadio/issues).

## Community contributions

Special thanks to **SardineCat**, **Yannam-Builds**, **Yuykkk**, **Nipeno** and **letilav0**. The [credits and notices](https://github.com/alexguale0508/LARP-SpotifyRadio/blob/v2.0.0/CREDITS.md) list their contributions alongside the other collaborators and technical references.

## A message from the developer

Spotify Radio has come a long way since its first release.

Seeing this project grow from a simple Spotify integration into a complete in-game music experience has been incredible.

Thank you to everyone who downloaded the mod, tested builds, reported bugs, contributed code, and supported the project along the way.

More improvements, stability updates, and features will come over time.

**Enjoy your music, wherever Vice City takes you.**

Developed by **Alex Guale**.

> Your music. Your radio. Your Vice City.

---

*Spotify Radio is an independent, unofficial community project and is not affiliated with or endorsed by Rockstar Games, Spotify, Google, or Apple.*
