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

`runtime/dualsense/ds_effects_table.h`, una línea por efecto: tipo (`HIT`, o `STEP` para lo que se repite todo el rato, o `SOFT`, un `STEP` de forma redonda),
frecuencia inicial y final, ruido, amplitud, ataque, cuerpo, caída y separación mínima entre repeticiones. Los actuadores
responden más entre 40 y 120 Hz.

## Cómo se añade un efecto

1. **Buscar el evento.** Primero, lo que ya llega al runtime, que no necesita enganche ni volver a generar:
   - las acciones de Link (`link_actions.h`): `SAVAGEWIND_LINK_ACTIONS=1` apunta cada una al empezar;
   - los contactos (`haptic_contacts.h`): pasos, golpes, aterrizajes, Stasis, árboles… `SAVAGEWIND_LOG_CONTACTS=1`.
2. **Añadir la línea** en `ds_effects_table.h`, en el bloque de su zona. `STEP` si se repite todo el rato, `SOFT` si además son golpes sueltos, como los pasos.
3. **Llamarlo** desde el fichero de su zona (`effects_….c`), con `ds_effect_play` o `ds_effect_hold`. Los ficheros nuevos
   se añaden a `RT_SRC` en el `Makefile`.
4. **Probarlo** en su test (`tests/test_effects_….c`), que hace de juego: qué suena, cuántas veces y cuándo no.
5. **Verlo en marcha** con `SAVAGEWIND_HAPTICS_EVENTS=1`: que salga una vez por evento y nunca sin él.

Si el evento no llega, hace falta un enganche:

- La firma va en `tools/game_sites.py`, solo por patrón y en un grupo opcional: si el código del juego no coincide, el
  enganche se queda fuera y el juego sigue igual.
- El parche va en `tools/patches.py`: comprueba con `assert` la instrucción que sustituye, avisa al runtime y la ejecuta.
  Solo lee; no cambia nada del juego.
- El nombre va también en la lista de `tools/test_game_sites.py`, que lo busca en los ficheros de la 1.9.0.
- Después, `make gen` y `make`. El log de `make gen` no debe decir «left out»: eso y el test son lo que siempre delata un
  enganche que falta.
- Opcional: con el nombre en `runtime/game_sites.h`, `runtime/gamelib.c` puede avisar al arrancar de que no está. Solo
  algunos lo hacen.

Tres trampas ya vistas:

- En los golpes, el actor del contacto es quien **recibe**, no quien pega.
- El nombre de una acción no dice si salió bien: `PlayerGuardJust` es el gesto de parar, también en vacío.
- Un evento puede venir de cualquiera y de lejos: hay que mirar de quién es o a qué distancia.

## Arma de Link

`runtime/dualsense/ds_weapon.c` y `ds_wear.c`. Las armas de los enemigos no suenan:

| Evento | Efecto |
|---|---|
| Golpe al aire | `SWING_SWORD`, `SWING_LSWORD` o `SWING_SPEAR`: una mano, dos manos o lanza |
| Acierto | `HIT_SWORD`, `HIT_LSWORD` o `HIT_SPEAR` |
| Acierto en piedra, metal o madera | además, `HIT_ON_STONE`, `HIT_ON_METAL` o `HIT_ON_WOOD`. En un cuerpo, solo el golpe |
| Se rompe | `WEAPON_BREAK`, en vez del golpe |

El ataque en salto, el de caída y el giratorio a dos manos ya vibran en el juego y no llevan golpe al aire nuestro. Al
golpear una pared de roca no sonó nada; falta comprobar si el juego trata el terreno como un golpe.

## Daño, escudo y parada

Por las acciones de Link (`link_actions.c`), salvo el escudo roto, que sale del desgaste (`ds_wear.c`), y la parada y
Daruk, que tienen su enganche (`effects_moves.c`):

| Evento | Efecto |
|---|---|
| Daño leve, medio o grande | `DAMAGE_LIGHT`, `DAMAGE_MEDIUM` o `DAMAGE_HEAVY` |
| Descarga; congelado; romper el hielo | `SHOCKED`; `FROZEN`; `ICE_BREAK` |
| Golpe en el escudo; guardia rota; escudo roto | `GUARD_HIT`; `GUARD_BREAK`; `SHIELD_BREAK` |
| Caída con daño | `FALL_DAMAGE`, de 0,6 a 1 entre 20 y 50 m |
| Parada perfecta | `PARRY`, un clic seco, solo si para un golpe de verdad |
| Protección de Daruk | `DARUK` |

