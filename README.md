# Practica 2 - SonarStep (NUCLEO-F446RE)

Josue Hiraldo - Matricula 20240705 - Microcontroladores, ITLAVIRTUAL

Sonar con HC-SR04 montado sobre un motor paso a paso 28BYJ-48. Teclado 4x4, LCD 16x2 por I2C,
umbral por potenciometro (ADC), voltaje proporcional y tono de alarma (DAC), protocolo por UART.

## Plataforma

- Placa: NUCLEO-F446RE (STM32F446RE), aprobada por el profesor en lugar de la FRDM-MCXA156.
- Reloj: HSI 16 MHz -> PLL -> 84 MHz. Tick de 1 ms con TIM6.
- IDE: STM32CubeIDE + STM32CubeMX (HAL).

## Mapa de pines

| Funcion | Pin | Header | Periferico / modo |
| --- | --- | --- | --- |
| UART al PC | PA2 (TX), PA3 (RX) | D1, D0 | USART2, 115200 8N1, RX por interrupcion |
| LCD I2C | PB9 (SDA), PB8 (SCL) | D14, D15 | I2C1, 400 kHz |
| Teclado, filas | PB10, PA8, PA9, PC7 | D6, D7, D8, D9 | GPIO salida |
| Teclado, columnas | PB0, PC1, PC0, PB6 | A3, A4, A5, D10 | GPIO entrada, pull-up |
| Motor IN1..IN4 | PA10, PB3, PB5, PB4 | D2, D3, D4, D5 | GPIO salida, pasos por TIM7 |
| HC-SR04 TRIG | PA7 | D11 | GPIO salida |
| HC-SR04 ECHO | PA6 | D12 | TIM3 CH1, captura a 1 MHz (divisor 1k/2k) |
| Potenciometro | PA0 | A0 | ADC1 canal 0 |
| NTC 10k | PA1 | A1 | ADC1 canal 1 |
| DAC (voltaje y tono) | PA4 | A2 | DAC1 canal 1 |
| SW2 | PC13 | B1 de la placa | EXTI, flanco de bajada |
| LED RGB | PB13, PB14, PB15 | CN10 | GPIO salida |

(Se actualiza si el cableado cambia.)

## Estructura del codigo

```
Practica2L/               proyecto de STM32CubeIDE
  Practica2L.ioc          configuracion de CubeMX
  Core/
    Src/
      main.c              generado por CubeMX + llamadas a la app
      drivers/            tick, keypad, lcd, hcsr04, stepper, ntc, ...
      app/                maquina de estados, comandos, protocolo
    Inc/
  Drivers/                HAL y CMSIS (generado)
tests/                    pruebas en el PC (gcc): comandos, formato, distancia, teclado, LCD
README.md
.gitignore
```

Las interrupciones solo capturan datos o ponen banderas; el procesamiento va en el bucle principal.

## Compilar y cargar

1. En STM32CubeIDE: File > Open Projects from File System y elegir la carpeta `Practica2L` de este repositorio.
2. Build (Ctrl+B) y Run/Debug con ST-LINK. Flags de compilacion: `-Wall -Wextra`.
3. Consola serie del PC: 115200 8N1 (puerto ST-LINK Virtual COM).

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

Las lineas que empiezan con `#` son comentarios para una persona, no son parte del protocolo. Con
`APP_DEBUG = 1` (`app_config.h`) el programa agrega tecla pulsada, estado del LCD y, cada segundo,
`# HC us=<eco en us> ntc=<lectura cruda del ADC>` (`us=0` significa sin eco). Se pone en 0 antes de la entrega.
Los avisos del NTC (`# WARN ...` y `# INFO ...`) salen siempre.

## Hardware: notas de seguridad

- ECHO del HC-SR04 pasa por divisor 1k/2k antes de entrar al MCU (5 V -> 3,3 V).
- Tierras en comun entre placa, sensor, motor y modulo LCD.
- Modulo LCD (backpack I2C): medido con VCC a 5 V, SDA y SCL en reposo quedan en 4,95 V (pull-ups del
  backpack a VCC). Para no llevar 5 V a pines del MCU, el modulo se alimenta con 3V3 y el bus queda en
  3,29 V (medido). El contraste es bajo pero legible (ajuste con el trimmer del backpack). Si el profesor
  confirma otra solucion (convertidor de nivel y 5 V), se cambia y se anota aqui.
