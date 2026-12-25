# Acciones con vibración en BotW (Savage Wind) y cómo serán con DualSense

Investigación del 2026-12-18, sobre la copia del juego 1.9.0 (romfs + ejecutable `main`). No se sube aquí
ningún fichero del juego: solo nombres de actores, acciones y parámetros.

## De dónde sale la vibración en el juego

- No hay ficheros `.bnvib` ni vibración en XLink (ELink/SLink).
- **Datos** (lo que se ha podido extraer):
  - Parámetros `RumbleType` / `RumblePower(Min/Max)` en la AI del jugador (`Player_Link.baiprog`).
  - `VibrationPower` en los Taluses; `RumbleController` en la AI de jefes y gigantes.
  - `VibPattern` / `VibPower` en los objetos de los santuarios.
  - `EventControllerRumble` en unas 190 cinemáticas.
- **Código**: el resto (daño, escudo, explosiones…) lo dispara el ejecutable con su propio hilo de patrones
  (`AsyncPatternRumbleThread`). Esto hay que **medirlo jugando** con el registro de vibración de Savage Wind.

Tipos de gatillo del DualSense que se usan abajo: **Resistencia** (dureza desde una posición), **Rampa**
(dureza que crece con el recorrido), **Arma** (tope duro que "cede" con un clic), **Vibración** (el gatillo
vibra a una frecuencia).

**Origen**: **J** = el juego ya vibra y está en sus datos · **C** = el juego vibra desde el código (hay que
medirlo) · **N** = nuevo nuestro (el original no vibra ahí, o no está confirmado). Los hápticos del cuerpo
salen por los dos actuadores del mando: izquierda y derecha por separado.

## Tabla completa

### Combate

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Golpear a un enemigo | C | Impacto según el arma: espada seca, espadón pesado y lento, lanza punzante, garrote sordo | — | — |
| Golpear metal / madera / piedra | N | Metal con resonancia, madera hueca, piedra seca | — | — |
| Ataque giratorio cargado | J | Zumbido que sube mientras carga, estallido al soltar | — | — |
| Giro con espadón | J | Barrido de izquierda a derecha | — | — |
| Ataque en salto / saltando del caballo | J | Golpe al aterrizar | — | — |
| Ataque en picado | J | Golpe grave según la altura | — | — |
| Ataque sigiloso | N | Golpe muy pesado y corto | — | — |
| Arma rota | C | Chasquido seco y vacío | — | — |
| Lanzar arma | N | Latigazo corto en la derecha | — | — |
| Recibir daño (pequeño / medio / grande) | C | Golpe por el lado del impacto | — | — |
| Derribado o lanzado por los aires | C | Golpe, silencio en el aire, golpe al caer | — | — |
| Descarga eléctrica | C | Zumbido agudo y rápido | Vibra | Vibra |
| En llamas / quemándose | N | Chisporroteo irregular | — | — |
| Congelado / romper el hielo | C | Temblor; crujido al romper | Rígido | Rígido |
| Cubrirse con escudo | N | — | Resistencia según la defensa del escudo | — |
| Golpe en el escudo | C | Golpe en la izquierda | Pulso | — |
| Rotura de guardia | C | Golpe fuerte en la izquierda | Suelto un momento | — |
| Parada perfecta | C | Clic nítido | Clic (Arma) | — |
| Esquiva perfecta + ráfaga | C | Pulso al entrar la cámara lenta, golpes rápidos | — | — |
| Fijar objetivo sin escudo | N | — | Resistencia muy ligera | — |
| Láser de Guardián (apuntando) | C | Pitido que acelera | — | — |
| Láser de Guardián (impacto / desviado) | C | Explosión / clic de parada | Clic si lo devuelves | — |
| Explosiones (bombas, barriles, flecha bomba) | C | Estallido según la distancia | — | — |
| Muerte de Link | J | Golpe fuerte que se apaga | Suelto | Suelto |

