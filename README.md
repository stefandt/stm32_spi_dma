# STM32F4 C++20 Bare-Metal CMake Project (SPI1 + DMA2 + EXTI DRDY)

Самодостатній шаблон проєкту для компіляції C++ прошивки під STM32 (зокрема STM32F405xx / Cortex-M4F) на Windows напряму через **Arm GNU Toolchain (`arm-none-eabi-g++`)**, **CMake** та **Ninja** — без залежності від плагінів STM32Cube для VS Code.

## Структура проєкту

- `CMakeLists.txt` — конфігурація збірки під Cortex-M4F (`-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard`), прапори C++20 та автоматична генерація `.elf`, `.hex`, `.bin`.
- `CMakePresets.json` — пресети `debug` та `release` для VS Code CMake Tools і консолі.
- `cmake/arm-none-eabi-gcc.cmake` — toolchain-файл із пошуком `arm-none-eabi-g++` у `PATH` і стандартних каталогах Windows.
- `linker/STM32F405RGTx_FLASH.ld` — скрипт лінкера (1024 KB Flash, 128 KB SRAM, 64 KB CCMRAM).
- `startup/startup_stm32f405xx.s` — таблиця векторів переривань (включно з `EXTI0_IRQHandler` та `DMA2_Stream0_IRQHandler`) і код старту.
- `third_party/cmsis/` — мінімальні заголовки регістрів CMSIS для автономної збірки (за потреби можна замінити на повний пакет `STM32CubeF4`).
- `src/` — драйвер опитування IMU по `SPI1` + `DMA2` (`15` байт по перериванню `DRDY` на `EXTI0`), заглушки системних викликів `syscalls.cpp` та точка входу `main.cpp`.

## Швидке встановлення інструментів на Windows

```powershell
winget install Arm.GnuArmEmbeddedToolchain Kitware.CMake Ninja-build.Ninja
```

## Збірка в терміналі або VS Code

1. Відкрийте розпаковану папку у VS Code (або в PowerShell).
2. Виконайте конфігурацію та компіляцію:

```powershell
cmake --preset debug
cmake --build --preset debug
```

Готові файли з’являться у `build/debug/`:
- `stm32f4_spi_dma_cpp.elf`
- `stm32f4_spi_dma_cpp.hex`
- `stm32f4_spi_dma_cpp.bin`
- `stm32f4_spi_dma_cpp.map`
