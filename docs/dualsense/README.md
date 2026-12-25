# DualSense para Savage Wind

Este fork añade soporte completo del mando DualSense a Savage Wind:

- **Hápticos de verdad por USB.** El juego manda HD rumble (amplitud y frecuencia en banda baja y alta, para cada Joy-Con). Hoy esa señal se reduce a dos motores de rumble. El objetivo es sintetizarla como audio de 4 canales hacia los actuadores del DualSense.
- **Gatillos adaptativos**, más adelante.

La rama `dualsense` es la de trabajo. `test` y `main` reflejan el repositorio original.

## Documentos

- [Acciones con vibración](acciones-vibracion.md): tabla de qué hace vibrar el mando en el juego, de dónde sale cada vibración y el diseño previsto para hápticos y gatillos.
- [Efectos hápticos propios](efectos.md): la API para añadir vibraciones que el juego no tiene, la tabla y los ajustes.