### Arco

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Tensar | N | Crujido leve de la madera | — | La cuerda: puesta antes de apretar, más dura cuanto más recorrido; arcos fuertes más duros |
| Tensión máxima | N | — | — | La misma dureza, sin vibrar (Daniel, 25-12-2026: vibrar a tope es incómodo) |
| Disparar | N | Chasquido corto en la derecha | — | Se suelta de golpe |
| Arco rápido / triple / de Centaleón | N | Más golpes / golpe más grave | — | Recorrido más corto / más duro |
| Flecha de fuego / hielo / eléctrica / bomba | N | Calor chisporroteante / frío seco / zumbido / golpe grave | — | Textura de la flecha mientras tensas |
| Tiro a la cabeza / acierto | N | Clic de confirmación | — | — |
| Arco con poca durabilidad | N | — | — | — |
| Sin flechas | N | — | — | Suelto |
| Cámara lenta en el aire (tensar saltando) | N | Latido lento | — | Rampa más suave |

### Runas y Elegidos

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Magnesis (sujetando) | N | Zumbido magnético según el peso del objeto | — | — |
| Stasis (golpes acumulados y salida) | N | Un tic por golpe; estallido al liberar | — | — |
| Cryonis (crear / romper pilar) | N | Crujido al crecer, rotura | — | — |
| Bomba remota (detonar) | C | Estallido según la distancia | — | — |
| Furia de Urbosa | C | Descarga eléctrica fuerte | Vibra | Vibra |
| Protección de Daruk (bloquea) | C | Golpe en la barrera | — | — |
| Gracia de Mipha (revivir) | N | Pulso cálido que crece | — | — |
| Vuelo de Revali | C | Ráfaga ascendente | — | — |

### Movimiento y entorno

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Pasos de Link | N | Textura según el material del suelo | — | — |
| Aterrizar / caer con daño | C | Golpe según la altura y el material | — | — |
| Voltereta, salto atrás | N | Roce corto | — | — |
| Escalar | N | Agarre en cada tirón; resbalón si llueve | — | — |
| Resistencia casi agotada | N | Latido débil que se acelera | — | — |
| Sin resistencia | C | Bajón | — | — |
| Nadar | N | Brazadas suaves | — | — |
| Abrir la paravela | C | Golpe de viento | — | — |
| Planear / corriente ascendente | N | Siseo según la velocidad; empujón al subir | — | — |
| Caída libre | N | Viento fuerte que crece | — | — |
| Surf con escudo | C | Textura según el suelo | La textura también en el gatillo | — |
| Deslizarse por una pendiente | N | Rozamiento | — | — |
| Empujar objetos pesados | N | Arrastre | — | — |
| Rayo cerca / aviso por metal equipado | C / N | Chasquido fuerte / zumbido de aviso | — | — |
| Calor o frío extremos | N | Pulso lento por cada golpe de daño | — | — |
| Luna de Sangre | N | Latido lento y grave | — | — |
| Terremoto o erupción en Eldin | N | Rumor continuo | — | — |
| Talar árboles, minar mena, cortar hierba | N | Golpe de hacha, piedra que se rompe, roce | — | — |

### Caballo y moto

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Cascos (por marcha) | N | Ritmo del paso al galope tendido, con la textura del material del suelo | — | — |
| Herradura | N | Pisadas más metálicas en piedra | — | — |
| Montar / desmontar | N | Golpe suave | — | — |
| Domar (forcejeo) | C | Sacudidas fuertes e irregulares | — | — |
| Calmar al caballo | N | Pulso suave | — | — |
| Saltar / aterrizar | C | Impulso, golpe | — | — |
| Chocar | C | Golpe brusco | — | — |
| Disparar a caballo | N | Galope de fondo | — | Como el arco, con el galope |
| Moto (DLC): motor | N | Ralentí que sube con la velocidad | — | Acelerador si se mapea a R2 |
| Moto (DLC): textura del suelo y saltos | N | Según el material; golpe al aterrizar | — | — |

