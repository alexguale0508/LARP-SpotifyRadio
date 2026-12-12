# Spotify Radio v2.0.0-rc.1 · Community Edition

Candidata para validación local en Windows x64. Base oficial: etiqueta `v1.1.3-pre-release` (daf83cda070e458b1bbc59a2a01f267da7ab3aec). Los resultados de simulación, las pruebas de los ejecutables y las comprobaciones dentro del juego tienen alcances distintos.

## Instalación

1. Cierra el juego y los auxiliares. Abre `SpotifyRadioSetup.exe` y selecciona el runner y la carpeta del juego. Para validar esta candidata utiliza una copia aislada. El instalador necesita los recursos originales de la revisión admitida. Verifica SHA-256 antes de parchear `data.rpf` y `data/ttdb/ui/ttdb_ui.ttpf`.
2. **Detección automática** permite instalar cuando hay un único cargador apto. Si hay dos, elige **ViceHook** o **VISE** de forma explícita y pulsa **Instalar**. Para migrar una instalación gestionada, elige el otro cargador y pulsa **Cambiar cargador**. El instalador mueve el INI activo íntegro, incluida la carpeta de música local. Si el destino ya tiene un INI diferente, lo guarda como `SpotifyRadio.ini.backup-….bak` en esa misma carpeta y muestra la ruta en los detalles. Para volver a usarlo, cierra el runner, conserva una copia del INI activo y copia el respaldo a `SpotifyRadio.ini` en la carpeta del cargador que usarás. Si aparece **Recuperar**, úsalo para completar o descartar la transacción anterior.
3. Cierra el runner y elige **Spotify** o **Música local** en **Fuente de audio**. El instalador conserva la carpeta de música y la salida de Spotify al alternar. Si aún no hay una carpeta válida, selecciona una cuando el instalador te la pida. Puedes cambiarla con **Carpeta de música…**. Las opciones de reproducción aleatoria y subcarpetas se configuran en `SpotifyRadio.ini`. Para comprobar la salida de Spotify, abre **Configurar audio**, asigna solo Spotify a una salida físicamente silenciosa y usa **Confirmar y probar**. Para un reproductor de escritorio adicional, usa `Mode=external`, el `ExecutablePath` absoluto y el `SessionId` exacto de Windows. En ese modo, asigna manualmente la salida separada de la aplicación.
4. Abre el selector con **Spotify Radio** sintonizada. **J** o **Cuadrado/X** retroceden y **L** o **Círculo/B** avanzan con mandos reconocidos por XInput. Configura `PreviousKey`, `NextKey`, `RadioPreviousPad` y `RadioNextPad` en `[Controls]`. Usa `0` para desactivar una tecla o botón. Con la estación seleccionada, Ctrl+Alt+K pausa o reanuda y Ctrl+Alt+U/M regula el volumen.
5. **Desinstalar** quita los binarios gestionados y conserva el INI personalizado. El instalador restaura ambos originales únicamente al retirar el último runner de un registro de propietarios completo, con los dos respaldos verificados. Si falta el registro compartido, **Actualizar** puede recuperar el registro del runner a partir de los hashes. El instalador conserva los recursos y respaldos cuando la lista de propietarios es incompleta.

El EXE incluye un runtime privado de Node.js y tiene opciones de instalación y desinstalación. Para compilar el código usa `build.cmd` con MSVC x64, .NET Framework y Windows SDK. `installer/Build.ps1` verifica el Node.js requerido y compila el instalador desde el árbol actual. El ZIP contiene el código fuente correspondiente y las licencias. Los recursos originales y los loaders se consiguen por separado.

## Cambios y trazabilidad

### Título y artista en la rueda nativa

La rueda conserva el último par coherente que recibe de Spotify o del decodificador local. Tras el layout del juego comprueba el texto de los widgets actuales y corrige únicamente los campos que difieren. Si la rueda todavía no tiene widgets válidos, vuelve a comprobarlos cuando estén disponibles. La comprobación se limita a la rueda de Spotify Radio y no depende de la tarjeta multimedia.

En la validación de VODKA, el auxiliar recibió las nuevas revisiones de Spotify mientras la rueda conservaba el texto anterior. La candidata comprueba la etiqueta nativa aunque falte el aviso de apertura, recupera los widgets cercanos si cambiaron de posición y conserva la corrección durante las escrituras de texto posteriores al layout. El log del cargador indica qué revisión quedó confirmada en ambos widgets, sin registrar el contenido de las canciones desde la interfaz.

La prueba simulada cubre publicaciones incompletas, más de seis intentos con los widgets ausentes, reconstrucción de la rueda, cambios manuales y automáticos, texto sobrescrito y cambio de fuente. Para validarlo en VODKA, deja la rueda abierta y compara título y artista después de un salto y de un avance automático. Ciérrala, cambia de pista y vuelve a abrirla. Sintoniza otra estación y verifica que mantiene su propio texto. Repite con música local tras elegir la fuente en el instalador con VODKA cerrado.

