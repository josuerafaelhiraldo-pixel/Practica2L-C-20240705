/* fmt.h - Escritura acotada de texto y de decimales, sin printf ni float.
 * Funciones puras: no usan el HAL, por eso se prueban en el PC.
 *
 * Uso: se reserva un arreglo de (capacidad + 1) bytes, se inicia con Fmt_Init(o, buf, capacidad),
 * se escribe y al final Fmt_Terminate() agrega el NUL. Si algo no cabe, el resto se descarta y
 * Fmt_Ok() devuelve false. */
#ifndef FMT_H
#define FMT_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    char *start;
    char *p;
    char *end;
    bool  ok;
} FmtOut;

void     Fmt_Init(FmtOut *o, char *buf, uint16_t capacity);
void     Fmt_Char(FmtOut *o, char c);
void     Fmt_Str(FmtOut *o, const char *s);
void     Fmt_U32(FmtOut *o, uint32_t v);
/* Decimas con una cifra decimal: 900 -> "90.0", -55 -> "-5.5". Con minInt = 3 el entero lleva
 * ceros a la izquierda: 900 -> "090.0". */
void     Fmt_Tenths(FmtOut *o, int32_t tenths, uint8_t minInt);
/* Agrega espacios hasta que lo escrito mida 'width' caracteres. */
void     Fmt_PadTo(FmtOut *o, uint8_t width);
void     Fmt_Terminate(FmtOut *o);
uint16_t Fmt_Len(const FmtOut *o);     /* caracteres escritos */
bool     Fmt_Ok(const FmtOut *o);

#endif /* FMT_H */
