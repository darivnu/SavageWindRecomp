# Motor de hápticos: HD rumble → audio de 4 canales

Núcleo de la feature #5. Convierte los `VibrationValue` que el juego manda por Joy-Con en audio para los actuadores
de bobina del DualSense por USB. Es un módulo C sin SDL ni E/S: `runtime/dualsense/hd_haptics.{h,c}`. La #7 lo conecta al
runtime: ver [Integración en el runtime](#integración-en-el-runtime-7).

## Qué entra y qué sale

```
juego ──HID 201/206──► VibrationValue por lado
                       {amp baja, Hz baja, amp alta, Hz alta}
                              │ hd_haptics_set (hilo del juego)
                              ▼
                       objetivo por lado (seqlock)
                              │ hd_haptics_render (hilo de audio)
                              ▼
          2 osciladores por lado → ganancias → limitador suave
                              ▼
          audio entrelazado: canal 3 = izquierdo, canal 4 = derecho, 1 y 2 = 0
```

Por cada lado (0 = Joy-Con izquierdo, 1 = derecho) hay dos osciladores senoidales, uno por banda. La muestra de un
lado es:

```
s = limit( gain · (a_baja · g_baja · curva(f_baja) · sin(φ_baja) + a_alta · g_alta · curva(f_alta) · sin(φ_alta)) )
```

(la ganancia global va antes del limitador; ver `render_side`).

## API

```c
#include "dualsense/hd_haptics.h"

HdHaptics h;
HdHapticsParams p;
hd_haptics_default_params(&p);          // 48 kHz, rampa 4 ms, gain 0.5, bandas 1/1, curva plana, límite 1.0
hd_haptics_init(&h, &p);                // o NULL para los valores por defecto

// hilo del juego (o cualquiera), muchas veces por fotograma
hd_haptics_set(&h, HD_HAPTICS_LEFT, &value, now_s);

// bucle de eventos: silencia un lado sin noticias en 100 ms
hd_haptics_expire(&h, now_s, 0.1);       // o, desde el hilo de audio, hd_haptics_try_expire (no espera nunca)

// menú: fuerza de la vibración, en caliente
hd_haptics_set_gain(&h, 0.5f * strength / 100);

// hilo de audio
hd_haptics_render(&h, out, frames, 4, HD_HAPTICS_MAP_DUALSENSE);   // {2, 3}: canales 3 y 4
```

- `HdHapticsMap {left, right}`: canal (desde 0) de cada actuador. El orden real lo mide la #4; por eso es un
  parámetro y no una constante. `-1` o un canal que el búfer no tiene deja ese lado fuera.
- `HdHapticsParams`: `sample_rate`, `ramp_ms`, `gain`, `low_gain`, `high_gain`, `low_freq_scale`, `side_gain[2]` (por actuador), la curva (`curve_points`,
  `curve_hz[]`, `curve_gain[]`, hasta 16 puntos, interpolada en log2 de la frecuencia y plana fuera de los extremos) y
  `limit`. `hd_haptics_configure` los sanea: un valor no finito o negativo vuelve al de defecto, y una curva
  desordenada o con valores raros pasa a ser plana.
- Saneado de `VibrationValue`: amplitud NaN o negativa → 0, mayor que 1 → 1; frecuencia fuera de la banda del Joy-Con
  (baja 40.875–626.25 Hz, alta 81.75–1252.5 Hz) → recortada al extremo; frecuencia NaN o infinita → reposo (160/320).

## Hilos

- `hd_haptics_set` y `hd_haptics_expire` publican el objetivo de un lado con un **seqlock**: contador impar mientras
  escriben, par al acabar. Los escritores se ordenan entre sí con un `atomic_flag` (son escrituras de 4 floats, nunca
  esperan de verdad).
- `hd_haptics_render` **nunca espera**. Lee el objetivo una vez por milisegundo (cada 48 muestras a 48 kHz): si
  coincide con un escritor a medias, se queda con el objetivo anterior y lo vuelve a leer en el siguiente milisegundo.
  No hay mutex, ni malloc, ni E/S en el hilo de audio.
- `hd_haptics_init` y `hd_haptics_configure` solo con el audio parado. La ganancia y la escala de frecuencia sí se
  cambian en caliente (`hd_haptics_set_gain` y `hd_haptics_set_low_freq_scale`, atómicas).
- El test lanza dos escritores contra `render` y pasa limpio bajo ThreadSanitizer.

## Por qué fase continua y rampas

Un actuador de bobina reproduce la forma de onda tal cual. Cualquier discontinuidad, en el valor o en la pendiente, es
un clic: un golpe seco en la mano y un chasquido audible, ajeno a lo que el juego quería.

- **Fase continua.** Cada oscilador acumula su fase (en ciclos, en `double`) y la sigue avanzando aunque la amplitud
  sea 0. Al cambiar de frecuencia solo cambia el incremento por muestra, no la fase: la onda sigue sin saltos. Si se
  reiniciara la fase con cada valor nuevo (y el juego manda varios por fotograma), la salida saltaría de cualquier
  punto del ciclo a 0 decenas de veces por segundo.
- **Rampas.** Cada objetivo nuevo se alcanza en `ramp_ms` (4 ms por defecto) con una rampa lineal: la amplitud en
  lineal y la frecuencia en log2 (un glissando uniforme en octavas). Al acabar la rampa el valor se fija exactamente al
  objetivo, así que **amplitud 0 da 0.0 exacto** tras la rampa: sin ruido residual ni ceros negativos. Si llega un
  objetivo nuevo a mitad de rampa, la rampa sale de donde está.
- **Limitador suave.** Lineal hasta la mitad del límite y luego una rodilla `tanh` con pendiente continua que nunca pasa
  del límite. Con los valores por defecto (gain 0.5), una sola banda a plena amplitud llega a 0.5 y no se toca; solo
  se comprimen las dos bandas a la vez cerca del máximo.

El test de continuidad lo comprueba: con cambios bruscos de amplitud y frecuencia en mitad del ciclo, el mayor salto
entre muestras queda por debajo de la pendiente propia de la señal (2π·f·pico/48000 + rampa ≈ 0.03). Con las rampas
quitadas, el mismo test ve el clic (> 0.2).

## Latencia esperada

| Tramo | Tiempo |
|---|---|
| Del `set` a que `render` lo lee | ≤ 1 ms (lectura por milisegundo) |
| Rampa hasta el valor pleno | 4 ms (la mitad a los 2 ms) |
| Búfer del dispositivo de audio (SDL) | la #7 pide 256 muestras (5,3 ms); WASAPI en el PC da 480 (10 ms) |
| USB audio y actuador | por medir con el mando (#4 / #8) |

En total, unos 10–20 ms más el dispositivo, por debajo de un fotograma a 30 FPS (33 ms) y del orden de uno a 60 FPS.
La rampa es el único retraso que añade el motor y se puede bajar (`ramp_ms`); por debajo de ~1 ms vuelven los clics.

## Herramienta y ejemplos

`tools/dualsense/hd_haptics_wav.c` lee un CSV `t_ms,lado,low_amp,low_freq,high_amp,high_freq` (admite comentarios con
`#` y una cabecera) y escribe un .wav de 4 canales en float de 32 bits (WAVE_FORMAT_EXTENSIBLE, FL FR BL BR):

```sh
build/hd_haptics_wav [-r 48000] [-m 2,3] [-g 0.5] [-p 4] [-t 250] entrada.csv salida.wav
```

Secuencias de ejemplo, **sintéticas** (hechas a mano, no sacadas del juego), en `tools/dualsense/sequences/`:

| Fichero | Qué es |
|---|---|
| `sharp_hit.csv` | golpe a la derecha con caída rápida; eco débil a la izquierda |
| `rising_buzz.csv` | zumbido de 150 a 1000 Hz en 1.5 s, un valor por fotograma (60 Hz), en los dos lados |
| `deep_rumble.csv` | retumbe de 45–70 Hz que crece, se mueve de izquierda a derecha y se apaga en 2 s |

## Tests

```sh
make test-hd-haptics
```

Compila y ejecuta `tests/test_hd_haptics.c` y luego pasa las tres secuencias a `build/hd_haptics/*.wav`. No necesita el
juego, ni el mando, ni un dispositivo de audio. Comprueba:

- Frecuencia dominante (Goertzel, ±1 Hz) y RMS (±1 %) en todo el rango de cada banda, las dos bandas a la vez y la
  linealidad de la amplitud.
- Separación izquierda/derecha: el otro canal háptico y los del altavoz son 0 exacto; el mapa intercambiado y un búfer
  estéreo funcionan, y un canal que no existe no escribe fuera del búfer.
- Continuidad sin clics (arriba).
- Silencio exacto: en reposo, tras la rampa a 0 y tras `hd_haptics_expire`.
- Valores raros: NaN, ±infinito, negativos, amplitudes mayores que 1, frecuencias fuera de banda, lados inválidos,
  parámetros y curvas mal formados, y ganancia enorme (el limitador no deja pasar de 1).
- Curva por frecuencia, ganancia por banda, `set_gain` y otra frecuencia de muestreo (44.1 kHz).
- Determinismo: dos pasadas idénticas dan los mismos bits, y partir el render en bloques de otro tamaño tampoco cambia
  nada.
- Escritores concurrentes contra `render`: salida finita y acotada.

## Integración en el runtime (#7)

```
juego ──HID 201/206──► vibration_send (runtime/hle/vibration.c, hilo del juego)
                          │  guarda el valor (como antes) y, si los hápticos están en marcha,
                          │  ds_haptics_out_feed → hd_haptics_set del lado (device(): bit 16 del handle)
                          ▼
bucle de eventos ──► vibration_update(pad, foco)
                          │  ds_haptics_out_update(pad): abre / mantiene / cierra el dispositivo
                          │  hápticos activos → motores a 0 (nunca las dos cosas) y refresco de los dos lados
                          │  hápticos no    → SDL_RumbleGamepad como siempre
                          ▼
hilo de audio de SDL ──► fill(): hd_haptics_try_expire + hd_haptics_render → SDL_PutAudioStreamData
```

Código nuevo en `runtime/dualsense/ds_haptics_out.{h,c}`; `hid_set.c` no cambia.

- **Cuándo hay hápticos.** Con «Vibration mode» en «DualSense haptics» (el valor por defecto), el mando en uso es un
  DualSense (tipo PS5 de SDL, o 054C:0CE6 / 0DF2) conectado por cable, y existe un dispositivo de reproducción cuyo
  nombre contiene «DualSense» o «Wireless Controller» (sin mayúsculas) y tiene exactamente 4 canales (en el PC:
  «Altavoces (3- DualSense Wireless Controller)»). Si hay varios, el primero.
- **Salida.** Un `SDL_AudioStream` propio sobre ese dispositivo (48 kHz, float, 4 canales) con callback. Se pide un
  periodo de 256 muestras (`SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES`, solo mientras se abre ese dispositivo; luego se
  restaura). El callback rinde en bloques de 256 lo que pida el dispositivo, sin cola extra. Canales 1 y 2 a 0.
- **No es el audio del juego.** `SAVAGEWIND_NO_AUDIO`, el volumen y «Mute in background» no lo tocan: el subsistema de
  audio de SDL se arranca aquí si hace falta (con su propia referencia, que se suelta al cerrar). Lo que sí manda es el
  foco del mando (`controller_unfocused`), igual que para los motores.
- **Reglas.** Las mismas que los motores: `rumble` apagado, `vibration_permit(false)`, `vibration_clear` (cmd 210 y el
  reset) o sin foco → los dos lados en reposo. La ganancia es `0.5 × rumble_strength/100 × haptics_strength/100`.
- **Concesión (lease).** `vibration_update` refresca los dos lados en cada llamada; el callback de audio caduca un lado
  sin refrescar en 100 ms (`hd_haptics_try_expire`, que no espera nunca: si hay un escritor a medias lo deja para el
  siguiente callback). Si el bucle de eventos se atasca, los actuadores se apagan solos como los motores.
- **Modo del mando.** Mientras hay un `SDL_RumbleGamepad` distinto de cero, el DualSense no reproduce los hápticos por
  audio; tras el 0,0 vuelven solos en unos 60 ms (medido el 25-12-2026 en macOS, por USB, SDL 3.4.22, firmware 0x0630).
  Por eso, si había una vibración encendida al pasar a los hápticos (o si cambia el mando), se manda un 0,0 y, mientras
  están activos, nunca otro valor. No hace falta ningún informe HID aparte.
- **Hot-plug.** Sin dispositivo, se vuelve a buscar cada 2 s; con él abierto, cada segundo se comprueba que sigue en la
  lista y, si no, se cierra (vuelven los motores) y se busca otra vez. Cambiar de mando o desconectarlo cierra el stream
  (`vibration_pad_closed` → `ds_haptics_out_pad_closed`).
- **Fallback.** Cualquier otro caso (Bluetooth, otro mando, sin dispositivo, fallo al abrir, modo «Classic») → la ruta
  de siempre con `SDL_RumbleGamepad`, sin cambios.

### Ajustes

En Options > Controls (los dos menús, el del juego y el F1), dentro de «Controller rumble»:

| Opción | Clave del `savagewind.ini` | Valores |
|---|---|---|
| Vibration mode | `vibration_mode` | `haptics` (por defecto) / `classic` |
| Haptics strength | `haptics_strength` | 0–200, por defecto 100 |
| Haptics frequency | `haptics_low_freq_scale` | 160 Hz (`1`, por defecto) / 120 Hz (`0.75`) |
| Extra haptic effects | `haptics_effects` | sí (por defecto) / no ([efectos.md](efectos.md)) |
| Step strength | `haptics_steps` | 0–100, por defecto 100 ([efectos.md](efectos.md)) |

Todas se aplican al momento, sin reabrir el dispositivo. Las cuatro últimas solo están disponibles con «DualSense
haptics». Si el ini trae otra escala de frecuencia, el menú enseña la más cercana y no la cambia hasta que se elige una.

Solo en el ini, salvo `haptics_low_freq_scale` (se leen al arrancar; para la #8, sin recompilar):

| Clave | Por defecto | Qué es |
|---|---|---|
| `haptics_channel_map` | `2,3` | canal (desde 0) del actuador izquierdo y del derecho; `-1` deja fuera ese lado |
| `haptics_low_gain` | `16` | ganancia de la banda baja: el juego pide como mucho 0,125 y con `1` apenas se nota; no afecta a los motores (Classic). Un ini que ya traiga otro valor lo conserva |
| `haptics_high_gain` | `1` | ganancia de la banda alta |
| `haptics_low_freq_scale` | `1` | frecuencia de salida de la banda baja respecto a la del juego, de 0,25 a 2: con `0.75`, los 160 Hz del juego salen a 120 Hz, donde el actuador responde más; el resultado no sale de la banda (40,875–626,25 Hz) y `haptics_curve` se aplica a la frecuencia que sale |
| `haptics_side_gain` | `1,1` | ganancia por actuador (izquierdo, derecho); la #4 midió el canal 4 unas 2,6 veces más fuerte |
| `haptics_curve` | vacío (plana) | corrección por frecuencia: `hz:ganancia,...` en Hz crecientes, hasta 16 puntos; mal formada → plana |

La descripción de «Vibration mode» dice qué se usa ahora y por qué («Now: classic rumble (the DualSense is on
Bluetooth…)»).

### Logs

```
[haptics] mode: classic rumble (the controller is not a DualSense)
[haptics] opened 'DualSense Wireless Controller': 48000 Hz, 4 channels, 256-frame device buffer, actuators on channels 3 and 4
[haptics] tuning: band gains 16 / 1, low frequency x1, side gains 1 / 1, curve 0 points
[haptics] mode: DualSense haptics on 'DualSense Wireless Controller'
[haptics] closed 'DualSense Wireless Controller' (device removed)
```

Una línea `mode:` por cada cambio de estado o de mando. `SAVAGEWIND_VIBRATION=1` sigue registrando los valores del
juego (`[vibration] handle …`).

`SAVAGEWIND_HAPTICS_TEST=1`: cada vez que se abre el dispositivo, medio segundo después suena un pulso de 60 Hz a plena
escala y 0,3 s en el actuador izquierdo y luego otro en el derecho. No pasa por ninguna ganancia: si no se nota, el
problema está en la salida, no en la señal del juego. En macOS el volumen del dispositivo no atenúa los canales 3 y 4
(medido con el acelerómetro el 25-12-2026: a 0 y a 1 vibra igual).

### Tests de la integración

```sh
make test-vibration                                      # ruta, permisos, fuerza, lease, mapa, hot-plug, fallback
make test-hd-haptics                                     # núcleo (más side_gain y try_expire)
LIBRARY_PATH=/opt/homebrew/lib make test-haptics-settings  # ajustes: valores por defecto, ida y vuelta, valores malos
```

`test-vibration` usa un SDL falso (mandos y dispositivos de audio inventados): no necesita el mando.

## Pendiente (#8)

- Confirmar a mano qué canal es el izquierdo (el mapa por defecto `{2,3}` sale de la #4: orden SDL FL FR BL BR).
- Ajustar con Daniel la curva y las ganancias: el actuador responde fuerte a 40–80 Hz, a la mitad a 80–160 Hz y a ~1/7
  por encima de 160 Hz, así que con la curva plana la banda alta del Joy-Con (reposo 320 Hz) se notará floja.
- La diferencia entre canales (×2,6 medida en el canal 4) puede ser la posición del IMU; `haptics_side_gain` para
  compensarla si se confirma.
