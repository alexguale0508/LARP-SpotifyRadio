# Spotify Radio v2.0.0-rc.1 · Community Edition

Candidata para validación local en Windows x64. Base oficial: etiqueta `v1.1.3-pre-release` (daf83cda070e458b1bbc59a2a01f267da7ab3aec). Los resultados de simulación, las pruebas de los ejecutables y las comprobaciones dentro del juego tienen alcances distintos.

## Instalación

1. Cierra el juego y los auxiliares. Abre `SpotifyRadioSetup.exe` y selecciona el runner y la carpeta del juego. Para validar esta candidata utiliza una copia aislada. El instalador necesita los recursos originales de la revisión admitida. Verifica SHA-256 antes de parchear `data.rpf` y `data/ttdb/ui/ttdb_ui.ttpf`.
2. **Detección automática** permite instalar cuando hay un único cargador apto. Si hay dos, elige **ViceHook** o **VISE** de forma explícita y pulsa **Instalar**. Para migrar una instalación gestionada, elige el otro cargador y pulsa **Cambiar cargador**. Conserva el INI exacto y deja los recursos y respaldos en su sitio. Si el destino ya tiene un INI distinto, la operación se detiene para preservar los dos archivos. Si aparece **Recuperar**, úsalo para completar o descartar la transacción anterior antes de volver a intentar la operación.
3. La fuente inicial es Spotify de escritorio. Para esa fuente, abre **Configurar audio** y asigna solo Spotify a una salida físicamente silenciosa. Usa **Confirmar y probar**. Para local, edita `SpotifyRadio.ini`, usa `Mode=folder` y define `Folder`; Shuffle y Subfolders se configuran allí. Para un reproductor de escritorio adicional usa `Mode=external`, el `ExecutablePath` absoluto y el `SessionId` exacto de Windows. En modo externo asigna manualmente la salida separada de la aplicación. Reinicia el runner después de cambiar la fuente o la tarjeta.
4. Los atajos iniciales actúan con la estación elegida y el juego en primer plano. Ctrl+Alt+K pausa o reanuda, L avanza, J retrocede, U sube el volumen y M lo baja. Los códigos se pueden editar o desactivar en `[Controls]`. Para XInput, define la máscara modificadora y las combinaciones. Por defecto no se activan botones del mando.
5. **Desinstalar** quita los binarios gestionados y conserva el INI personalizado. Si otro runner comparte la carpeta, conserva el parche. Al retirar el último propietario se restauran ambos recursos. Quedan archivos pequeños de bloqueo SQLite para coordinar instalaciones futuras.

El EXE incluye un runtime privado de Node.js y tiene opciones de instalación y desinstalación. Para compilar el código usa `build.cmd` con MSVC x64, .NET Framework y Windows SDK. `installer/Build.ps1` verifica el Node.js requerido y compila el instalador desde el árbol actual. El ZIP contiene el código fuente correspondiente y las licencias. Los recursos originales y los loaders se consiguen por separado.

## Cambios y trazabilidad

| Secciones originales | Resultado |
| --- | --- |
| 1–4, 20–24 | Rama local por funcionalidad y etiqueta publicada intacta. Núcleo compartido ViceHook/VISE. Adaptador ABI 1.1, registro de tick, comprobaciones individuales de natives y firmas originales del juego. Mutex por proceso antes de lanzar auxiliares o registrar estación. Logo original. |
| 5–6 | Instalador gráfico bilingüe. Reconoce estructuras ViceHook, VISE independiente y VISE dentro del runner. Usa nombres PE originales cuando están presentes. La aptitud del instalador comprueba archivos Windows x64 y, para VISE independiente, el proxy x64 junto al runner. El juego aún debe confirmar la carga del ABI. Diario persistente con recuperación, copias por carpeta, registro de propietarios y SHA-256. Migra a propiedad compartida una instalación legada al actualizarla cuando sus dos recursos y copias pasan los hashes. |
| 7–8 | Decodificación local PCM mediante Media Foundation y captura WASAPI limitada al árbol del proceso seleccionado. La selección externa requiere ruta de ejecutable absoluta y coincidencia exacta de la sesión GSMTC cuando se usan metadatos o controles. |
| 9–13 | Tarjeta opcional en la ventana del juego, con posición, tamaño, opacidad, duración, portada y progreso. Volumen por ganancia espacial independiente. WinRT, lectura local y captura viven en auxiliares. La tarjeta evita cargar portadas cuando está apagada. Los avisos de estación, pista y multimedia se configuran por separado y se evita el aviso de pista cuando la tarjeta está activa. En VISE, los avisos nativos se registran en el log del loader. |
| 14–17 | Actualización nativa acotada y condicionada a las firmas verificadas. Se conserva el mezclador espacial y se reabre la salida local si XAudio2 la invalida. El INI conserva valores existentes y usa los ajustes legados como respaldo. |
| 18–19 | Excluidos el editor, GameSound, Linux/Proton, cambios gráficos, captura general y estaciones adicionales. Pruebas descritas abajo. |

