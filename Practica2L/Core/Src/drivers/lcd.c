/* lcd.c - Driver del LCD HD44780 (4 bits) por PCF8574 y I2C1, sin esperas (GPIO-02, I2C-01).
 *
 * Contextos:
 *   main : Lcd_Init, Lcd_Service, Lcd_SetLine, Lcd_PutText
 *   ISR  : HAL_I2C_MasterTxCpltCallback y HAL_I2C_ErrorCallback (solo cambian s_xfer)
 *
 * Cada caracter o comando se manda como UNA transferencia I2C de 3 bytes por nibble (dato, dato
 * con E en alto, dato con E en bajo). A 400 kHz una transferencia de 7 bytes dura unos 160 us,
 * mucho menos que el periodo de 1 ms del servicio. */
#include "lcd.h"
#include "app_config.h"
#include "i2c.h"            /* hi2c1 y MX_I2C1_Init (los genera CubeMX) */
#include "stm32f4xx_hal.h"

#include <stdbool.h>

/* Bits del PCF8574 */
#define PCF_RS      0x01U
#define PCF_E       0x04U
#define PCF_BL      0x08U   /* luz de fondo siempre encendida */

/* Comandos del HD44780 */
#define LCD_CMD_CLEAR       0x01U
#define LCD_CMD_ENTRY       0x06U   /* cursor a la derecha, sin desplazar */
#define LCD_CMD_DISPLAY_ON  0x0CU   /* pantalla encendida, sin cursor */
#define LCD_CMD_DISPLAY_OFF 0x08U
#define LCD_CMD_FUNCTION    0x28U   /* 4 bits, 2 lineas, 5x8 */
#define LCD_CMD_SET_DDRAM   0x80U

typedef enum {
    STEP_NIBBLE = 0,    /* solo medio byte (los primeros pasos, con el LCD aun en 8 bits) */
    STEP_CMD            /* byte completo de comando */
} StepKind;

typedef struct {
    StepKind kind;
    uint8_t  value;
    uint8_t  waitMs;    /* espera despues de este paso, en llamadas de 1 ms */
} InitStep;

/* Secuencia de arranque del manual del HD44780 para el modo de 4 bits. */
static const InitStep k_init[] = {
    { STEP_NIBBLE, 0x30U, 5U },
    { STEP_NIBBLE, 0x30U, 1U },
    { STEP_NIBBLE, 0x30U, 1U },
    { STEP_NIBBLE, 0x20U, 1U },                       /* pasa a 4 bits */
    { STEP_CMD, LCD_CMD_FUNCTION,    1U },
    { STEP_CMD, LCD_CMD_DISPLAY_OFF, 1U },
    { STEP_CMD, LCD_CMD_CLEAR,       3U },            /* el borrado tarda unos 1,5 ms */
    { STEP_CMD, LCD_CMD_ENTRY,       1U },
    { STEP_CMD, LCD_CMD_DISPLAY_ON,  1U }
};
#define INIT_STEPS ((uint8_t)(sizeof(k_init) / sizeof(k_init[0])))

typedef enum {
    XFER_IDLE = 0,
    XFER_BUSY,
    XFER_OK,
    XFER_ERR
} Xfer;

typedef enum {
    PEND_NONE = 0,
    PEND_INIT,          /* paso de la secuencia de arranque */
    PEND_ADDR,          /* comando de posicion del cursor */
    PEND_CHAR           /* un caracter */
} Pend;

#define CELLS (LCD_COLS * LCD_ROWS)

static LcdState        s_state;
static uint8_t         s_addr;                  /* direccion de 7 bits */
static uint8_t         s_step;                  /* paso de arranque en curso */
static uint8_t         s_wait;                  /* llamadas de 1 ms que faltan para el siguiente paso */
static uint8_t         s_errs;                  /* errores seguidos */
static uint32_t        s_retryMs;               /* cuenta de ms en FAILED */

static volatile Xfer   s_xfer;                  /* lo escribe la ISR; main lo lee y lo limpia */
static uint8_t         s_busyMs;
static uint8_t         s_buf[8];                /* debe seguir intacto mientras dura la transferencia */

static Pend            s_pend;                  /* que se esta mandando */
static uint8_t         s_pendCell;
static char            s_pendCh;