- HC-SR04 alimentado a 5 V (CN6 pin 5). Distancia con compensacion por temperatura:
  v = 331,3 + 0,606 T (m/s), d = t * v / 2.
- NTC 10k en divisor con resistencia fija de 10k (3V3 - 10k - PA1 - NTC - GND), alimentado a 3V3 junto con la LCD.
  Conversion con la ecuacion Beta (B = 3950, R0 = 10k a 25 C), promedio de 16 muestras cada 20 ms. Sin calibrar
  contra un termometro de referencia. Si la lectura queda fuera de rango (cable suelto o corto) durante 10
  evaluaciones seguidas se usa 20,0 C y se avisa por UART; al volver 10 lecturas buenas se avisa la recuperacion.
- Corriente medida del motor: (pendiente).

## Evidencias

Todas en `docs/evidencias/`:

| Archivo | Que muestra |
| --- | --- |
| `dia1_uart.png` | UART sin LCD conectado: `HOLA` -> `ERR 1`, `GOTO 200` -> `ERR 2`, `GOTO 90` -> `OK`, `STATUS` -> `S,MAN,90.0,50,20.0` |
| `dia1_lcd_ready.png` | Consola serie: `# LCD READY 0x27` |
| `dia1_lcd_pantalla.jpg` | LCD en marcha: `MAN ANG:000.0` y `D:---.-cm T:20.0` |
| `dia1_teclado_16.png` | Las 16 teclas en orden (`1 2 3 A 4 5 6 B 7 8 9 C * 0 # D`), una linea por pulsacion |
| `dia1_angulo_135.jpg` | Entrada `A`, `1`, `3`, `5`, `#`: la pantalla muestra `MAN ANG:135.0` |
| `dia2_uart_meas_temp_status.png` | Objeto a 20 cm: `# HC us=1167..1169`, `MEAS` -> `D,...,20.4,30.5`, `TEMP` -> `T,30.5,349.8`, `STATUS` -> `S,MAN,0.0,50,30.6`, todos con `OK` |
| `dia2_lcd_20cm.jpg` | LCD con objeto a 20 cm: `D: 20.4cm`, `T:30.5` |
| `dia2_ntc_falla_recuperacion.png` | NTC sin alimentacion: `ntc` cae a 3-9, `# WARN NTC sin lectura valida: se usa 20.0 C`; al reconectar `# INFO NTC recuperado` |
| `dia2_lcd_sin_eco.jpg` | LCD con ECHO desconectado: `D:---.-cm` |
| `dia2_uart_sin_eco.png` | ECHO desconectado: `# HC us=0` (un eco espurio aislado de 4837 us por el cable flotante) |

## Metricas y pruebas

(Pendiente: datos en bruto en `docs/metricas/`.)

Pruebas de aceptacion en la placa:

- [x] PA-2: `A`, `1`, `3`, `5`, `#` deja `MAN ANG:135.0` en la pantalla y `STATUS` responde `S,MAN,135.0,50,20.0`
      (`docs/evidencias/dia1_angulo_135.jpg`).
- [x] Teclas `A`, `B`, `C` cambian el modo a `MAN`, `SCN`, `ALM` en la fila de arriba.
- [x] Distancia (Dia 2): objeto a 20 cm medido con regla -> 20,4 cm en LCD y en `MEAS` (error de 0,4 cm).
- [x] Sin eco: la LCD muestra `---.-` y `us=0` (`dia2_lcd_sin_eco.jpg`, `dia2_uart_sin_eco.png`).
- [x] Falla del NTC: aviso por UART, la LCD usa 20,0 C; recuperacion al reconectar (`dia2_ntc_falla_recuperacion.png`).
- [ ] PA-1: tiempo de arranque hasta la pantalla `MAN` (falta medirlo en la placa).

## Estado

- [x] Dia 1: UART, teclado, LCD (codigo probado en el PC y en la placa el 2 de diciembre; ver Evidencias)
- [x] Dia 2: HC-SR04 y temperatura (probado en la placa el 2 de diciembre; ver Evidencias)
- [ ] Dia 3: motor paso a paso
- [ ] Dia 4: ADC y DAC
- [ ] Dia 5: integracion y metricas
- [ ] Dia 6: demo y entrega