## Movimiento de Link

`runtime/dualsense/effects_movement.c` decide qué suena con cada contacto de Link (`haptic_contacts.h`):

| Evento | Efecto | Intensidad | Lado |
|---|---|---|---|
| Paso | `STEP_…` según el suelo: tierra, hierba, arena o nieve, piedra, madera, metal, agua | sube con la velocidad: de 0,3 a 0,5 andando, 0,65 corriendo y 0,85 como mucho | los dos, algo más el del pie |
| Aterrizar | `LAND`, más la textura del suelo | según la fuerza de la caída | los dos |
| Trepar | `CLIMB` | según el agarre | los dos, algo más el de la mano o el pie |
| Escalera | `STEP_…` | 0,6 | los dos, algo más el de la mano o el pie |
| Cascos del caballo que monta Link | `HOOF_SOFT`, `HOOF_HARD` o `HOOF_WOOD` según el suelo; `STEP_WATER` en agua | sube con la velocidad | algo hacia el del casco |
| Abrir la paravela | `GLIDE_OPEN` | 1 | los dos |
| Planear | `GLIDE_WIND`, mientras dura | sube con la velocidad, y el tono también | los dos |
| Nadar | `SWIM_STROKE`, uno por brazada | sube con el stick, y el ritmo también | los dos |
| Impulso nadando | `SWIM_DASH` | 1 | los dos |
| Caer al agua | `WATER_SPLASH` | 1; entrar andando no suena | los dos |
| Surf con escudo | `SLIDE_SOFT`, `SLIDE_GRASS` o `SLIDE_HARD` según el suelo, mientras lo toca; `LAND` al volver a él | sube con la velocidad, y el tono también | los dos |
| Moto: motor | `CYCLE_ENGINE`, mientras Link va en ella | sube con el gas y la velocidad, y el tono también | los dos |
| Moto: suelo | `SLIDE_…` según el suelo; `LAND` tras más de 0,3 s en el aire | sube con la velocidad | los dos |

Los pasos, trepar y los cascos son de tipo `SOFT`: entran y salen en curva, sin chasquido, y duran de 70 a 165 ms. Daniel
los probó con golpes de 45 ms en un solo lado y molestaban al andar: se notaban como un punto. Por eso son largos, flojos
y suenan en los dos lados. Para probarlos sin abrir el juego: `make feel-steps` y `build/feel_steps`.

Son de tipo `STEP` o `SOFT`, así que `haptics_steps` también los baja: los pasos, trepar, los cascos (`HOOF_…`), el viento de la
paravela (`GLIDE_WIND`), la brazada, el roce del suelo (`SLIDE_…`) y el motor.

Los pasos de los demás caballos llegan igual: solo suenan los del que se está montando (`rt_horse_ride` dice cuál es).

`SAVAGEWIND_LOG_CONTACTS=1` apunta todos los contactos, también los de los demás personajes.

## Otros movimientos, Stasis y árboles

`runtime/dualsense/effects_moves.c`:

| Evento | Efecto |
|---|---|
| Salto lateral, salto atrás, saltos del caballo | `HOP`. El salto normal no lleva: ya suena al caer |
| Voltereta: moverse agachado y saltar | `ROLL` |
| Deslizarse por una pendiente, resbalar al trepar con lluvia | `SLIDE`, una vez al empezar |
| Subir al caballo; bajarse | `MOUNT`, a 1 y a 0,7 |
| Ráfaga tras una esquiva perfecta | `FLURRY` al empezar, en vez del golpe al aire |
| Stasis: bloquear, cada golpe, liberar | `STASIS_LOCK`, `STASIS_HIT`, `STASIS_END` |
| Cae un árbol | `TREE_SPLIT`: entero hasta 4 m, nada desde unos 22 m, y hacia su lado |

`HOP`, `ROLL` y `SLIDE` son `STEP`. Con un caballo salvaje, `MOUNT` suena cuando se calma, no al caerle encima: mientras
cocea, el juego no lo cuenta como montar.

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
| Tensar | `BOW_CREAK`, tres crujidos leves | al 30, 60 y 85 % de la tensión, cada uno algo más fuerte |
| Tensado del todo, apuntando | nada | — |
| Soltar | `BOW_SHOOT`, un chasquido corto y seco | fija |