### Mundo, objetos y menús

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Abrir cofre | N | Crujido de la tapa; pulso al sacar el objeto | — | — |
| Recoger objeto / semilla kolog | N | Destello corto | — | — |
| Cocinar (removiendo / resultado) | N | Burbujeo; fanfarria corta / chasquido si sale mal | — | — |
| Sensor Sheikah | N | Pitido que se acelera al acercarse | — | — |
| Santuario: entrada, ascensor, puertas, terminal | J | Zumbido mecánico | — | — |
| Santuario completado / orbe | N | Pulso brillante | — | — |
| Teletransporte | N | Disolución que sube y se apaga | — | — |
| Vida baja | N | Latido | — | — |
| Cámara de la tableta (foto) | N | Clic del obturador | — | — |
| Menús | N | Tic suave al moverse (opcional) | — | — |

### Jefes, gigantes y cinemáticas

| Acción | Origen | Hápticos (cuerpo) | L2 | R2 |
|---|---|---|---|---|
| Pasos de Talus, Hinox y Stalnox | J | Retumbe grave según la distancia | — | — |
| Centaleón | J | Cargas, golpes de suelo, rugido | — | — |
| Moldora | J | Rumor bajo tierra que sube al acercarse | — | — |
| Dragones | J | Rumor grave al pasar cerca | — | — |
| Ganon de las Bestias Divinas / Ganon / Ganon Bestia | J | Golpes, rayos, rugidos | — | — |
| Bestias Divinas moviéndose | N | Rumor continuo del gigante | — | — |
| Cinemáticas (unas 190) | J | Pequeña / media / grande / bucle / rotación, con forma de onda | — | — |

## Suelo: la vibración cambia según lo que se pisa

El juego ya sabe qué material hay bajo cada paso: tiene una tabla de materiales (Soil, Grass, Sand, HeavySand,
Wood, Stone, Metal, Snow, HeavySnow, Water, Lava, Bone, Glass…) y con ella elige el sonido de cada pisada
(`HorseFootStep`, y con herradura o sin ella, `_WithShoe` / `_NoShoe`). Cada pisada del caballo y de Link
avisaría al runtime con el material, y cada material tendría su textura háptica: madera hueca y seca, piedra
dura y corta, arena y nieve blandas y amortiguadas, metal con resonancia aguda, agua con chapoteo.

## Cómo se completan las filas C

En nuestro fork, ampliar el registro de vibración que ya existe (`SAVAGEWIND_VIBRATION`) para que guarde la
amplitud y la frecuencia de las dos bandas de cada lado, con su marca de tiempo y la animación de Link en ese
momento. Después, una partida de prueba siguiendo la lista. Con esa captura se miden las ondas reales de cada
acción y se fijan los valores. Las filas N necesitan un punto de enganche en el código del juego por cada
evento (como los parches de `tools/patches.py`).

## Estado (25-12-2026)

La tabla de arriba es el diseño. Lo que ya suena está en [efectos.md](efectos.md) y [gatillos.md](gatillos.md).

**Falta:**

- **Combate:** en llamas, ataque sigiloso, el momento en que empieza la cámara lenta (hoy suena al atacar).
- **Arco:** en los actuadores, la textura de cada flecha, los arcos de varias flechas, el acierto y el tiro a la cabeza. R2 ya
  distingue lo fuerte que es el arco y quedarse sin flechas.
- **Gatillos:** la Furia de Urbosa, el surf con escudo y la moto.
- **Runas:** Cryonis.
- **Movimiento:** corriente ascendente, empujar objetos, rayo cerca, calor y frío extremos, Luna de Sangre,
  temblores de Eldin.
- **Caballo:** forcejeo al domar, calmarlo y chocar; la carga del giratorio montado.
- **Mundo:** cocinar, sensor, santuario completado, teletransporte, cámara y menús.

**Origen J** (jefes, gigantes, santuarios, cinemáticas y la muerte de Link): lo pide el juego y sale por el motor. No se ha
comprobado uno por uno.

**Hecho pero sin ver en el juego:** daño leve (Moriblin, Chuchu y abejas dan daño medio), subir a un caballo manso, los
saltos del caballo, un árbol que cae lejos y los Guardianes que andan o vuelan.

**Sin probar:** Windows y Bluetooth.