### Estabilidad del volumen en cabina con VISE

En la sesión de diagnóstico, WASAPI seguía recibiendo audio sin pérdidas de cola mientras las muestras espaciales de VISE acumulaban retrasos de hasta 2,2 s en tramos con reproducción. Una medición en vivo de 16 segundos, con el jugador dentro del coche y las ganancias de cabina constantes, encontró 49 de 374 lecturas por encima de 400 ms y un máximo de 1,16 s. El mezclador descartaba las muestras a los 400 ms, lo que podía bajar la ganancia y recuperarla al llegar la siguiente actualización. El margen se amplía a 2,5 s únicamente para la última muestra de cabina con Spotify Radio sintonizada y reproduciendo. La pausa y los cambios de estación o de receptor que se confirmen siguen aplicándose al recibir la señal. El margen del audio exterior y de ViceHook permanece en 400 ms y el alcance exterior se mantiene en 35 metros.

La prueba de regresión de música local también detectó un caso en que un bloque largo llenaba la cola antes de publicar el título. Los metadatos ya se publican al completar la precarga aunque queden muestras del mismo bloque pendientes de copiar.

### Pausa en VISE

El estado confirmado de pausa o mapa silencia la voz de Spotify Radio en VISE, incluidos los bloques ya enviados a XAudio2. La salida se restablece cuando el juego confirma que volvió a la partida. La señal se aplica tanto a Spotify de escritorio como a música local y no cambia el enrutamiento de Windows. Las pruebas automatizadas comprobaron la suspensión y reanudación de música local con un estado VISE simulado. Queda por probar la salida de Spotify en el juego.

### Respuesta al cambiar de pista

El ejecutable de referencia de Nipeno 0.9.3 comprueba entradas con una espera de 20 ms, detecta el flanco de pulsación y despierta su trabajador al publicar la orden. La comprobación del proceso en primer plano y el estado de radio limitan el contexto. Para el teclado usa Av Pág y Re Pág. El trabajador envía la orden de salto a la sesión multimedia de Windows y Spotify gestiona su cola y el inicio de la pista. Su documentación describe Spotify de escritorio. La compilación de prueba se examinó localmente y sus archivos quedan fuera de este paquete.

El selector de Spotify Radio solicita un intervalo de 12 ms mientras está abierto con la estación sintonizada. En Spotify el auxiliar recibe un evento después de publicar la orden, con el sondeo anterior de respaldo. En música local, las primeras muestras se preparan antes de leer las etiquetas y portada. Durante el avance automático se abre un solo archivo siguiente mientras se vacía el audio del actual. Un salto descarta el PCM antiguo que queda en el decodificador y deja que XAudio2 termine los bloques ya enviados. Se conservan el búfer adaptativo de 30–60 ms, MMCSS y los 35 metros del motor espacial.

| Tramo medido en Windows, sin juego | Mediana anterior | Mediana nueva | P95 anterior | P95 nuevo |
| --- | ---: | ---: | ---: | ---: |
| Publicación de una orden → recepción, con 40 señales | 63,47 ms | 0,014 ms | 110,03 ms | 0,023 ms |
| Orden local → primeras muestras de la pista nueva, con 25 saltos | 12,53 ms | 8,31 ms | 16,29 ms | 11,32 ms |
| Fin de muestras locales → primeras muestras de la siguiente pista, con 25 transiciones | 13,19 ms | 0,99 ms | 14,71 ms | 1,10 ms |

La primera fila mide el aviso de sincronización de Windows y excluye la respuesta de Spotify. Las otras dos usan Media Foundation y dos WAV de prueba. Falta medir de la pulsación física al sonido con el juego y comparar la CPU en ese escenario.

