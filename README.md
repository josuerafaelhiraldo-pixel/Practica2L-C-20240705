# Practica 2L - SonarStep (NUCLEO-F446RE)

Josue Hiraldo - Matricula 20240705 - Microcontroladores, ITLAVIRTUAL (practica individual)

Sonar con HC-SR04 montado sobre un motor paso a paso 28BYJ-48. Teclado 4x4, LCD 16x2 por I2C, umbral de
alarma con potenciometro (ADC), voltaje proporcional a la distancia y tono de alarma (DAC), compensacion de
temperatura con NTC, protocolo de comandos por UART, paro de emergencia con SW2 y LED RGB.

## Plataforma

- Placa: NUCLEO-F446RE (STM32F446RE), aprobada por el profesor en lugar de la FRDM-MCXA156.
- Adaptaciones aprobadas por el profesor: NTC de 10 kOhm con respaldo de 20 C, LCD por I2C, zumbador pasivo
  excitado desde el DAC y SW2 como el boton B1 de la placa (por interrupcion).
- Reloj: HSI 16 MHz -> PLL -> 84 MHz. Tick de 1 ms con TIM6, pasos del motor con TIM7 (2,5 ms).
- IDE: STM32CubeIDE + STM32CubeMX (HAL). Sin bibliotecas de terceros para los dispositivos.

## Modos de operacion

| Modo | Tecla | Comportamiento |
| --- | --- | --- |
| MAN | A | Se teclea un angulo de 0 a 180 y `#` confirma; el motor gira y mide de forma continua. Una linea `D` por lectura (unas 16,7 por segundo). |
| SCAN | B | Recorre de 0 a 180 grados en pasos de 5 (37 puntos). Espera 40 ms en cada punto para medir con el eje quieto y envia una linea `D` por punto con el angulo ordenado. Al terminar vuelve a 0 y repite. Dura unos 4,4 s. |
| ALARM | C | Motor fijo. Si la distancia baja del umbral del potenciometro suena el tono por el DAC y el LED se pone rojo. Se apaga tras 3 lecturas seguidas por encima del umbral + 1 cm, o sin eco (evita parpadeos en el limite). |
| FALLA | - | Por SW2, por el comando `STOP` o por 5 lecturas seguidas sin eco en MAN o ALARM. Motor detenido y LED rojo parpadeando. Se sale con `*` o con `RESET`. |

- LED RGB: verde en operacion normal, amarillo si algo esta degradado (sin eco, falla del NTC o del LCD), rojo
  fijo con la alarma activa y rojo parpadeando en FALLA.
- `*` borra la entrada del teclado y, en FALLA, sale de FALLA. `GOTO` durante un barrido lo cancela.
- Al encender muestra `SonarStep` durante 1 s, toma la posicion del motor como 0 grados y entra en MAN.
  El motor es de lazo abierto: 0 grados es la izquierda, 90 al frente y 180 la derecha, y tras un `RESET` el LCD
  puede mostrar un angulo que ya no coincide con la posicion fisica.

## Mapa de pines

| Funcion | Pin | Header | Periferico / modo |
| --- | --- | --- | --- |
| UART al PC | PA2 (TX), PA3 (RX) | D1, D0 | USART2, 115200 8N1, RX por interrupcion |
| LCD I2C | PB9 (SDA), PB8 (SCL) | D14, D15 | I2C1, 400 kHz, direccion 0x27 |
| Teclado, filas | PB10, PA8, PA9, PC7 | D6, D7, D8, D9 | GPIO salida |
| Teclado, columnas | PB0, PC1, PC0, PB6 | A3, A4, A5, D10 | GPIO entrada, pull-up |
| Motor IN1..IN4 | PA10, PB3, PB5, PB4 | D2, D3, D4, D5 | GPIO salida, pasos por TIM7 |
| HC-SR04 TRIG | PA7 | D11 | GPIO salida |
| HC-SR04 ECHO | PA6 | D12 | TIM3 CH1, captura a 1 MHz (divisor 1k/2k) |
| Potenciometro | PA0 | A0 | ADC1 canal 0 (DMA) |
| NTC 10k | PA1 | A1 | ADC1 canal 1 (DMA) |
| DAC (voltaje y tono) | PA4 | A2 | DAC1 canal 1, TIM2 TRGO + DMA circular |
| SW2 | PC13 | B1 de la placa | EXTI, flanco de bajada |
| LED RGB | PB13, PB14, PB15 | CN10 | GPIO salida |