Yannam-Builds (autor Git DeccanHYD) aportó el adaptador de PR 3 (9ee19eb), el reproductor local y su puente (2e1b3a3) y el modelo de propietarios. Se redujo el adaptador a la ABI que consume el núcleo y se tomó la estructura del reproductor y el concepto de tarjeta. La tarjeta de esta rama pinta con Windows Forms en el auxiliar. Se descartaron la superposición GDI+ y la marca ViceWave del fork, la captura genérica y los cambios en el volumen de otras aplicaciones. Yuykkk (863adb9404a419c78c5242b40d9d8a31de3ea66a) aportó la configuración optativa de avisos. Alex Guale Muñoz creó Spotify Radio. ViceHook, letilav0/VISE, LarpCity y skuza-oss/VODKA aportan el ecosistema de carga y las referencias técnicas. El SDK VISE MIT se fijó en 5c929eb13f1a5c3e1f6fb5b7ed00930ab701686e. El ZIP incluye sus avisos, GPL-3.0 y las licencias del runtime privado. El código de Node.js 26.14.0 se obtiene en https://nodejs.org/dist/v26.14.0/node-v26.14.0.tar.xz.

## Matriz de evidencia

| Componente | Automatizado | Pendiente en juego |
| --- | --- | --- |
| ViceHook y LARP / Pre-release | Compilación y detección simulada. La deduplicación del mismo proceso se ejercitó con el objeto de exclusión real. | Registro de una sola estación y comportamiento con los dos loaders. |
| VISE 1.1 | Se cotejaron los doce nombres y hashes con el perfil 1.0.2.1 y un host simulado ejercitó rechazo de ABI, registro, inicio repetido y cierre. | Natives, fibras, gestión de dispositivos, reproducción y superposición con el loader real. VISE debe estar ya instalado. |
| VODKA v0.5.1 y posteriores | Se consultó v0.5.1 (f57e5a4) y su contrato de carga; el instalador admite su nombre y originales PE. | Carga con ViceHook o VISE y ejecutable del juego coincidente. El loader nativo de VODKA por sí solo no proporciona el ABI del mod. |
| Instalación | Autocontrol del EXE, fixtures de dos runners, actualización desde binarios compilados de la etiqueta, conservación del INI, interrupciones de preparación, parche y restauración, rechazo de un cambio ajeno y restauración verificada de recursos sintéticos. | Los archivos reales requeridos no estaban disponibles en el espacio de trabajo aislado. `installer/Verify.ps1` acepta su carpeta para ensayar con copias. |
| Música local | WAV, MP3, FLAC, M4A, AAC y WMA decodificados en Windows. También pasó WAV mono a 48 kHz. WAV con subcarpetas y archivo dañado. MP3 con título, artista y portada. DSP probado para direccionalidad, atenuación, límite de picos y transición. | Continuidad audible dentro/fuera del vehículo, interacción con mando, cambio real de dispositivos, sesión prolongada. |
| Spotify | Pruebas del puente, filtro de sesión y DSP fuera del juego. La ruta captura por proceso. | Validación de captura, controles, restauración de ruta y portada/progreso con Spotify de escritorio. |
| Apple Music, TIDAL, Deezer, VLC | Ruta experimental por binario y sesión explícitos. No se atribuye éxito por aplicación. | Verificar por separado sesión, controles y audio efectivo por versión. Los paquetes Store pueden exigir una ruta de proceso distinta o no exponer una sesión utilizable. |
| YouTube Music y navegadores | Se revisó el límite del árbol de procesos. | La captura de una pestaña concreta queda excluida. No se habilita captura de navegadores ni se eluden protecciones de contenido. |
| Tarjeta | Compilación del auxiliar y comprobaciones de configuración y puente. | Exclusivo vs. ventana sin bordes, proporciones de pantalla, interacción con HUD y fiabilidad de la portada de cada fuente. |

## Metadatos nativos

