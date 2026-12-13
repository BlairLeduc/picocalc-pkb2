CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -I firmware/picocalc_keyboard
SANITIZE ?= -fsanitize=address,undefined

ARDUINO_CLI ?= arduino-cli
ARDUINO_STATE ?= $(CURDIR)/build/arduino
STM32_CORE = 2.10.0
STM32_INDEX = https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json
FQBN = STMicroelectronics:stm32:GenF1:pnum=GENERIC_F103R8TX,upload_method=serialMethod
XPOWERS_DIR = $(ARDUINO_STATE)/user/libraries/XPowersLib
XPOWERS_REV = 4744c7e6a5fc57e72996dbae0cd3b1a7e5299bb6
ARDUINO = ARDUINO_DIRECTORIES_DATA="$(ARDUINO_STATE)/data" \
          ARDUINO_DIRECTORIES_DOWNLOADS="$(ARDUINO_STATE)/downloads" \
          ARDUINO_DIRECTORIES_USER="$(ARDUINO_STATE)/user" "$(ARDUINO_CLI)"

SRC = firmware/picocalc_keyboard/device.c \
      firmware/picocalc_keyboard/fifo.c \
      firmware/picocalc_keyboard/keymap.c

.PHONY: test firmware-toolchain firmware clean

test:
	$(CC) $(CFLAGS) $(SANITIZE) $(SRC) test/test_device.c -o test/test_device
	test/test_device

firmware-toolchain:
	$(ARDUINO) core install STMicroelectronics:stm32@$(STM32_CORE) --additional-urls "$(STM32_INDEX)"
	mkdir -p "$(XPOWERS_DIR)"
	git -C "$(XPOWERS_DIR)" init
	git -C "$(XPOWERS_DIR)" fetch --depth=1 https://github.com/cuu/XPowersLib.git $(XPOWERS_REV)
	git -C "$(XPOWERS_DIR)" switch --detach FETCH_HEAD

firmware:
	@test "$$($(ARDUINO) core list | awk '$$1 == "STMicroelectronics:stm32" {print $$2}')" = "$(STM32_CORE)" || { echo "Run make firmware-toolchain to install STM32duino $(STM32_CORE)."; exit 1; }
	@test "$$(git -C "$(XPOWERS_DIR)" rev-parse --verify HEAD 2>/dev/null)" = "$(XPOWERS_REV)" && git -C "$(XPOWERS_DIR)" diff --quiet HEAD -- || { echo "Run make firmware-toolchain to install the pinned XPowersLib."; exit 1; }
	$(ARDUINO) compile --fqbn "$(FQBN)" --libraries "$(ARDUINO_STATE)/user/libraries" \
		--output-dir "$(CURDIR)/build/firmware" firmware/picocalc_keyboard

clean:
	rm -f test/test_device
