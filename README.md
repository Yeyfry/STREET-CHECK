# STREET CHECK

**THE HEADQUARTERS** · Plugin para comprobar cómo se traduce tu mezcla fuera del estudio. **VST3, AU y AAX** para Windows y macOS.

- **Modo A (rosa):** escuchas la mezcla en un auto, un teléfono, una TV, una bocina Bluetooth barata, un portátil o un club, con ruido ambiente real encima.
- **Modo B (oscuro):** balance tonal, LUFS, fase, Mid/Side y una EQ correctiva de 5 bandas.

![Modo A](docs/img/modo-a.jpg)
![Modo B](docs/img/modo-b.jpg)

## Descargar

1. Entra en la pestaña **Actions** y abre la ejecución más reciente de **Build STREET CHECK** con la marca verde.
2. En **Artifacts**:
   - **Windows:** `STREET-CHECK-Instalador-Windows.exe` (VST3 y AAX).
   - **macOS:** `STREET-CHECK-Instalador-macOS.pkg` (VST3, AU y AAX; Apple Silicon e Intel).

Los instaladores no llevan firma digital de pago:

- **Windows** puede avisar: **Más información › Ejecutar de todas formas**.
- **macOS** puede bloquear el `.pkg`: ábrelo una vez, cierra el aviso y ve a **Ajustes del Sistema › Privacidad y seguridad › Abrir de todos modos**.

Los artefactos caducan a los 90 días. Para recompilar: **Actions › Build STREET CHECK › Run workflow**. Si macOS se queda en cola, elige otro equipo en esa misma ventana.

### Pro Tools (AAX)

El AAX se compila y va dentro de los dos instaladores, desmarcado. El Pro Tools normal **solo abre plugins AAX firmados con PACE**, y esa firma la concede Avid al dueño del plugin. Hasta tenerla, este AAX solo abre en **Pro Tools Developer**. Pasos: crear cuenta en [developer.avid.com](https://developer.avid.com/aax/), pedir acceso a Pro Tools Developer y solicitar las herramientas de firma.

## Probarlo en el navegador

Descarga `preview/index.html` y ábrelo: es un solo archivo, sin instalar nada. Trae un loop y también puedes cargar tu mezcla. Usa las mismas respuestas de los equipos que el plugin.

## Antes de exportar

El aviso de la cabecera está siempre a la vista, en los dos modos:

| Aviso | Significa |
|---|---|
| **Rojo**, SIMULATION ON - DO NOT EXPORT | La emulación o el ruido están coloreando el sonido. Un clic los quita. |
| **Ámbar** | No hay simulación, pero MONO, el ancho o el Drive cambian lo que sale. |
| **Verde**, CLEAN OUTPUT | Salida limpia. Si usas la EQ del modo B, forma parte de la salida. |
| **Gris** | Plugin en bypass. |

El escudo es el **Export Guard** (encendido de fábrica): cuando el DAW avisa de que está exportando *offline*, el plugin quita solo la emulación y el ruido. Un bounce **en tiempo real** no se puede distinguir de la reproducción normal, y no todos los DAW avisan: mira siempre el color.

## Controles

| Control | Qué hace |
|---|---|
| A / B | Cambia de vista al instante; el audio funde en 30 ms. |
| BYPASS SIM | Quita solo la emulación y el ruido. |
| BYPASS | Quita el plugin entero. |
| Drive / Input | ±18 dB. Con AUTO-GAIN oyes cómo distorsiona el equipo, no más volumen. |
| Ambient Noise | 0–100 %. **Traffic**, **Room** o **Chat**, con **MUTE NOISE**. Cambia de color según el equipo. Solo suena en el modo A. |
| Stereo Width / MONO | De mono a doble de ancho. 100 % no toca nada. |
| AUTO-GAIN | Encendido: todos los equipos suenan igual de fuerte. Apagado: cada uno con su nivel real. |
| Wet / Dry | Mezcla con la entrada original. |
| MATCH TO TARGET | Ajusta las 5 bandas hacia el objetivo (Urban, Pop o Acoustic), 6 dB como máximo. Necesita unos segundos de música. |

En la EQ: arrastra un nodo para frecuencia y ganancia, rueda para la Q, doble clic para 0 dB. La EQ también suena en el modo A, así oyes la corrección en cada equipo. En las perillas: Shift = fino, doble clic = valor inicial, clic en el valor para escribirlo.

**IR propias:** arrastra un `.wav` a la ventana o haz clic en `IR: FACTORY`. Se carga en el equipo activo. La sesión guarda la ruta del archivo, no el audio.

## Cómo están hechas las emulaciones

Cada equipo es una convolución estéreo real de cuatro caminos (cada altavoz hacia cada oído). La respuesta incluye altavoz, resonancias, cruce entre canales, reflexiones y caída del lugar. Antes va una etapa no lineal: el cono se queda sin recorrido en graves y el amplificador pequeño comprime.

Son **modelos** calibrados con el comportamiento típico de cada tipo de equipo, no mediciones de una marca concreta. Si tienes la IR de un equipo real, cárgala. El veredicto GOOD / ALMOST / BAD es una guía basada en el balance, el estéreo y el equipo elegido; tu oído decide.

## Código

```
Source/dsp/Devices.*       perfiles de los equipos y síntesis de las IR
Source/dsp/AmbientNoise.h  generadores de tráfico, sala y conversación
Source/dsp/Engine.*        motor: EQ, ancho, simulación, fundidos y bypass
Source/dsp/Analyzer.*      LUFS, espectro, fase y Mid/Side en un hilo aparte
Source/dsp/Tone.*          curvas objetivo, match y veredicto
Source/PluginProcessor.*   parámetros, estado, undo/redo y presets
Source/gui/                dibujo: solo lee resultados atómicos
Tests/Tests.cpp            pruebas de audio, clics, exportación, LUFS y memoria
installer/                 instaladores de Windows (Inno Setup) y macOS (pkgbuild)
```

```
in ─► Drive ─► EQ ─► Width/Mono ─► [ equipo + ruido ] ─► Auto-Gain ─► Wet/Dry ─► Bypass ─► out
                                └─► FIFO sin bloqueos ─► hilo de análisis ─► atómicos ─► interfaz
```

El hilo de audio no reserva memoria ni espera a nadie. La simulación no se calcula en el modo B ni en bypass, y el análisis se detiene al cerrar la ventana. Latencia: 0 muestras.

GitHub Actions descarga **JUCE 8.0.12** al compilar. JUCE 8 se usa bajo AGPLv3 o licencia JUCE: revisa [sus condiciones](https://juce.com/legal/juce-8-licence/) antes de vender el plugin. Tipografía derivada de Roboto (SIL OFL). Pro Tools y AAX son marcas de Avid; no hay afiliación con ellos.
