# Efectos hápticos propios

El juego original vibra en muy pocas acciones. Estos efectos los añadimos nosotros: un evento del juego llama a la API y
el efecto suena en los actuadores del DualSense, encima de la vibración original.

```
evento del juego (hilo del juego) ──► ds_effect_play / ds_effect_hold ──► cola sin bloqueos
                                                                             │
hilo de audio ── hd_haptics_render: señal del juego + ds_effects_mix ──► limitador ──► canales 3 y 4
```

## API

`runtime/dualsense/ds_effects.h`:

- `ds_effect_play(efecto, intensidad, lado)`: un golpe suelto.
- `ds_effect_hold(efecto, intensidad, lado, tono)`: un efecto que dura. Se llama en cada fotograma; se apaga solo a los
  100 ms de la última llamada. `tono` multiplica la frecuencia (0,5 a 2).
- Lado: `-1` izquierda, `0` los dos, `1` derecha.
- Se pueden llamar desde cualquier hilo del juego: no bloquean ni reservan memoria.

No suenan en Classic, sin foco, en los menús del juego, con «Controller rumble» apagado ni con `haptics_effects = 0`. Al
dejar de cumplirse, lo que esté sonando se apaga en 5 ms.

## La tabla

`runtime/dualsense/ds_effects_table.h`, una línea por efecto: tipo (`HIT`, o `STEP` para lo que se repite todo el rato),
frecuencia inicial y final, ruido, amplitud, ataque, cuerpo, caída y separación mínima entre repeticiones. Los actuadores
responden más entre 40 y 120 Hz.

## Movimiento de Link

`runtime/dualsense/effects_movement.c` decide qué suena con cada contacto de Link (`haptic_contacts.h`):

| Evento | Efecto | Intensidad | Lado |
|---|---|---|---|
| Paso | `STEP_…` según el suelo: tierra, hierba, arena o nieve, piedra, madera, metal, agua | sube con la velocidad: ~0,36 andando, ~0,8 corriendo | el del pie |
| Aterrizar | `LAND`, más la textura del suelo | según la fuerza de la caída | los dos |
| Trepar | `CLIMB` | según el agarre | el de la mano o el pie |
| Escalera | `STEP_…` | 0,7 | el de la mano o el pie |
| Cascos del caballo que monta Link | `HOOF_SOFT`, `HOOF_HARD` o `HOOF_WOOD` según el suelo; `STEP_WATER` en agua | sube con la velocidad | algo hacia el del casco |
| Abrir la paravela | `GLIDE_OPEN` | 1 | los dos |
| Planear | `GLIDE_WIND`, mientras dura | sube con la velocidad, y el tono también | los dos |
| Nadar | `SWIM_STROKE`, uno por brazada | sube con el stick, y el ritmo también | los dos |
| Impulso nadando | `SWIM_DASH` | 1 | los dos |
| Caer al agua | `WATER_SPLASH` | 1; entrar andando no suena | los dos |
| Surf con escudo | `SLIDE_SOFT`, `SLIDE_GRASS` o `SLIDE_HARD` según el suelo, mientras lo toca; `LAND` al volver a él | sube con la velocidad, y el tono también | los dos |
| Moto: motor | `CYCLE_ENGINE`, mientras Link va en ella | sube con el gas y la velocidad, y el tono también | los dos |
| Moto: suelo | `SLIDE_…` según el suelo; `LAND` tras más de 0,3 s en el aire | sube con la velocidad | los dos |

Son de tipo `STEP`, así que `haptics_steps` también los baja: los pasos, trepar, los cascos (`HOOF_…`), el viento de la
paravela (`GLIDE_WIND`), la brazada, el roce del suelo (`SLIDE_…`) y el motor.

Los pasos de los demás caballos llegan igual: solo suenan los del que se está montando (`rt_horse_ride` dice cuál es).

`SAVAGEWIND_LOG_CONTACTS=1` apunta todos los contactos, también los de los demás personajes.

## Arco de Link

`runtime/dualsense/effects_bow.c`, con dos enganches en el arco de Link (nunca el de un enemigo):

| Evento | Efecto | Intensidad y tono |
|---|---|---|
| Tensar | `BOW_DRAW` (dura mientras tensa) | suben con la tensión real de la cuerda; tensado del todo queda un temblor suave |
| Soltar | `BOW_SHOOT` | fija |

Los dos suenan más en el lado derecho, la mano de la cuerda.

## Explosiones

`runtime/dualsense/effects_explosion.c`: bombas remotas, barriles y flechas bomba, sea quien sea el que las lance.
`EXPLOSION` suena entera a 4 m o menos de Link, baja con la distancia hasta un mínimo de 0,15 y desaparece a los 50 m.

## Ajustes (solo en `savagewind.ini`)

| Clave | Por defecto | Qué es |
|---|---|---|
| `haptics_effects` | `1` | `0`: solo la vibración del juego original |
| `haptics_steps` | `100` | 0–100: nivel de los efectos `STEP` (pasos, cascos), aparte del resto |

`rumble_strength`, `haptics_strength` y `haptics_side_gain` también los afectan. `haptics_low_gain`, `haptics_high_gain`,
`haptics_low_freq_scale` y `haptics_curve` no: son para la señal del juego.

## Depurar

`SAVAGEWIND_HAPTICS_EVENTS=1` apunta en el log cada llamada, también las que no suenan y por qué:

```
[haptics] play HIT_SWORD intensity 1.00 side 0.30 pitch 1.00
[haptics] play HIT_SWORD intensity 1.00 side 0.30 pitch 1.00: off
```

Así se comprueba un evento sin tener el mando conectado.

## Tests

`make test-ds-effects` (tabla, envolvente, lados, tono, separación, pausa, mezcla, limitador e hilos) y
`make test-vibration` (que solo suenen con los hápticos activos).