Suenan más en el lado derecho, la mano de la cuerda. La cuerda en sí es la resistencia de R2 (`gatillos.md`).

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

## Ajustes

En Opciones > Controles, y se aplican al momento. Las mismas claves valen en `savagewind.ini`, que solo se lee al arrancar:

| Opción | Clave | Por defecto | Qué es |
|---|---|---|---|
| Efectos hápticos adicionales | `haptics_effects` | `1` | `0`: solo la vibración del juego original |
| Intensidad de los pasos | `haptics_steps` | `100` | 0–100: nivel de los efectos `STEP` y `SOFT`, aparte del resto |

El ini se edita con el juego cerrado: al cambiar cualquier opción, el menú lo vuelve a escribir. Los demás ajustes de los
hápticos están en [motor.md](motor.md#ajustes), y el de los gatillos, en [gatillos.md](gatillos.md#ajuste).

`rumble_strength`, `haptics_strength` y `haptics_side_gain` también los afectan. `haptics_low_gain`, `haptics_high_gain`,
`haptics_low_freq_scale` y `haptics_curve` no: son para la señal del juego.

## Depurar

`SAVAGEWIND_HAPTICS_EVENTS=1` apunta en el log cada llamada, también las que no suenan y por qué:

```
[haptics] 1234.567 play HIT_SWORD intensity 1.00 side 0.30 pitch 1.00
[haptics] 1234.567 play HIT_SWORD intensity 1.00 side 0.30 pitch 1.00: off
```

Así se comprueba un evento sin tener el mando conectado. Las demás variables, sueltas o juntas:

| Variable | Qué apunta |
|---|---|
| `SAVAGEWIND_HAPTICS_EVENTS=1` | cada efecto pedido, el desgaste de las armas, los golpes y su lado, y los gatillos |
| `SAVAGEWIND_LINK_ACTIONS=1` | cada acción de Link al empezar |
| `SAVAGEWIND_LOG_CONTACTS=1` | cada contacto, de cualquier personaje |
| `SAVAGEWIND_VIBRATION=1` | la vibración que pide el juego original |
| `SAVAGEWIND_VIB_CAPTURE=<ruta.csv>` | la misma, a un fichero ([captura.md](captura.md)) |
| `SAVAGEWIND_HAPTICS_TEST=1` | nada: da un pulso en cada lado al abrir el mando |

Si algo no se nota:

1. ¿Sale en el log? Si no sale, el evento no llega: mira las acciones y los contactos.
2. ¿Sale con `: off` o `: paused`? Los efectos están apagados, sin foco, en Classic, o el juego está en pausa.
3. ¿Sale y no se nota? Prueba `SAVAGEWIND_HAPTICS_TEST=1`. Si el pulso tampoco se nota, el problema está en la salida; en
   Windows, mira que el volumen del DualSense esté al 100 %.
4. ¿Falta una familia entera? Quizá su enganche no se instaló: busca «left out» en el log de `make gen` y pasa
   `tools/test_game_sites.py`. Algunos avisan además al arrancar, con `[gamelib] … not recognized`, pero no todos.

Para ver cómo ha quedado una sesión entera, con ese log y, si se quiere, la captura de `SAVAGEWIND_VIB_CAPTURE`:

```
make effects-report && build/effects_report log.txt [vib.csv]
```

Pasa los efectos por el mezclador de verdad y dice cuánto tiempo vibra el mando, cuánto ocupa cada efecto, qué llega al
limitador, cuánto destaca cada golpe fuerte y qué suena junto o repetido. Con `-f` y `-t`, solo entre esos segundos.

## Tests

- `make test-ds-effects`: tabla, envolvente, lados, tono, separación, pausa, mezcla, limitador e hilos.
- `make test-vibration`: que solo suenen con los hápticos activos.
- `make test-link-actions`, `test-haptic-contacts`, `test-ds-weapon`, `test-ds-wear`, `test-hit-side` y uno por cada
  `effects_….c` (`test-effects-moves`, `test-effects-bow`…): qué suena con cada evento.
- `tools/venv/bin/python tools/test_game_sites.py`: los enganches, y que se encuentran en los ficheros de la 1.9.0.

Ninguno necesita el juego en marcha ni el mando.
