# Pruebas en el PC (gcc). No hacen falta para compilar el firmware: sirven para comprobar
# la logica (comandos, formato, distancia, teclado, LCD, HC-SR04, NTC) sin la placa.
#   make test
CORE   = ../Practica2L/Core
CC     = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wshadow -I$(CORE)/Inc -Istub

PURE = $(CORE)/Src/app/cmd.c $(CORE)/Src/app/line.c $(CORE)/Src/app/fmt.c $(CORE)/Src/app/sonic.c
APP  = $(CORE)/Src/app/app.c $(CORE)/Src/app/sched.c $(PURE) \
       $(CORE)/Src/drivers/keypad.c $(CORE)/Src/drivers/lcd.c

.PHONY: test clean
test: test_pure test_keypad test_lcd test_hcsr04 test_ntc test_stepper test_stepper_inv test_sw2 test_rgb test_rgb_anodo test_pot test_dacout test_app test_app_dbg test_scan test_scan_dbg
	./test_pure
	./test_keypad
	./test_lcd
	./test_hcsr04
	./test_ntc
	./test_stepper
	./test_stepper_inv
	./test_sw2
	./test_rgb
	./test_rgb_anodo
	./test_pot
	./test_dacout
	./test_app
	./test_app_dbg
	./test_scan
	./test_scan_dbg

test_pure:   test_pure.c   $(PURE)
	$(CC) $(CFLAGS) -o $@ $^
test_keypad: test_keypad.c $(CORE)/Src/drivers/keypad.c
	$(CC) $(CFLAGS) -o $@ $^
test_lcd:    test_lcd.c    $(CORE)/Src/drivers/lcd.c
	$(CC) $(CFLAGS) -o $@ $^
test_hcsr04: test_hcsr04.c $(CORE)/Src/drivers/hcsr04.c
	$(CC) $(CFLAGS) -o $@ $^
test_ntc:    test_ntc.c    $(CORE)/Src/drivers/ntc.c
	$(CC) $(CFLAGS) -o $@ $^ -lm
test_stepper: test_stepper.c $(CORE)/Src/drivers/stepper.c
	$(CC) $(CFLAGS) -o $@ $^
test_stepper_inv: test_stepper.c $(CORE)/Src/drivers/stepper.c
	$(CC) $(CFLAGS) -DSTEP_DIR_INVERT=1 -o $@ $^
test_sw2:    test_sw2.c    $(CORE)/Src/drivers/sw2.c
	$(CC) $(CFLAGS) -o $@ $^
test_rgb:    test_rgb.c    $(CORE)/Src/drivers/rgb.c
	$(CC) $(CFLAGS) -o $@ $^
test_rgb_anodo: test_rgb.c $(CORE)/Src/drivers/rgb.c
	$(CC) $(CFLAGS) -DRGB_COMMON_ANODE=1 -o $@ $^
test_pot:    test_pot.c    $(CORE)/Src/drivers/pot.c
	$(CC) $(CFLAGS) -o $@ $^
test_dacout: test_dacout.c $(CORE)/Src/drivers/dacout.c
	$(CC) $(CFLAGS) -o $@ $^
test_app:    test_app.c sim_lcd.inc $(APP)
	$(CC) $(CFLAGS) -DAPP_DEBUG=0 -DAPP_TELEMETRY_MAN=0 -o $@ test_app.c $(APP)
test_app_dbg: test_app.c sim_lcd.inc $(APP)
	$(CC) $(CFLAGS) -DAPP_DEBUG=1 -DAPP_TELEMETRY_MAN=0 -o $@ test_app.c $(APP)
test_scan:   test_scan.c sim_lcd.inc $(APP)
	$(CC) $(CFLAGS) -DAPP_DEBUG=0 -o $@ test_scan.c $(APP)
test_scan_dbg: test_scan.c sim_lcd.inc $(APP)
	$(CC) $(CFLAGS) -DAPP_DEBUG=1 -o $@ test_scan.c $(APP)

clean:
	rm -f test_pure test_keypad test_lcd test_hcsr04 test_ntc test_stepper test_stepper_inv test_sw2 test_rgb test_rgb_anodo test_pot test_dacout test_app test_app_dbg test_scan test_scan_dbg
