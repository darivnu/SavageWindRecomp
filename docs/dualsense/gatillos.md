# Gatillos adaptativos

L2 y R2 del DualSense ofrecen resistencia o vibran cuando un evento del juego lo pide. Funcionan por USB y Bluetooth, con
los hápticos o en Classic. En otro mando no hacen nada.

```
evento del juego (hilo del juego) ──► ds_trigger_hold ──► un valor atómico por gatillo
                                                               │
hilo de eventos ── vibration_update ──► ds_triggers_update ──► SDL_SendGamepadEffect, solo si cambia
```

## API

`runtime/dualsense/ds_triggers.h`:

- `ds_trigger_hold(gatillo, efecto)`: se llama en cada fotograma mientras dure. Se suelta solo a los 150 ms de la última
  llamada, así que ningún evento puede dejar un gatillo duro.
- `ds_trigger_hold(gatillo, DS_TRIGGER_OFF)`: suelto al momento.
- `ds_trigger_resist(zona, fuerza)` y `ds_trigger_vibrate(zona, fuerza, hz)`: los efectos.
- `ds_trigger_slope(zona, desde, hasta)`: un muelle; empuja con `desde` en esa zona y con `hasta` al fondo.

El recorrido tiene diez zonas, de 0 (suelto) a 9 (a fondo). El juego lee L2 y R2 como pulsados desde la mitad, y por eso
la resistencia, con el gatillo pulsado, empieza en `DS_TRIGGER_PAST_PRESS` (6): aunque el dedo ceda, el gatillo no vuelve a pasar por ese punto y
no se suelta la flecha sin querer. Una rampa se nota entera al apretar; solo cuando el dedo ya ha pasado la zona 6 se
quita lo que queda detrás. Ningún efecto fijo pasa de la fuerza 6 de 8, para que el gatillo llegue siempre al final; una
rampa puede acabar en 8, porque llega poco a poco.

## Cuándo se sueltan

Sin foco, en los menús y la pausa del juego, con el menú de Savage Wind abierto, si el juego retira el permiso de
vibración, con `adaptive_triggers = 0`, al cambiar de mando y al cerrar el juego. Si el juego se cae con un gatillo duro,
el primer envío de la siguiente partida lo suelta.

Cada informe lleva solo los dos gatillos: no toca la barra de luz, los LED ni el modo de los hápticos. Con los motores de
Classic en marcha los cambios esperan a que paren, porque un informe sin ellos los cortaría.

## Efectos

`runtime/dualsense/effects_triggers.c`:

| Evento | Gatillo | Efecto |
|---|---|---|
| Escudo en alto | L2 | resistencia de 2 a 5 según la defensa del escudo |
| Golpe en el escudo | L2 | sacudida de 120 ms, fuerza 6 a 25 Hz |
| Rotura de guardia | L2 | suelto medio segundo |
| Parada perfecta | L2 | clic de 60 ms; no con la Protección de Daruk |
| Fijar objetivo sin escudo | L2 | resistencia 1 |
| Poder disparar (arco y flechas, y Link en una acción que lo permite) | R2 | la cuerda: rampa desde la zona 1, de 2 al empezar a 7 al fondo; 6 con un arco flojo (ataque menor de 12) y 8 con uno fuerte (30 o más) |
| Tensar y apuntar | R2 | la misma rampa, quieta: nada vibra |
| Soltar la flecha | R2 | suelto al momento, y 350 ms después otra vez la cuerda |
| Descarga eléctrica | los dos | vibración 4 a 60 Hz, hasta la acción siguiente (2,5 s como mucho) |
| Congelado | los dos | resistencia 5, hasta romper el hielo (10 s como mucho) |

La descarga y el hielo actúan desde la zona 1, para notarse con los dedos apoyados. Si el gatillo está pulsado, pasan solos
a la zona 6. La defensa del escudo y el ataque del arco salen de la lista de objetos del juego (`runtime/items.c`), que otro
hilo lee la primera vez; hasta entonces se usa un valor medio.

Sin un DualSense en uso, o con `adaptive_triggers = 0`, nada de esto se calcula (`ds_triggers_in_use`).

Sin hacer: Furia de Urbosa (sin punto localizado), la textura de L2 en el surf con escudo y la moto.

## La cuerda del arco

Depende del recorrido del gatillo, no de la tensión del juego: la tensión empieza cuando R2 ya está pulsado, así que una
resistencia que la siguiera llegaría tarde. Por eso está puesta antes de apretar, en dos casos:

- Con el arco en la mano: el juego lo actualiza en cada fotograma (`rt_bow_draw`), también sin tensar.
- Con el arco guardado: la última acción de Link permite sacarlo (`can_draw`). Trepar y la moto no empiezan ninguna
  acción, así que avisan aparte (`effects_triggers_hands_busy`) y mandan hasta la acción siguiente.

En cuanto deja de cumplirse, R2 se suelta a los 150 ms.

Hay tres durezas en `effects_triggers.c` (`k_feel`): suave 1 a 5, media 2 a 7 (la del juego) y dura 3 a 8. Para
sentirlas sin abrir el juego: `make bow-feel` y `build/bow_feel` (cuadrado, triángulo y círculo cambian de una a otra).

## Ajuste

En Options > Controls, «Adaptive triggers» (se aplica al momento), o en `savagewind.ini`:

| Clave | Por defecto | Qué es |
|---|---|---|
| `adaptive_triggers` | `1` | `0`: gatillos siempre sueltos. No depende de «Controller rumble» |

## Depurar

`SAVAGEWIND_HAPTICS_EVENTS=1` apunta cada cambio enviado: `[triggers] R2 resistance 3 from zone 6`.

La fuerza no se puede medir sin un dedo en el gatillo: los valores están por ajustar con el mando en la mano. Lo que sí
está medido es que enviar efectos no apaga los hápticos (`ds_probe tone <salida> triggers`, en `tools/dualsense/`).

## Tests

`make test-vibration` (informes, caducidad, foco, menú, ajuste, motores, fallo y cierre), `make test-effects-bow` y
`make test-effects-triggers`.
