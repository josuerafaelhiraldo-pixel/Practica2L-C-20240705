/* app_config.h - Configuracion de SonarStep (NUCLEO-F446RE).
 * Periodos, limites y opciones en un solo lugar. No incluye el HAL: asi los modulos
 * puros (cmd, line, fmt) se pueden probar en el PC. Los pines estan en main.h (CubeMX). */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* ---- Tiempos. Base de tiempo: TIM6 a 1 kHz ---- */
#define APP_TICK_MS_PERIOD      1U      /* las tareas de 1 ms (teclado y LCD) corren cada 1 ms */
#define APP_UI_PERIOD_MS        100U    /* el LCD se refresca desde la aplicacion cada 100 ms */
#define APP_SPLASH_MS           1000U   /* pantalla de bienvenida al encender */
#define APP_MSG_MS              1000U   /* mensajes cortos en el LCD (valor fuera de rango) */

/* ---- Angulo: se guarda en decimas de grado (0 a 1800) ---- */
#define APP_ANG_MAX_TENTHS      1800
#define APP_ANG_DEFAULT_TENTHS  0

/* ---- Valores provisionales hasta tener los modulos reales ---- */
#define APP_THR_DEFAULT_CM      50      /* umbral de alarma (luego lo da el potenciometro) */
#define APP_TEMP_DEFAULT_TENTHS 200     /* 20,0 C (luego lo da el NTC) */

/* ---- Teclado 4x4 (GPIO-01) ----
 * Se mira una fila por llamada de 1 ms: un barrido completo dura 4 ms. Una tecla se acepta
 * cuando KP_STABLE_SCANS barridos seguidos dan lo mismo: (7 - 1) * 4 ms = 24 ms >= 20 ms. */
#define KP_ROWS                 4U
#define KP_COLS                 4U
#define KP_ROW_PERIOD_MS        1U
#define KP_STABLE_SCANS         7U
#define KP_QUEUE_SIZE           8U      /* teclas pendientes de leer */
#define KP_MIN_DEBOUNCE_MS      20U

/* Mapa fila x columna. Fila 1 = KP_R1 ... columna 1 = KP_C1. Si tu teclado queda
 * conectado en otro orden, solo se cambia esta tabla. */
#define KP_KEYMAP \
    { { '1', '2', '3', 'A' }, \
      { '4', '5', '6', 'B' }, \
      { '7', '8', '9', 'C' }, \
      { '*', '0', '#', 'D' } }

/* ---- LCD 16x2 HD44780 con modulo PCF8574 (GPIO-02, I2C-01) ---- */
#define LCD_COLS                16U
#define LCD_ROWS                2U
#define LCD_ADDR_A              0x27U   /* direccion de 7 bits mas comun del PCF8574 */
#define LCD_ADDR_B              0x3FU   /* direccion de 7 bits del PCF8574A */
#define LCD_POWERON_MS          50U     /* espera inicial antes de la secuencia de arranque */
#define LCD_MAX_ERR             4U      /* errores I2C seguidos antes de declarar FALLA del LCD */
#define LCD_XFER_TIMEOUT_MS     20U     /* una transferencia no puede tardar mas que esto */
#define LCD_RETRY_MS            1000U   /* con el LCD en falla, se reintenta cada 1 s */

/* ---- HC-SR04 (distancia): TRIG por GPIO, ECHO por captura de TIM3 canal 1 a 1 MHz ---- */
#define HC_PERIOD_MS            60U     /* entre disparos (la hoja de datos pide 60 ms o mas) */
#define HC_TIMEOUT_MS           30U     /* sin flanco de bajada en este tiempo: sin eco */
#define HC_TRIG_US              12U     /* ancho del pulso de disparo (minimo 10 us) */
#define HC_TRIG_GUARD           5000U   /* vueltas maximas de la espera del pulso: menos de 1 ms aunque TIM3 no corra */
#define HC_MIN_ECHO_US          100U    /* un eco mas corto no es un objeto real (menos de 2 cm) */
#define HC_MAX_ECHO_US          24000U  /* un eco mas largo esta fuera de rango (mas de 4 m) */

/* ---- Temperatura: NTC de 10 k en divisor con una resistencia fija de 10 k ----
 * 3V3 - R fija - A1 - NTC - GND. Se mide la relacion, asi que no depende de la referencia del ADC. */
#define NTC_R_FIXED_OHM         10000U
#define NTC_R0_OHM              10000U  /* resistencia del NTC a 25 C */
#define NTC_BETA                3950U   /* constante B tipica del NTC de 10 k (se ajusta al calibrar) */
#define NTC_SAMPLE_MS           20U     /* una muestra del ADC cada 20 ms */
#define NTC_WINDOW              16U     /* muestras del promedio (ventana de 320 ms) */
#define NTC_RAW_MIN             100U    /* por debajo: NTC en corto (o mas de 130 C) */
#define NTC_RAW_MAX             3800U   /* por encima: NTC desconectado (o menos de -23 C) */
#define NTC_FAULT_SAMPLES       10U     /* evaluaciones seguidas malas (200 ms) para declarar falla */
#define NTC_OK_SAMPLES          10U     /* evaluaciones seguidas buenas para declarar recuperado */

/* ---- UART (UART-01): USART2, 115200 8N1 ---- */
#define APP_LINE_MAX            32U     /* caracteres por linea, sin el terminador */
#define APP_RX_BUF_SIZE         128U    /* potencia de 2 */
#define APP_TX_BUF_SIZE         512U    /* potencia de 2 */
#define APP_LINE_OUT_MAX        64U     /* mayor respuesta a un comando (dato + OK) */

/* ---- Depuracion por UART ----
 * Con 1, el programa escribe lineas que empiezan con '#' (comentarios para humanos): la tecla
 * pulsada y los cambios de estado del LCD. Pasar a 0 antes de la entrega: asi la UART solo
 * habla el protocolo del reto. */
#ifndef APP_DEBUG
#define APP_DEBUG               1
#endif

/* ---- Comprobaciones en tiempo de compilacion ---- */
_Static_assert(((KP_STABLE_SCANS - 1U) * KP_ROWS * KP_ROW_PERIOD_MS) >= KP_MIN_DEBOUNCE_MS,
               "GPIO-01: el antirrebote del teclado debe ser de al menos 20 ms");
_Static_assert((APP_RX_BUF_SIZE & (APP_RX_BUF_SIZE - 1U)) == 0U, "APP_RX_BUF_SIZE debe ser potencia de 2");
_Static_assert((APP_TX_BUF_SIZE & (APP_TX_BUF_SIZE - 1U)) == 0U, "APP_TX_BUF_SIZE debe ser potencia de 2");
_Static_assert((KP_QUEUE_SIZE & (KP_QUEUE_SIZE - 1U)) == 0U, "KP_QUEUE_SIZE debe ser potencia de 2");
_Static_assert(KP_ROWS * KP_COLS <= 16U, "la matriz del teclado cabe en 16 bits");
_Static_assert(HC_TIMEOUT_MS < HC_PERIOD_MS, "el eco debe terminar antes del siguiente disparo");
_Static_assert((HC_MAX_ECHO_US / 1000U) < HC_TIMEOUT_MS, "un eco valido debe caber en el tiempo limite");
_Static_assert(HC_MAX_ECHO_US < 65536U, "el contador de 16 bits de TIM3 debe poder medir el eco");
_Static_assert(NTC_RAW_MIN < NTC_RAW_MAX, "ventana valida del NTC");
_Static_assert(NTC_WINDOW >= 2U, "el promedio del NTC necesita al menos 2 muestras");

#endif /* APP_CONFIG_H */