El código anterior esperaba dos observaciones consecutivas de selección y retiraba una secuencia incluso antes de comprobar si el widget mostraba el texto. Ahora se encola una secuencia estable al activar la radio y se confirma al leer título y artista correctos. Se usan las mismas firmas y la misma pasada de interfaz. Cuando falla la observación o la escritura, los reintentos se limitan a seis con un intervalo de 250 ms. No se programan escrituras por cuadro ni se retienen punteros a widgets. La prueba automatizada abarca la secuencia; falta demostrar que el juego ejecuta la pasada necesaria mientras el selector permanece abierto. Las notificaciones de texto originales siguen disponibles como ruta de respaldo.

## Rendimiento

`tools/compare-self-tests.ps1` alterna ambos binarios tras un calentamiento. Es una comparación fuera del juego de arranque y autocontroles, no de FPS. Mide latencia total y tiempo de CPU del proceso; cuando Windows no devuelve un conjunto de trabajo positivo lo deja en blanco. Faltan CPU sostenida, RAM, VRAM y tiempos de cuadro en Ryzen 5 3600, RTX 3060 Ti y 16 GB. No se eligieron nuevos buffers de audio para compensar carga. La decodificación espera espacio en el buffer en vez de despertarse mediante polling si está lleno.

Medianas de nueve ejecuciones por binario en el Ryzen 5 3600 de este equipo:

| Autocontrol | Tiempo total v1.1.3 / rc.1 | CPU v1.1.3 / rc.1 | RAM máxima observada v1.1.3 / rc.1 |
| --- | --- | --- | --- |
| DSP | 19,14 / 23,57 ms | 15,62 / 15,62 ms | Sin muestra / 11,12 MiB |
| Puente de metadatos | 37,69 / 52,67 ms | 46,88 / 62,50 ms | 13,16 / 17,18 MiB |

La comparación incluye el arranque del auxiliar. La prueba de la candidata incluye además la lectura de los valores predeterminados de la tarjeta. Los resultados no miden juego, capturas en vivo, impacto del overlay o utilización de GPU.

## Una sesión manual

En una copia completa aislada, primero prueba instalación, actualización y desinstalación con dos runners sobre la misma carpeta. Arranca LARP, VISE y VODKA con el loader elegido, incluyendo una configuración de dos loaders, y verifica estación, procesos y recuperación al salir. Reproduce Spotify y un archivo local, cambia de pista con el selector abierto, y comprueba los avisos, mando, volumen y tarjeta. En ventana sin bordes, prueba también resoluciones diferentes. Sal del vehículo, retuna, entra al mapa, cambia el dispositivo de audio y cierra el reproductor. Repite una ruta breve con v1.1.3 y la candidata usando las mismas opciones. Registra tiempos de cuadro, CPU, RAM, VRAM y logs. Solo marca una aplicación externa compatible si las tres columnas de sesión, control y audio pasan.

## VODKA 0.5.2 · instalación y validación aisladas

### Qué se verificó

