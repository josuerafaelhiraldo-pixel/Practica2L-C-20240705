# Ensayo de la demo - Practica 2L SonarStep

Josue Hiraldo - Matricula 20240705 - 4 de diciembre de 2026

Ensayo hecho con el montaje final: sensor HC-SR04 fijo en el eje del motor, firmware con
`APP_DEBUG = 0` (commit 2b6f57b), compilado con 0 errores y 0 advertencias. Cada prueba se
repitio como la ejecutaria el jurado y se miro en el LCD y en Tera Term (COM8, 115200 8N1).
Estas capturas son de ensayo; la evidencia formal de cada prueba esta en `docs/evidencias/`.

## Resultado por prueba

| Prueba | Resultado en el ensayo |
|---|---|
| PA-1 Arranque | Cumple. Tras el RESET sale la primera linea `D` a los 5 ms con 20,0 C (valor de respaldo); la temperatura real (29,7 C) entra a los 367 ms. El LCD muestra modo MAN, angulo 0,0, distancia y temperatura. |
| PA-2 Teclear A, 1, 3, 5, # | Cumple. El motor llega a 135 grados y el LCD muestra `MAN ANG:135.0`. Con `A`, `0`, `#` regresa a 0. |
| PA-3 Objeto a 50 cm | Cumple. En la segunda captura las lecturas quedaron en 50,2 cm constantes. En la primera iban de 50,2 a 51,2 cm, con unas pocas de 51,1 y 51,2 por encima de 51: el objeto estaba unos 0,5 cm mas lejos de 50 cm. |
| PA-4 Apuntar al vacio | Cumple. El LCD muestra `---`; tras 5 lecturas seguidas sin eco sale `# FALLA 5 lecturas seguidas sin eco`; `STATUS` responde `S,FAIL,0.0,49,31.3` con `OK` y el RESET vuelve a las lecturas normales. |
| PA-5 Barrido con 3 objetos | **Parcial** (ver abajo). |
| PA-6 Mano bajo el umbral en ALARMA | Cumple. Con el sensor apuntando a 120 grados (fondo a unos 38 cm) y el umbral cerca de 25 cm, la mano a poca distancia enciende el tono y el LED rojo; al alejarla se apagan. |
| PA-7 SW2 durante un barrido | Cumple. Al pulsar B1 con el barrido en 30-40 grados el motor se detuvo al instante y el LCD mostro FALLA con el aviso de reset (`*`). El RESET volvio a MAN. Esta prueba se hizo con el sensor suelto para no doblar los cables al reiniciar el angulo. |

## PA-5 en detalle

Se hicieron tres barridos de ensayo con tres objetos puestos a distintas distancias y anchos.

- El objeto 1 (alrededor de 10 grados, a 10-13 cm) se distingue siempre del fondo (21-22 cm).
- Los objetos 2 y 3 (hacia 50 y 100 grados) no se separan: de 15 a 110 grados todas las lecturas
  quedan entre 18 y 23 cm, porque los objetos eran anchos y quedaron muy juntos o a una
  distancia parecida a la de la superficie de fondo.
- Las lecturas cortas de 140 a 180 grados (16 cm a 142 grados, 8 a 10 cm de 160 a 180 grados) no
  son objetos: a 142 y a 170 grados el sensor apunta a la pared del cuarto y a cables. A 170 grados
  la pared queda a unos 17 cm del sensor.

Por eso el PA-5 se mantiene como parcial, tal como esta en el README y en el informe. En la demo
conviene pedir objetos planos y angostos, cerca del sensor (10 a 15 cm) y lejos de paredes, y
avisar que de 160 a 180 grados el sensor ve la pared de la mesa.

## Otras observaciones

- Con un barrido anterior la temperatura subio hasta 40 C a mitad del barrido y bajo al terminar.
  En el barrido siguiente se mantuvo entre 30,1 y 30,3 C, asi que no es ruido electrico del
  motor. El NTC es sensible al calor que tenga cerca (mano, pieza caliente).
- El motor es de lazo abierto: tras un RESET o un paro con SW2 el firmware asume 0 grados aunque
  el eje haya quedado en otro angulo. Por eso el PA-7 va al final de la demo y el eje se vuelve
  a poner a mano en su posicion inicial.