## Estructura del codigo

```
Practica2L/               proyecto de STM32CubeIDE
  Practica2L.ioc          configuracion de CubeMX
  Core/
    Src/
      main.c              generado por CubeMX + llamadas a la app
      drivers/            tick, console, ringbuf, keypad, lcd, hcsr04, stepper, ntc, pot, analog, dacout, rgb, sw2
      app/                maquina de estados, comandos, protocolo
    Inc/
  Drivers/                HAL y CMSIS (generado)
tests/                    pruebas en el PC (gcc): comandos, formato, distancia, teclado, LCD, barrido
docs/
  evidencias/             capturas y fotos de cada prueba
  metricas/               datos en bruto (CSV) y macros de Tera Term de M1 a M6
README.md
```

Las interrupciones solo cuentan o ponen banderas; el procesamiento va en el bucle principal. No hay
retardos bloqueantes: el tiempo se maneja con el tick de 1 ms.

## Compilar y cargar

1. En STM32CubeIDE: File > Open Projects from File System y elegir la carpeta `Practica2L` de este repositorio.
2. Build (Ctrl+B) y Run con ST-LINK. Flags de compilacion: `-Wall -Wextra` (0 advertencias).
3. Consola serie del PC: 115200 8N1 (puerto ST-LINK Virtual COM).
4. Pruebas en el PC (opcional): en la carpeta `tests`, `make test`.

## Protocolo UART

USART2 (puerto serie virtual del ST-LINK), 115200 8N1. Cada comando es texto ASCII en mayusculas,
con un solo espacio entre la palabra y el valor, terminado en Enter (se acepta CR LF, CR o LF).

| Comando | Respuesta |
| --- | --- |
| `MODE MAN` / `MODE SCAN` / `MODE ALARM` | `OK` |
| `GOTO <grados>` (0 a 180, admite un decimal: `GOTO 90.5`) | `OK` |
| `MEAS` | `D,t_ms,ang,dist,temp` y luego `OK` |
| `TEMP` | `T,temp,velocidad_m_s` y luego `OK` |
| `STATUS` | `S,modo,ang,umbral_cm,temp` y luego `OK` |
| `STOP` (paro de emergencia, igual que SW2: entra en FALLA) | `OK` |
| `RESET` (sale de FALLA) | `OK` |

Errores: `ERR 1` comando desconocido; `ERR 2` valor fuera de rango, falta el valor o sobran argumentos.
En FALLA, `MODE` y `GOTO` responden `ERR 2` hasta hacer `RESET` (o pulsar `*` en el teclado).

Telemetria: una linea CSV por medicion, `D,t_ms,ang_deg,dist_cm,temp_c`. Sin eco la distancia es `---`.

```
D,152340,90.0,123.4,25.5
D,152540,95.0,---,25.5
```

Las lineas que empiezan con `#` son comentarios para una persona, no son parte del protocolo. Los avisos
(`# WARN ...`, `# INFO ...`, `# FALLA 5 lecturas seguidas sin eco`) salen siempre. Con `APP_DEBUG = 1`
(`app_config.h`) el programa agrega ademas tecla pulsada, inicio y fin de barrido (`# SWEEP START ms=...`,
`# SWEEP END ms=...`), cambios de alarma y, cada segundo, `# HC us=<eco en us> ntc=<ADC> pot=<ADC> thr=<cm>`.
**La entrega lleva `APP_DEBUG = 0`.**

## Hardware: notas de montaje y seguridad

- ECHO del HC-SR04 pasa por un divisor 1k/2k antes de entrar al MCU (5 V -> 3,3 V). HC-SR04 a 5 V.
  Distancia con compensacion por temperatura: `v = 331,3 + 0,606 T` (m/s), `d = t * v / 2`.
- Modulo LCD (backpack I2C): con VCC a 5 V, SDA y SCL en reposo quedan en 4,95 V (pull-ups del backpack a VCC).
  Para no llevar 5 V a pines del MCU, el modulo se alimenta con 3V3 y el bus queda en 3,29 V (medido). El
  contraste es bajo pero legible (se ajusta con el trimmer del backpack).
