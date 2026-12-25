# DualSense para Savage Wind

Este fork añade soporte completo del mando DualSense a Savage Wind:

- **Hápticos de verdad por USB.** El juego manda HD rumble (amplitud y frecuencia en banda baja y alta, para cada Joy-Con). El runtime la sintetiza como audio de 4 canales hacia los actuadores del DualSense, en vez de reducirla a dos motores.
- **Vibraciones nuevas.** El original vibra en muy pocas acciones: aquí también se notan los pasos según el suelo, la espada, el escudo, el arco, el caballo, las runas y más.
- **Gatillos adaptativos.** L2 y R2 ofrecen resistencia según lo que pasa en el juego.

La rama de trabajo es `main`, y las PR van a ella dentro de este fork.

## Qué hace falta

- **Hápticos:** el DualSense por USB. Por Bluetooth, o con otro mando, vibran los motores como siempre.
- **Gatillos:** el DualSense, por USB o Bluetooth.
- Se eligen en Opciones > Controles: «Modo de vibración», «Intensidad de los hápticos», «Efectos hápticos adicionales»,
  «Intensidad de los pasos», «Frecuencia de los hápticos» y «Gatillos adaptativos».

Las fuerzas son una primera propuesta: están por ajustar con el mando en la mano.

## Documentos

- [Acciones con vibración](acciones-vibracion.md): tabla de qué hace vibrar el mando en el juego, de dónde sale cada vibración y el diseño previsto para hápticos y gatillos.
- [Efectos hápticos propios](efectos.md): qué vibra, cómo se añade un efecto, los ajustes y cómo se depura.
- [Gatillos adaptativos](gatillos.md): la API, cuándo se sueltan, los efectos y el ajuste.
- [Motor de hápticos](motor.md): cómo la vibración del juego se convierte en audio, y todos los ajustes.
- [Captura de la vibración](captura.md): cómo grabar lo que pide el juego original.
