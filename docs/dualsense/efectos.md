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

## Lado de los golpes

`runtime/dualsense/hit_side.c`: el daño, los bloqueos con escudo y las explosiones suenan más en el lado por el que
llegan. El lado es el de la cámara, no el de Link: lo que se ve a la izquierda se nota a la izquierda. De frente, por la
espalda o encima, en los dos; de costado, al 0,8, para que la otra mano también lo note.

Quién golpea sale del objeto de daño de Link, solo leyendo y comprobando cada dato. Si no se sabe, el daño va a los dos
lados y el escudo a la izquierda, su brazo. La descarga, el hielo y la caída no tienen lado.

## Arco de Link

`runtime/dualsense/effects_bow.c`, con dos enganches en el arco de Link (nunca el de un enemigo):

| Evento | Efecto | Intensidad y tono |
|---|---|---|
| Tensar | `BOW_DRAW` (dura mientras tensa) | suben con la tensión real de la cuerda; tensado del todo queda un temblor suave |
| Soltar | `BOW_SHOOT` | fija |

Los dos suenan más en el lado derecho, la mano de la cuerda.

## Caída libre

`runtime/dualsense/effects_fall.c`, con un enganche de solo lectura: mientras cae a más de 12 m/s suena `FALL_WIND`, un
viento que sube de fuerza y de tono con la velocidad. Al abrir la paravela acaba la acción de caer y suena solo el suyo.
`haptics_steps` baja también `FALL_WIND`.

## Carga del giratorio y Magnesis

`runtime/dualsense/effects_charge.c`, con tres enganches de solo lectura:

| Mientras | Efecto | Intensidad y tono |
|---|---|---|
| Carga el ataque giratorio a pie, con arma de una mano o lanza | `SPIN_CHARGE` | suben con el nivel de carga del juego; cargado del todo queda más suave |
| Gira con un arma a dos manos | `SPIN_CHARGE` | suben con la velocidad del giro |
| Magnesis sostiene algo | `MAGNESIS` | un zumbido grave y flojo que late cada 1,4 s, en los dos lados |

La carga a caballo va por otro código del juego y no suena.

## Láser de Guardián

`runtime/dualsense/effects_guardian.c`, con dos enganches en la mira que comparten los Guardianes (no los pequeños):

- `BEAM_AIM`: pulsos mientras apunta a Link, por el lado desde el que apunta. Se aceleran de 0,45 a 0,13 s y ganan
  fuerza según se fija la mira y se acerca el disparo, unos 5 s después de empezar.
- `BEAM_FIRE`: el disparo. El impacto suena aparte, como daño o como explosión.

## Poderes de los Elegidos

`runtime/dualsense/effects_champions.c`:

- Revali: `GALE_CHARGE` al cargar y `GALE_JUMP` al salir, por las acciones de Link.
- Urbosa: `FURY`, la descarga, con un enganche. La carga es el zumbido del ataque giratorio.
- Mipha: `GRACE` al revivir, un pulso que crece despacio, con un enganche. Un hada no lo hace sonar.
- La Protección de Daruk va con la parada perfecta (`effects_moves.c`).

## Cofres y objetos

`runtime/dualsense/effects_items.c`, muy suave:

- `CHEST_OPEN`: un cofre que se abre a menos de 6 m de Link, con un enganche.
- `PICKUP`: cada objeto que entra en la bolsa, venga de donde venga (recogido, de un cofre, comprado o regalado). Varios
  a la vez son un solo toque.

## Explosiones

`runtime/dualsense/effects_explosion.c`: bombas remotas, barriles y flechas bomba, sea quien sea el que las lance.
`EXPLOSION` suena entera a 4 m o menos de Link, baja con la distancia hasta un mínimo de 0,15 y desaparece a los 50 m.

## Vida baja y resistencia

`runtime/dualsense/effects_heartbeat.c`: `HEARTBEAT`, un latido suave de dos golpes.

- Con el último corazón (4 cuartos o menos): cada 1,8 s, y hasta cada 1,3 s con el último cuarto.
- Con la resistencia por debajo de 200 (una rueda son 1000): más flojo, cada 0,9 s, hasta que vuelve a pasar de 350.
- A los 12 s baja al 0,6 y se espacia. Si la vida cambia, empieza de nuevo.
- Calla en menús, pausa y escenas, y al recuperarse.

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
[haptics] 1234.567 play HIT_SWORD intensity 1.00 side 0.30 pitch 1.00
[haptics] 1234.567 play HIT_SWORD intensity 1.00 side 0.30 pitch 1.00: off
```

Para ver cómo ha quedado una sesión entera, con ese log y, si se quiere, la captura de `SAVAGEWIND_VIB_CAPTURE`:

```
make effects-report && build/effects_report log.txt [vib.csv]
```

Pasa los efectos por el mezclador de verdad y dice cuánto tiempo vibra el mando, cuánto ocupa cada efecto, qué llega al
limitador, cuánto destaca cada golpe fuerte y qué suena junto o repetido. Con `-f` y `-t`, solo entre esos segundos.

Así se comprueba un evento sin tener el mando conectado.

## Tests

`make test-ds-effects` (tabla, envolvente, lados, tono, separación, pausa, mezcla, limitador e hilos) y
`make test-vibration` (que solo suenen con los hápticos activos).