- NTC 10k en divisor con resistencia fija de 10k (3V3 - 10k - PA1 - NTC - GND). Ecuacion Beta (B = 3950,
  R0 = 10k a 25 C), promedio de 16 muestras. Si la lectura queda fuera de rango durante 10 evaluaciones
  seguidas se usa 20,0 C y se avisa por UART; al volver 10 lecturas buenas se avisa la recuperacion.
- **Motor 28BYJ-48 con ULN2003:** se alimenta con 5 V de una placa Arduino UNO (conectada a su propio USB). La
  tierra del UNO va unida a la tierra de la NUCLEO; **nunca** se conecta el 5 V del UNO a la NUCLEO. Un
  condensador de 470 uF entre + y - del ULN2003 evita caidas al arrancar. Paso completo de dos bobinas, 2038 pasos
  por vuelta, 400 pasos por segundo (14,2 ms por grado). Sin sensor de inicio (lazo abierto). Las entradas del
  ULN2003 son activas en alto.
- Corriente medida del motor: de 0,08 a 0,19 A (80 a 190 mA) girando en barrido, con el multimetro en serie en el cable de 5 V del motor (escala de 10 A).
- **Potenciometro:** 16 muestras con ventana y banda muerta de 12 cuentas. Los extremos reales del ADC
  son 24 y 3870 (no llegaba a 0 ni a 4095); el umbral es `5 + (raw - 24) * 195 / (3870 - 24)` cm, de 5 a 200 cm.
- **DAC:** `mV = distancia en decimas de cm` (10 mV/cm, tope 3,0 V a 300 cm). Con el buffer de salida activado
  la salida no baja de unos 0,15 a 0,18 V; medido: 10 cm -> 0,18 V; 20 cm -> 0,22 V; 50 cm -> 0,51 V;
  100 cm -> 1,02 V; sin eco -> 0,152 V. Se probo con el buffer desactivado y la salida quedaba en unos 1,9 V
  constantes, asi que se dejo el buffer activado. Mientras suena la alarma, el DAC entrega un tono de 2000 Hz.
- **Zumbador pasivo:** excitado desde el DAC a traves de un transistor 2N3904, con acoplo AC (condensador de
  47 uF y resistencia de 1k a la base, 10k de la base a GND), alimentado con el pin de 5 V de la NUCLEO. Esta
  en silencio en modo MAN (ver `dia3_buzzer_montaje.jpg`).
- SW2 (B1, PC13) por interrupcion: detiene el motor de inmediato y entra en FALLA desde cualquier modo.

## Evidencias

Todas en `docs/evidencias/`:

