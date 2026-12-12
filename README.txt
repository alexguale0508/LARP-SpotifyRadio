SPOTIFY RADIO 2.0 COMMUNITY EDITION — RC.1
Alex Guale Muñoz

ESPAÑOL

Spotify Radio reproduce Spotify de escritorio o música local en el sistema de
audio espacial existente. Mantiene la atenuación exterior de 35 metros. La
fuente Spotify sigue siendo la predeterminada; la fuente se puede cambiar desde
el instalador con el runner cerrado.

El paquete incluye un instalador gráfico bilingüe autónomo. No requiere Node.js,
Visual Studio, Git ni herramientas de desarrollo en el equipo del usuario.
Requiere Windows x64, los recursos originales de la versión de juego admitida,
y un runner con ViceHook o VISE ya instalado. El instalador no instala loaders.
Si los dos están disponibles, elige explícitamente el que vas a usar.

Fuentes disponibles:
- Spotify de escritorio: GSMTC y captura WASAPI del proceso. Mantén Spotify
  abierto y asígnalo a una salida alternativa que no se escuche físicamente.
- Música local: MP3, FLAC, WAV, M4A, AAC y WMA mediante Media Foundation. No
  requiere Spotify, Internet ni una salida silenciosa.
- YTMDesktop: fuente experimental para la aplicación de escritorio. Usa su
  sesión multimedia o el título de su ventana y captura solo su árbol de
  procesos. No admite pestañas del navegador. Déjala sin silenciar y configura
  manualmente una salida alternativa inaudible. Compatibilidad en juego pendiente.

Los controles J/L y X/B solo actúan cuando Spotify Radio está seleccionada y
la rueda está abierta. Se pueden reasignar desde SpotifyRadio.ini. La tarjeta,
los avisos y las opciones de YTMDesktop son configurables.

La actualización nativa de título y artista utiliza una pasada de layout
validada y notificaciones Text/RawText. Las pruebas automatizadas son
simulaciones; la actualización visible con la rueda abierta todavía necesita
validación dentro del juego. VISE y ViceHook compilan desde el núcleo compartido,
pero la candidata no se declara validada dentro del juego con ninguno de ellos.
Consulta docs/Community-rc1.md y docs/PR5-sardinecat-integration.md para el
alcance de pruebas, limitaciones, trazabilidad y atribuciones.

Instala y desinstala con SpotifyRadioSetup.exe en una copia aislada del juego.
Conserva el INI y los respaldos originales. No distribuye recursos del juego,
ViceHook, VISE, VODKA ni YTMDesktop.

Licencia del proyecto: GPL-3.0-or-later. Los créditos y licencias de terceros
están en LICENSE, installer/third-party y los documentos de la candidata.

ENGLISH

Spotify Radio plays Spotify desktop or local music through the existing spatial
audio system. Its exterior attenuation range remains 35 meters. Spotify remains
the default source; change the source in the installer while the runner is closed.

The package includes a bilingual standalone graphical installer. End users do
not need Node.js, Visual Studio, Git, or development tools. Requires Windows x64,
the supported game's original resources, and a runner with ViceHook or VISE
already installed. The installer does not install loaders. If both are present,
select the loader explicitly.

Available sources:
- Spotify desktop: GSMTC and WASAPI capture of the app process. Keep Spotify
  open and assign it to an alternate output that cannot be heard physically.
- Local music: MP3, FLAC, WAV, M4A, AAC, and WMA through Media Foundation. No
  Spotify, Internet, or silent output is required.
- YTMDesktop: experimental desktop-app source. Uses its media session or window
  title and captures only its process tree. Browser tabs are unsupported. Keep
  the app unmuted and manually assign an alternate inaudible output. In-game
  compatibility is pending.

J/L and X/B controls act only while Spotify Radio is selected and the radio wheel
is open. Reassign them in SpotifyRadio.ini. The media card, notices, and
YTMDesktop options are configurable.

Native title and artist refresh uses a signature-checked layout pass and
Text/RawText notifications. Automated tests are simulations; visible refresh
with the wheel open still needs in-game validation. ViceHook and VISE adapters
build from the shared core, but in-game compatibility is not claimed for this
candidate. See docs/Community-rc1.md and docs/PR5-sardinecat-integration.md for
test scope, limitations, changes, and attributions.

Install or uninstall with SpotifyRadioSetup.exe in an isolated game copy.
Keep the INI and original-resource backups. Game resources, ViceHook, VISE,
VODKA, and YTMDesktop are not included.

Project license: GPL-3.0-or-later. Third-party notices and licenses are in
LICENSE, installer/third-party, and the candidate documentation.