La publicación oficial de VODKA 0.5.2 identifica el build `9ce1d887eb00-20261210201421`. Se descargó su ZIP, se verificó el SHA-256 oficial y se inspeccionaron los ejecutables sin arrancarlos. El `vodka.exe` contiene una importación de `xinput1_4.dll` y carece de `OriginalFilename`. Spotify Radio reconoce ese binario renombrado por tamaño y SHA-256. Se probó la detección de la copia oficial y la renombrada en el instalador, usando marcadores de presencia de ViceHook y VISE. Se rechazó un ejecutable sustituto del mismo tamaño. En otro ensayo, ambos auxiliares abrieron sus mapas y terminaron al recibir la señal de cierre para las dos estructuras de carpeta con un runner simulado bajo PATH limitado a System32. [Publicación de VODKA 0.5.2](https://github.com/skuza-oss/vodka/releases/tag/v0.5.2)

- **ViceHook.** VODKA encuentra los DLL en `mods` junto al runner. Carga primero el host ViceHook cuando está presente y deja sus ASI al host. Spotify Radio instala `zSpotifyRadioTrial.dll` en `mods` junto a `ViceHook.dll`. El plugin importa ese DLL, por lo que el cargador de mods de VODKA por sí solo no es suficiente. [Cargador de mods del tag 0.5.2](https://github.com/skuza-oss/vodka/blob/v0.5.2/apps/larp/src/mods.rs)
- **VISE.** Usa el bundle Windows de VISE con ABI 1.1, en una copia separada del runner. Su proxy `xinput1_4.dll`, `vise_core.dll` y `vise.ini` van junto a `vodka.exe`. Spotify Radio instala `SpotifyRadioVise.asi` en `plugins` junto con ambos auxiliares. La presencia de la importación confirma que existe el punto de entrada esperado. Falta probar el tick, las firmas del título y los natives en juego. [Instalación de VISE en Windows](https://github.com/letilav0/VISE#quick-start)
- **Instalador autónomo.** El EXE de la candidata contiene Node.js privado x64, el motor de instalación, las herramientas de parcheo, el logo, los dos adaptadores, ambos auxiliares, el comprobador de audio y el INI. El autocontrol se ejecutó desde el paquete extraído con `PATH` limitado a System32. Para Spotify Radio se usan componentes de Windows x64, .NET Framework y Media Foundation. No se requiere instalar Node.js, npm, MSVC, Git ni el SDK. El juego, VODKA, sus runtimes y el loader elegido se obtienen por separado.

### Instalación limpia

1. Crea una carpeta nueva y escribible como `C:\Pruebas\SpotifyRadio-VODKA052`. Usa cuatro subcarpetas distintas: `runner-vicehook`, `runner-vise`, `game` y `originales`. Copia tu título completo a `game` con una copia normal, sin enlaces duros o simbólicos. Como mínimo deben quedar allí el ejecutable del título y todos los datos que espera VODKA.
2. Desde la carpeta de prueba ejecuta el siguiente bloque **antes de instalar el mod**. Si algún hash difiere, usa una copia limpia de la revisión admitida. Conserva `originales` fuera de la carpeta que seleccionará el instalador.

   ```powershell
   Set-Location 'C:\Pruebas\SpotifyRadio-VODKA052'
   $stock = [ordered]@{
       'data.rpf' = 'e5af629ef458bb7be55cae3dc890c69613c8028060ac765d54a4ccd73991640c'
       'data\ttdb\ui\ttdb_ui.ttpf' = 'dc983ed7f6b78d1693fa5757f17c03bafb790e851594fdf4d412579b61d867f6'
   }
   foreach ($file in $stock.Keys) {
       $source = Join-Path (Resolve-Path .\game).Path $file
       if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ine $stock[$file]) {
           throw "El recurso no corresponde a la revisión compatible: $file"
       }
       $dest = Join-Path (Resolve-Path .\originales).Path $file
       New-Item -ItemType Directory -Path (Split-Path -Parent $dest) -Force | Out-Null
       Copy-Item -LiteralPath $source -Destination $dest
   }
   ```

3. Descarga `vodka-win64.zip` y `SHA256SUMS.txt` de la publicación enlazada arriba. El SHA-256 oficial del ZIP es `659a120aa4ff25b19b3583ebfadd97192c55f950f0a72569b39c22de8cc32a91`. Verifícalo con `Get-FileHash -Algorithm SHA256 .\vodka-win64.zip` y extrae el ZIP a cada carpeta de runner. `vodka.exe` debe quedar directamente dentro de cada una. Instala localmente en ambas el runtime D3D12 indicado por VODKA. Desde cada carpeta puedes ejecutar `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\get-runtimes.ps1 -Components D3D12 -Destination .`. VODKA también puede requerir el redistribuible de Microsoft Visual C++ x64. Usa los runtimes del runner si ya tienes una copia verificada.
4. Prepara **un loader por carpeta**. En `runner-vicehook` coloca una distribución Windows x64 de ViceHook que corresponda al juego en `mods`, incluida `mods\ViceHook.dll`. En `runner-vise` instala el bundle Windows de VISE como documenta su proyecto, incluido el proxy en la raíz. Si solo tienes uno de los dos loaders, ejecuta únicamente esa mitad de la sesión. Deja la validación del otro pendiente.
5. Comprueba el SHA-256 del ZIP de Spotify Radio con su archivo `.sha256` y extráelo a una carpeta aparte. Ejecuta `SpotifyRadioSetup.exe`. Para cada runner que vayas a probar, pulsa **Examinar** y elige su carpeta, luego elige la misma carpeta aislada `game` y pulsa **Instalar**. Si ves ambos cargadores disponibles en la misma carpeta, selecciona explícitamente el que vas a usar. Con dos runners instalados, el segundo se registra como propietario de los mismos recursos. No hay que copiar los adaptadores manualmente.
6. Para empezar sin Spotify, crea `C:\Pruebas\SpotifyRadio-VODKA052\musica` con dos pistas de prueba. Edita el INI de cada runner dentro de `mods` o `plugins`, según corresponda. Configura `Mode=folder` y `Folder=C:\Pruebas\SpotifyRadio-VODKA052\musica` en `[Source]`. Si quieres comprobar la tarjeta en esta misma sesión, activa `Enabled=1` en `[Card]`. Para Spotify, restaura `Mode=app` con el runner cerrado y usa **Configurar audio** en el instalador. Asigna solo Spotify a la salida silenciosa y pulsa **Confirmar y probar**.

### Una sesión de validación

Abre **una ventana nueva de PowerShell** para cada runner que se pruebe. Cambia `runner-vicehook` por `runner-vise` en la segunda ejecución. Así los datos y la caché se escriben bajo la carpeta de prueba y no hace falta abrir el launcher ni usar su configuración global.

```powershell
$test = 'C:\Pruebas\SpotifyRadio-VODKA052'
$runner = 'runner-vicehook'
Set-Location (Join-Path $test $runner)
$env:LARP_DATA_DIR = Join-Path $test "datos-$runner"
$env:LARP_CACHE_DIR = Join-Path $test "cache-$runner"
Remove-Item Env:\LARP_NO_MODS,Env:\LARP_MODS_DIR -ErrorAction SilentlyContinue
.\vodka.exe config
.\vodka.exe run (Join-Path $test 'game\game_scarlett_master.exe') --execute --console series-s
```

- Confirma en la salida de `config` que datos y caché apuntan a las rutas de prueba. En ViceHook, revisa el terminal y `mods\ViceHook.log`. En VISE, revisa `vise.log` junto al runner. Si el loader no carga el plugin, si aparece un fallo de firmas o si VISE no reconoce el perfil de juego, registra el error y cierra ese runner.
- Espera a que cargue la partida. Confirma una sola estación y, después de que se registre, un proceso `SpotifySpatialAudio.exe` y un `SpotifyRadioMetadata.exe` para ese runner. Consulta `SpotifySpatialAudio.log` y `SpotifyRadioDesktop.log` en la carpeta del mod. Puedes revisar los procesos con `Get-Process SpotifySpatialAudio,SpotifyRadioMetadata -ErrorAction SilentlyContinue | Select-Object Id,Path`.
- Selecciona Spotify Radio, deja abierto el selector y cambia de pista con Ctrl+Alt+L. Registra por separado si cambia la pista, si se actualizan el título y el artista nativos y si responde la tarjeta. Prueba pausa, anterior y volumen, entra y sal del vehículo y aléjate. Si quieres comprobar captura con Spotify, haz un segundo arranque del mismo runner con `Mode=app`. Conserva la configuración audiovisual durante la prueba.
- Cierra el runner y confirma que desaparecen ambos auxiliares antes de iniciar el siguiente. Para terminar, desinstala primero un runner y comprueba que el otro conserva el parche. Desinstala el último y verifica los dos SHA-256 originales. Esta sesión cubre ambos métodos por separado. La coexistencia real de los dos loaders dentro de un proceso queda como caso independiente si decides probarla con otra copia.

### Restauración si falla

1. Cierra VODKA, su launcher y los auxiliares. Abre el mismo instalador y selecciona el runner aislado. Si aparece **Recuperar**, ejecútalo primero. Después pulsa **Desinstalar** en cada runner registrado sobre esa carpeta. El último restaura los originales tras verificar sus respaldos. El INI personalizado se puede conservar.
2. Ejecuta el bucle siguiente con `$stock` del bloque anterior, desde la carpeta de prueba. Una diferencia significa que esa copia no quedó restaurada.

   ```powershell
   foreach ($file in $stock.Keys) {
       $restored = Join-Path (Resolve-Path .\game).Path $file
       if ((Get-FileHash -LiteralPath $restored -Algorithm SHA256).Hash -ine $stock[$file]) {
           throw "La copia no coincide con el original: $file"
       }
   }
   ```

3. Si el instalador detecta un cambio externo, faltan respaldos o la recuperación se detiene, conserva los JSON, los archivos de diagnóstico y los respaldos. No fuerces la desinstalación. La salida segura es dejar esa copia fuera de uso, preparar una carpeta de juego nueva e intacta a partir de tu copia legal y volver a verificar los dos hashes. Si solo necesitas recuperar esos dos archivos, copia los respaldos verificados de `originales` a otra carpeta y conserva su jerarquía. Evita pegar los recursos originales sobre una instalación que siga registrada o compartida. Si Spotify quedó en la salida de prueba, devuelve esa aplicación a su salida habitual desde el mezclador de Windows.
