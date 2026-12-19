# Motor de hápticos: HD rumble → audio de 4 canales

Núcleo de la feature #5. Convierte los `VibrationValue` que el juego manda por Joy-Con en audio para los actuadores
de bobina del DualSense por USB. Es un módulo C sin SDL ni E/S: `runtime/dualsense/hd_haptics.{h,c}`. **Aún no está
conectado al runtime**: eso es la #7.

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
hd_haptics_expire(&h, now_s, 0.1);

// menú: fuerza de la vibración, en caliente
hd_haptics_set_gain(&h, 0.5f * strength / 100);

// hilo de audio
hd_haptics_render(&h, out, frames, 4, HD_HAPTICS_MAP_DUALSENSE);   // {2, 3}: canales 3 y 4
```

- `HdHapticsMap {left, right}`: canal (desde 0) de cada actuador. El orden real lo mide la #4; por eso es un
  parámetro y no una constante. `-1` o un canal que el búfer no tiene deja ese lado fuera.
- `HdHapticsParams`: `sample_rate`, `ramp_ms`, `gain`, `low_gain`, `high_gain`, la curva (`curve_points`,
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
- `hd_haptics_init` y `hd_haptics_configure` solo con el audio parado. La ganancia sí se cambia en caliente
  (`hd_haptics_set_gain`, atómica).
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
| Búfer del dispositivo de audio (SDL) | lo que pida la #7; 256–512 muestras = 5–11 ms |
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
| `golpe_seco.csv` | golpe a la derecha con caída rápida; eco débil a la izquierda |
| `zumbido_sube.csv` | zumbido de 150 a 1000 Hz en 1.5 s, un valor por fotograma (60 Hz), en los dos lados |
| `retumbe_grave.csv` | retumbe de 45–70 Hz que crece, se mueve de izquierda a derecha y se apaga en 2 s |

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

## Qué falta para la #7 (integración)

1. Abrir con SDL3 el dispositivo de audio del DualSense a 4 canales (48 kHz) y llamar a `hd_haptics_render` desde su
   callback o stream, con el mapa que mida la #4.
2. En `vibration_send` (`runtime/hle/vibration.c`), además de guardar el valor, llamar a `hd_haptics_set` con el lado
   que ya calcula `device()` (bit 16 del handle) y el reloj del runtime. Respetar `vibration_permit`, `vibration_clear`,
   el reset (`RT_ON_RESET`) y `g_settings.rumble`: en todos esos casos, un `set` a amplitud 0.
3. En `vibration_update`, `hd_haptics_expire(now, 0.1)` como hace hoy la duración de 100 ms de `SDL_RumbleGamepad`, y
   silencio sin foco (respetando `controller_unfocused`).
4. Elegir la ruta: audio háptico si hay un DualSense por USB con su dispositivo de audio, y `SDL_RumbleGamepad` como
   ahora en cualquier otro caso (Bluetooth, otros mandos). No mandar las dos a la vez.
5. Menú: la fuerza (`rumble_strength`) a `hd_haptics_set_gain`; quizá un interruptor «hápticos HD».
6. Ajuste con Daniel (#8): la curva por frecuencia y las ganancias por banda, que hoy son planas. El actuador del
   DualSense no responde igual que el LRA del Joy-Con, sobre todo en los graves (< 80 Hz) y en los agudos de la banda
   alta.