| Archivo | Que muestra |
| --- | --- |
| `aprobacion_profesor.png` | Respuesta del profesor aprobando las adaptaciones (NTC de 10k con respaldo de 20 C, LCD por I2C, zumbador pasivo desde el DAC y B1 como SW2) |
| `dia1_uart.png` | UART sin LCD conectado: `HOLA` -> `ERR 1`, `GOTO 200` -> `ERR 2`, `GOTO 90` -> `OK`, `STATUS` -> `S,MAN,90.0,50,20.0` |
| `dia1_lcd_ready.png` | Consola serie: `# LCD READY 0x27` |
| `dia1_lcd_pantalla.jpg` | LCD en marcha: `MAN ANG:000.0` y `D:---.-cm T:20.0` |
| `dia1_teclado_16.png` | Las 16 teclas en orden (`1 2 3 A 4 5 6 B 7 8 9 C * 0 # D`), una linea por pulsacion |
| `dia1_angulo_135.jpg` | PA-2: entrada `A`, `1`, `3`, `5`, `#`; la pantalla muestra `MAN ANG:135.0` |
| `dia2_uart_meas_temp_status.png` | Objeto a 20 cm: `MEAS` -> `D,...,20.4,30.5`, `TEMP` -> `T,30.5,349.8`, `STATUS` -> `S,MAN,0.0,50,30.6`, todos con `OK` |
| `dia2_lcd_20cm.jpg` | LCD con objeto a 20 cm: `D: 20.4cm`, `T:30.5` |
| `dia2_ntc_falla_recuperacion.png` | NTC sin alimentacion: `# WARN NTC sin lectura valida: se usa 20.0 C`; al reconectar `# INFO NTC recuperado` |
| `dia2_lcd_sin_eco.jpg` | LCD con ECHO desconectado: `D:---.-cm` |
| `dia2_uart_sin_eco.png` | ECHO desconectado: `# HC us=0` (sin eco) |
| `dia3_pot_antes_calibracion.png` | Potenciometro antes de calibrar: al maximo el umbral solo llegaba a unos 191 cm |
| `dia3_pot_extremo_bajo.png` | Potenciometro calibrado al minimo: umbral de 5 cm |
| `dia3_pot_medio.png` | Potenciometro calibrado a la mitad: umbral de unos 108 cm |
| `dia3_pot_extremo_alto.png` | Potenciometro calibrado al maximo: umbral de 200 cm |
| `dia3_montaje_pot.jpg` | Montaje del potenciometro en el protoboard |
| `dia3_alarma_uart.png` | Modo ALARM por UART: `# ALARM ON` al bajar del umbral y `STATUS` con el umbral |
| `dia3_alarma_lcd.jpg` | LCD en ALARMA: `ALM ANG:000 <umbral` |
| `dia3_alarma_on_off_uart.png` | PA-6: `# ALARM ON` y `# ALARM OFF` al acercar y alejar la mano (umbral de 50 cm), mas pruebas de `ERR 1` y `ERR 2` |
| `dia3_alarma_led_rojo.jpg` | PA-6: LED rojo con la alarma activa |
| `dia3_buzzer_montaje.jpg` | Montaje del zumbador pasivo con el transistor 2N3904, excitado desde el DAC |
| `dia3_dac_10cm.jpg` | DAC con objeto a 10 cm: 0,18 V (multimetro) |
| `dia3_dac_20cm.jpg` | DAC con objeto a 20 cm: 0,22 V |
| `dia3_dac_50cm.jpg` | DAC con objeto a 50 cm: 0,51 V |
| `dia3_dac_100cm.jpg` | DAC con objeto a 100 cm: 1,02 V |
| `dia3_dac_sin_eco.jpg` | DAC sin eco: 0,152 V |
| `dia3_motor_montaje.jpg` | Montaje del motor con ULN2003, alimentado desde el UNO, con el condensador de 470 uF |
| `dia3_motor_goto_uart.png` | `GOTO 0`, `GOTO 90` y `GOTO 180` por UART con la respuesta `OK` y el motor en cada angulo |
| `dia3_sw2_uart.png` | SW2 detiene el motor y entra en FALLA |
| `dia3_lcd_falla.jpg` | LCD en FALLA (`FALLA  * = RESET`) |
| `dia3_led_verde.jpg` | LED verde: operacion normal |
| `dia3_led_amarillo.jpg` | LED amarillo: sin eco o aviso |
| `dia3_led_rojo.jpg` | LED rojo: alarma o falla |
| `dia4_telemetria_man.png` | Telemetria en MAN: una linea `D` cada 60 ms (16,7 por segundo) |
| `dia4_barrido_uart_1.png` | Modo SCAN: barrido de 0 a 180 grados con una linea `D` por punto (parte 1) |
| `dia4_barrido_uart_2.png` | Modo SCAN: barrido de 0 a 180 grados con una linea `D` por punto (parte 2) |
| `dia4_falla_sin_eco_uart.png` | FALLA tras 5 lecturas seguidas sin eco (`# FALLA 5 lecturas seguidas sin eco`) |
| `dia4_falla_sin_eco_lcd.jpg` | LCD en FALLA tras apuntar al vacio |
| `dia4_barrido_vacio.png` | Barrido de referencia sin objetos pequenos, fondo a 28-38 cm |
| `dia4_barrido_3objetos_montaje.jpg` | Foto del montaje con tres cajas como objetos del barrido |
| `dia4_pa5_barrido_2_objetos.png` | PA-5: barrido con tres objetos; se detectan dos (aprox. 15 y 70 grados) |
| `dia4_pa5_nota.txt` | Nota de PA-5: el tercer objeto quedo pegado a la pared y no hay contraste |
| `dia5_pa1_arranque_uart.png` | PA-1: primera linea `D` a 127 ms y temperatura valida a 367 ms tras el reset |
| `dia5_pa1_arranque_lcd.jpg` | PA-1: LCD en MAN con distancia y temperatura |
| `dia5_pa7_sw2_barrido.png` | PA-7: SW2 corta el barrido a 85 grados (`# SW2`, ya no salen lineas `D`) |
| `dia5_pa7_falla_lcd.jpg` | PA-7: LCD en FALLA tras pulsar SW2 |
| `dia5_pa7_reset.png` | PA-7: `RESET` responde `OK` y vuelve la telemetria en MAN |