static char            s_want[CELLS];           /* lo que la aplicacion quiere ver */
static char            s_have[CELLS];           /* lo que el LCD muestra */
static uint8_t         s_scan;                  /* desde donde buscar la proxima celda distinta */
static bool            s_curValid;              /* se conoce la posicion del cursor */
static uint8_t         s_curPos;                /* celda donde esta el cursor */

/* ---------------- Transferencias ---------------- */

/* Manda 'len' bytes por I2C1 con interrupciones. Devuelve false si el HAL no la acepto. */
static bool xfer_start(uint8_t len)
{
    s_xfer = XFER_BUSY;
    s_busyMs = 0U;
    if (HAL_I2C_Master_Transmit_IT(&hi2c1, (uint16_t)(s_addr << 1), s_buf, len) != HAL_OK) {
        s_xfer = XFER_ERR;
        return false;
    }
    return true;
}

/* Medio byte (nibble alto de 'n') con el pulso de E. 3 bytes. */
static bool send_nibble(uint8_t n)
{
    uint8_t d = (uint8_t)((n & 0xF0U) | PCF_BL);

    s_buf[0] = d;
    s_buf[1] = (uint8_t)(d | PCF_E);
    s_buf[2] = d;
    return xfer_start(3U);
}

/* Byte completo (rs = 0 comando, PCF_RS dato): nibble alto y luego bajo. 6 bytes. */
static bool send_byte(uint8_t b, uint8_t rs)
{
    uint8_t hi = (uint8_t)((b & 0xF0U) | PCF_BL | rs);
    uint8_t lo = (uint8_t)(((uint8_t)(b << 4) & 0xF0U) | PCF_BL | rs);

    s_buf[0] = hi;
    s_buf[1] = (uint8_t)(hi | PCF_E);
    s_buf[2] = hi;
    s_buf[3] = lo;
    s_buf[4] = (uint8_t)(lo | PCF_E);
    s_buf[5] = lo;
    return xfer_start(6U);
}

static uint8_t ddram_addr(uint8_t cell)
{
    uint8_t row = (uint8_t)(cell / LCD_COLS);
    uint8_t col = (uint8_t)(cell % LCD_COLS);

    return (uint8_t)(((row == 0U) ? 0x00U : 0x40U) + col);
}

/* ---------------- Arranque y fallas ---------------- */

static void begin_init(void)
{
    s_state = LCD_INIT;
    s_step = 0U;
    s_wait = (uint8_t)LCD_POWERON_MS;
    s_errs = 0U;
    s_xfer = XFER_IDLE;
    s_pend = PEND_NONE;
    s_curValid = false;
}

/* Reinicia el periferico I2C1 (por si el bus quedo trabado) y vuelve a empezar. */
static void i2c_recover(void)
{
    (void)HAL_I2C_DeInit(&hi2c1);
    MX_I2C1_Init();
}

static void enter_failed(void)
{
    s_state = LCD_FAILED;
    s_retryMs = 0U;
    s_xfer = XFER_IDLE;
    s_pend = PEND_NONE;
}

/* Un error de transferencia (NACK, bus ocupado, tiempo agotado). */
static void on_error(void)
{
    s_xfer = XFER_IDLE;
    s_errs++;
    s_curValid = false;
    if (s_errs >= LCD_MAX_ERR) {
        enter_failed();
        return;
    }
    if ((s_state == LCD_INIT) && (s_step == 0U)) {
        /* Sin respuesta al primer paso: puede ser la otra direccion. */
        s_addr = (s_addr == LCD_ADDR_A) ? (uint8_t)LCD_ADDR_B : (uint8_t)LCD_ADDR_A;
        s_wait = 2U;
    } else if (s_state == LCD_INIT) {
        begin_init();               /* un error a mitad de la secuencia: se empieza de nuevo */
        s_errs = 1U;
    }
    /* En READY, la celda pendiente se vuelve a mandar sola: sigue distinta en s_have. */
}