| Secciones originales | Resultado |
| --- | --- |
| 1–4, 20–24 | Rama local por funcionalidad y etiqueta publicada intacta. Núcleo compartido ViceHook/VISE. Adaptador ABI 1.1, registro de tick, comprobaciones individuales de natives y firmas originales del juego. Mutex por proceso antes de lanzar auxiliares o registrar estación. Logo original. |
| 5–6 | Instalador gráfico bilingüe. Reconoce estructuras ViceHook, VISE independiente y VISE dentro del runner. Usa nombres PE originales cuando están presentes. La aptitud del instalador comprueba archivos Windows x64 y, para VISE independiente, el proxy x64 junto al runner. El juego aún debe confirmar la carga del ABI. Diario persistente con recuperación, copias por carpeta, registro de propietarios y SHA-256. Migra a propiedad compartida una instalación legada al actualizarla cuando sus dos recursos y copias pasan los hashes. |
| 7–8 | Decodificación local PCM mediante Media Foundation y captura WASAPI limitada al árbol del proceso seleccionado. Spotify y YTMDesktop usan sesiones GSMTC filtradas; YTMDesktop solo admite la aplicación de escritorio, con título de ventana como fallback. La selección externa requiere ruta de ejecutable absoluta y coincidencia exacta de la sesión GSMTC cuando se usan metadatos o controles. |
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
| YTMDesktop | Integración experimental de sesión, fallback de ventana, controles por sesión y captura por árbol de procesos. | Falta validar por separado metadatos, controles y audio efectivo dentro del juego. No se admite YouTube Music en navegadores. |
| Apple Music, TIDAL, Deezer, VLC | Ruta experimental por binario y sesión explícitos. No se atribuye éxito por aplicación. | Verificar por separado sesión, controles y audio efectivo por versión. Los paquetes Store pueden exigir una ruta de proceso distinta o no exponer una sesión utilizable. |
| Navegadores | Se revisó el límite del árbol de procesos. | La captura de una pestaña concreta queda excluida. No se captura audio del navegador ni se eluden protecciones de contenido. |
| Tarjeta | Compilación del auxiliar y comprobaciones de configuración y puente. | Exclusivo vs. ventana sin bordes, proporciones de pantalla, interacción con HUD y fiabilidad de la portada de cada fuente. |

## Metadatos nativos

El mecanismo de refresco de la rueda fue sustituido por una adaptación de la estrategia de layout de SardineCat en PR #5. El hook de propiedades identifica la estación y sus widgets, pero ya no escribe título ni artista. Un único escritor vuelve a resolver los widgets durante el pase de layout nativo, obtiene el último par coherente del puente GSMTC o del reproductor local y compara primero el texto visible. Solo si difiere, notifica Text, llama al setter nativo y garantiza RawText una vez; si el juego no emite RawText sincrónicamente, la integración lo notifica después del setter. Tras el layout se leen los widgets vivos para registrar si el juego los sobrescribió. La siguiente pasada repara el texto si hace falta; no se conserva un puntero entre layouts ni se escribe cada cuadro.

La ruta se aplica igual a Spotify, música local y YTMDesktop porque los tres publican en el mismo puente de metadatos. Sigue limitada a la estación Spotify Radio. Las pruebas simuladas verifican el orden Text/RawText con y sin notificación sincrónica, pares coherentes, widgets ausentes y reconstruidos, sobrescritura del juego, cambio de fuente y aislamiento de otras estaciones. No demuestran que el juego real ejecute el pase requerido mientras la rueda permanece abierta. Esa comprobación sigue pendiente dentro de VODKA, primero con VISE y después con ViceHook; por ello no se declara resuelto el refresco real.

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
6. Para empezar sin Spotify, crea `C:\Pruebas\SpotifyRadio-VODKA052\musica` con dos pistas de prueba. En **Fuente de audio** elige **Música local** y selecciona esa carpeta para cada runner de prueba. Si quieres comprobar la tarjeta en esta misma sesión, activa `Enabled=1` en `[Card]`. Para Spotify, cierra el runner, elige **Spotify** y usa **Configurar audio**. Asigna solo Spotify a la salida silenciosa y pulsa **Confirmar y probar**.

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
- Sintoniza Spotify Radio, deja abierto el selector y prueba J/L y Cuadrado/Círculo. Mantén pulsado un botón y comprueba que cambia una sola pista. Cierra el selector y comprueba que los botones vuelven a sus acciones habituales. Registra por separado si cambia la pista, si se actualizan el título y el artista nativos y si responde la tarjeta. Prueba pausa y volumen, entra y sal del vehículo y aléjate. Para probar Spotify de escritorio, cierra el runner, cambia **Fuente de audio** a **Spotify** y repite. Comprueba que al volver a **Música local** se conserva la misma carpeta.
- Cierra el runner y confirma que desaparecen ambos auxiliares antes de iniciar el siguiente. Para terminar, desinstala primero un runner y comprueba que el otro conserva el parche. Desinstala el último y verifica los dos SHA-256 originales. Esta sesión cubre ambos métodos por separado. La coexistencia real de los dos loaders dentro de un proceso queda como caso independiente si decides probarla con otra copia.

### Restauración si falla

1. Cierra VODKA, su launcher y los auxiliares. Abre el mismo instalador y selecciona el runner aislado. Si aparece **Recuperar**, ejecútalo primero. Después pulsa **Desinstalar** en cada runner registrado sobre esa carpeta. El último restaura los originales si el registro de propietarios está completo y se verifican ambos respaldos. En una recuperación con propietarios desconocidos, la desinstalación conserva los recursos y los respaldos.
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