## Metricas

Datos en bruto en `docs/metricas/`; el informe con el detalle esta en `docs/Informe_SonarStep_20240705.pdf`.

| ID | Metrica | Resultado | Meta | Minimo | Datos |
| --- | --- | --- | --- | --- | --- |
| M1 | Exactitud de distancia | error promedio 0,2 cm (+0,2 / +0,4 / +0,2 / +0,1 cm a 10 / 50 / 100 / 200 cm) | <= 1 cm | <= 3 cm | `M1_exactitud.csv` |
| M2 | Repetibilidad | 24 lecturas a 50 cm, de 50,0 a 50,5 cm: 0,5 cm | <= 1 cm | <= 3 cm | `M2_M3_repetibilidad_y_tasa.csv` |
| M3 | Tasa de medicion | 16,7 lineas D por segundo (una cada 60 ms) | >= 15 Hz | >= 10 Hz | `M2_M3_repetibilidad_y_tasa.csv` |
| M4 | Error angular | 10 idas y vueltas 0-180: maximo 0,38 grados, promedio 0,21 | <= 1 | <= 3 | `M4_error_angular.csv`, `M4_idas_y_vueltas.ttl` |
| M5 | Tiempo de barrido | 4,42 s promedio en 14 barridos de 37 puntos (4,37 a 4,53 s) | <= 10 s | <= 20 s | `M5_tiempo_barrido.csv` |
| M6 | Robustez UART | 50 de 50 comandos correctos (35 validos y 15 invalidos) | 100 % | >= 95 % | `M6_envio_comandos.ttl`, `M6_log_uart.txt`, `M6_resultados.csv` |

Las macros `.ttl` se ejecutan desde Tera Term (Control > Macro) con la placa conectada.

## Pruebas de aceptacion (PA)

| Prueba | Estado | Evidencia |
| --- | --- | --- |
| PA-1 Arranque (< 3 s, bienvenida, temperatura valida y modo MAN) | Cumple: primera linea `D` a 127 ms, temperatura valida a 367 ms y modo MAN con distancia y temperatura en el LCD a 1,0 s (limite: 3 s) | `dia5_pa1_arranque_uart.png`, `dia5_pa1_arranque_lcd.jpg` |
| PA-2 `A`, `1`, `3`, `5`, `#` lleva el motor a 135 y el LCD lo muestra | Cumple | `dia1_angulo_135.jpg` |
| PA-3 Objeto a 50 cm durante 10 s (49 a 51 cm) | Cumple: 49,9 a 51,0 cm durante mas de 25 s | `M6_log_uart.txt` |
| PA-4 Apuntar al vacio (`---` en el LCD y el sistema sigue respondiendo) | Cumple: tras 5 lecturas sin eco entra en FALLA, como indica el enunciado, y la UART sigue respondiendo | `dia2_lcd_sin_eco.jpg`, `dia4_falla_sin_eco_uart.png` |
| PA-5 Barrido con 3 objetos (cada uno en su angulo, +-5 grados) | **Parcial:** se detectan 2 de 3 (aprox. 15 y 70 grados); el tercero queda pegado a la pared a una distancia casi igual y no hay contraste | `dia4_pa5_barrido_2_objetos.png`, `dia4_pa5_nota.txt` |
| PA-6 Mano bajo el umbral en ALARMA (suena el tono y el LED se pone rojo; al alejarla, se apagan) | Cumple | `dia3_alarma_on_off_uart.png`, `dia3_alarma_led_rojo.jpg` |
| PA-7 SW2 durante un barrido (el motor se detiene y entra en FALLA; RESET lo recupera) | Cumple: SW2 corta el barrido (a 85 grados), el motor se detiene, el LCD muestra FALLA y `RESET` vuelve a MAN | `dia5_pa7_sw2_barrido.png`, `dia5_pa7_falla_lcd.jpg`, `dia5_pa7_reset.png` |

## Estado

- [x] Dia 1: UART, teclado, LCD
- [x] Dia 2: HC-SR04 y temperatura (NTC)
- [x] Dia 3: motor paso a paso, ADC y DAC, zumbador, SW2
- [x] Dia 4: telemetria, modo SCAN, FALLA, barrido de prueba con objetos
- [x] Dia 5: integracion y metricas M1 a M6 (datos en `docs/metricas/`)
- [ ] Dia 6: demo y entrega
