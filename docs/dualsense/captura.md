# Captura de la vibración del juego

Para saber qué manda el juego de verdad en cada acción (y comparar con la tabla de
[acciones-vibracion.md](acciones-vibracion.md)), el runtime puede grabar cada valor HD rumble que llega por HID.

## Qué graba

`SAVAGEWIND_VIB_CAPTURE=<ruta.csv>` lo activa (`runtime/dualsense/vib_capture.c`). Se engancha en
`runtime/services/hid_set.c`, comandos 201 (`SendVibrationValue`) y 206 (`SendVibrationValues`), una línea en cada uno
antes de `vibration_send`. Sin la variable no hace nada más que leer un atómico.

- Una fila por valor que cambia en ese lado, más una fila de mantenimiento si el mismo valor se sigue mandando
  (cada 1000 ms; `SAVAGEWIND_VIB_CAPTURE_KEEPALIVE_MS` lo cambia).
- Formato: `t_ms,side,low_amp,low_freq,high_amp,high_freq` (lado 0 = Joy-Con izquierdo, 1 = derecho; `t_ms` con el
  reloj monotónico, 0 en el primer valor). Los valores van tal cual los manda el juego, sin recortar. La cabecera lleva
  `# t0_unix_ms=...`, la hora de pared del 0, para cuadrar la captura con los pasos de un guion.
- Es el mismo CSV que lee `tools/dualsense/hd_haptics_wav`: cualquier captura se convierte en un .wav de 4 canales.
- El hilo del juego solo copia el valor en un anillo; un hilo aparte escribe y vuelca cada 100 ms y al salir. Si el
  anillo se llena se descartan valores y se apunta cuántos al final del fichero.
- `make test-vib-capture`: formato, solo cambios, mantenimiento, volcado con el fichero abierto, anillo lleno y el
  enganche por variable de entorno, sin el juego.

## Escenarios con guion

```
tools/dualsense/vib_capture_run.sh <carpeta de una ranura> tools/dualsense/scenarios/<escenario>.txt
```

Copia la partida a `build/vib_capture/run-<nombre>/` (nunca toca las partidas ni el `savagewind.ini` del jugador),
arranca el juego oculto y sin sonido con el socket de control (`docs/CONTROL.md`), carga con «Continuar» y pasa los
pasos del escenario por `tools/swctl.py` (`press`, `hold`, `release`, `stick`, `give`, `bloodmoon`, `shot`...;
`rise <m>` sube a Link en vertical). Deja `build/vib_capture/<nombre>.csv` y `<nombre>.steps.csv` (la hora de cada
paso). Las variables `SAVAGEWIND_*` pasan tal cual; para las capturas del 19-12-2026 se usó:

```
SAVAGEWIND_TEST_WARP=plateau SAVAGEWIND_TEST_TIME=12 SAVAGEWIND_TEST_FLAGS=MaxHartValue=120,CurrentHart=120
```

La partida era una copia de solo lectura de una ranura de Daniel (Link a caballo en Hyrule Field con un arma pesada a
dos manos, escudo y arco), fuera del repositorio. Con `TEST_WARP` Link aparece a pie al lado del caballo. Cerca del
caballo, Y no ataca: los escenarios andan un poco antes. Desenfundar necesita un toque de Y antes de mantenerlo.

## Informe

```
build/vib_capture/venv/bin/python tools/dualsense/vib_capture_report.py -o build/vib_capture/report build/vib_capture/*.csv
```

(necesita matplotlib: `python3 -m venv build/vib_capture/venv && build/vib_capture/venv/bin/pip install matplotlib`).
Por escenario, un PNG con amplitud y frecuencia de cada banda en cada lado, con los pasos del guion marcados, y una
tabla (`summary.md`, `summary.csv`): tramo activo, pico y media de amplitud, rango de frecuencias. Todo lo que sale del
juego (capturas, PNG, tablas) se queda en `build/`, que git ignora.

## Lo que no se puede guionizar (lo tiene que jugar Daniel)

- **Recibir daño**: el `teleport` del socket anula el daño por caída durante 4 s tras llegar
  (`runtime/control_tp.c`) y ni desde 150 m quita corazones; hace falta un enemigo.
- **Golpe en el escudo, rotura de guardia, esquiva perfecta**: necesitan un enemigo que ataque.
- **Cinemáticas con `EventControllerRumble`**: la luna de sangre (`bloodmoon`) se reproduce pero no vibra; las que
  vibran van ligadas a misiones o a jefes.