/* La transferencia pendiente termino bien. */
static void on_done(void)
{
    s_xfer = XFER_IDLE;
    s_errs = 0U;

    switch (s_pend) {
    case PEND_INIT:
        s_step++;
        if (s_step >= INIT_STEPS) {
            uint8_t i;
            for (i = 0U; i < CELLS; i++) {
                s_have[i] = ' ';        /* el borrado dejo la pantalla en blanco */
            }
            s_curValid = true;
            s_curPos = 0U;
            s_scan = 0U;
            s_state = LCD_READY;
        }
        break;
    case PEND_ADDR:
        s_curValid = true;
        s_curPos = s_pendCell;
        break;
    case PEND_CHAR:
        s_have[s_pendCell] = s_pendCh;
        if (((s_pendCell + 1U) % LCD_COLS) == 0U) {
            s_curValid = false;         /* tras la ultima columna el cursor salta a una zona oculta */
        } else {
            s_curValid = true;
            s_curPos = (uint8_t)(s_pendCell + 1U);
        }
        s_scan = (uint8_t)((s_pendCell + 1U) % CELLS);
        break;
    default:
        break;
    }
    s_pend = PEND_NONE;
}

/* ---------------- Interfaz ---------------- */

void Lcd_Init(void)
{
    uint8_t i;

    for (i = 0U; i < CELLS; i++) {
        s_want[i] = ' ';
        s_have[i] = ' ';
    }
    s_addr = (uint8_t)LCD_ADDR_A;
    s_scan = 0U;
    begin_init();
}

void Lcd_SetLine(uint8_t row, const char *s)
{
    uint8_t col = 0U;

    if (row >= LCD_ROWS) {
        return;
    }
    while (col < LCD_COLS) {
        char ch = ' ';
        if (*s != '\0') {
            ch = ((*s >= 0x20) && (*s <= 0x7E)) ? *s : '?';
            s++;
        }
        s_want[(row * LCD_COLS) + col] = ch;
        col++;
    }
}

void Lcd_PutText(uint8_t row, uint8_t col, const char *s)
{
    if (row >= LCD_ROWS) {
        return;
    }
    while ((col < LCD_COLS) && (*s != '\0')) {
        s_want[(row * LCD_COLS) + col] = ((*s >= 0x20) && (*s <= 0x7E)) ? *s : '?';
        s++;
        col++;
    }
}

LcdState Lcd_GetState(void)
{
    return s_state;
}

uint8_t Lcd_GetAddr(void)
{
    return s_addr;
}

void Lcd_Service(void)
{
    /* En falla: cada LCD_RETRY_MS se reinicia el bus y se prueba de nuevo. */
    if (s_state == LCD_FAILED) {
        s_retryMs++;
        if (s_retryMs >= LCD_RETRY_MS) {
            i2c_recover();
            s_addr = (s_addr == LCD_ADDR_A) ? (uint8_t)LCD_ADDR_B : (uint8_t)LCD_ADDR_A;
            begin_init();
        }
        return;
    }

    /* Resultado de la transferencia anterior. */
    if (s_xfer == XFER_BUSY) {
        s_busyMs++;
        if (s_busyMs >= LCD_XFER_TIMEOUT_MS) {
            i2c_recover();          /* la ISR no llego: el bus esta trabado */
            on_error();
        }
        return;
    }
    if (s_xfer == XFER_OK) {
        on_done();
    } else if (s_xfer == XFER_ERR) {
        on_error();
        if (s_state == LCD_FAILED) {
            return;
        }
    }

    if (s_wait > 0U) {
        s_wait--;
        return;
    }

    if (s_state == LCD_INIT) {
        const InitStep *st = &k_init[s_step];
        bool ok;

        s_pend = PEND_INIT;
        ok = (st->kind == STEP_NIBBLE) ? send_nibble(st->value) : send_byte(st->value, 0U);
        if (ok) {
            s_wait = st->waitMs;
        }
        return;
    }

    /* READY: se busca la siguiente celda que cambio, empezando por donde se quedo. */
    {
        uint8_t i;

        for (i = 0U; i < CELLS; i++) {
            uint8_t cell = (uint8_t)((s_scan + i) % CELLS);

            if (s_want[cell] != s_have[cell]) {
                s_pendCell = cell;
                if ((!s_curValid) || (s_curPos != cell)) {
                    s_pend = PEND_ADDR;
                    (void)send_byte((uint8_t)(LCD_CMD_SET_DDRAM | ddram_addr(cell)), 0U);
                } else {
                    s_pend = PEND_CHAR;
                    s_pendCh = s_want[cell];
                    (void)send_byte((uint8_t)s_pendCh, PCF_RS);
                }
                return;
            }
        }
    }
}

/* ---------------- Callbacks del HAL (contexto de ISR) ---------------- */

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c == &hi2c1) {
        s_xfer = XFER_OK;
    }
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c == &hi2c1) {
        s_xfer = XFER_ERR;
    }
}
