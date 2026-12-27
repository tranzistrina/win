# inh Desk ARM64 — M1.1: собственные исключения EL1 и generic timer

**Экспериментальное нативное ARM64 ядро, не Microsoft Windows и ещё не Win16-compatible OS.** Этот этап развивает M1.0, но не заменяет интерактивный UEFI-десктоп M0.1. Исходники исторических Windows/IBM, их ресурсы и бинарные файлы в проекте не использовались.

## Что добавлено

- Загрузка с AArch64 UEFI PE32+ `EFI/BOOT/BOOTAA64.EFI` через реальную El Torito CD-запись; после успешного `ExitBootServices` управление передаётся собственному стеку и раннему ядру, как в M1.0. В тесте ядро запускается в EL1h. Если уровень не EL1, специальные EL1-тесты не выполняются, результат показывается как не пройденный.
- `src/vectors.S`: собственная таблица EL1 на 16 векторов по 128 байт, общая длина и выравнивание 2048 байт. Установка `VBAR_EL1` с чтением значения обратно; проверка `SPSel=1` и маски DAIF. Все общие регистры x0–x30 сохраняются на собственном 16-байт выровненном стеке; сохраняются ELR_EL1, SPSR_EL1, ESR_EL1, FAR_EL1. Код обработчика компилируется без SIMD/FP-регистров. Контекст PSTATE восстанавливается через SPSR_EL1 и ERET. Отдельного контекста FP/SIMD ещё нет.
- `src/exceptions.h`: только один заранее ожидаемый `BRK #0x361` в конкретной инструкции EL1h допускает продолжение работы. Проверяются номер вектора current EL with SPx sync (4), класс ESR.EC=0x3C, IL, immediate, ELR, SPSR (EL1h и DAIF), выравнивание frame. Обработчик увеличивает ELR на четыре байта и выполняет ERET. Assembly probe проверяет восстановление выборки из caller/callee-saved GPR, LR и NZCV. Любое другое исключение выводит диагностические регистры через доступный raw UART и останавливается в WFE; автоматическое продолжение для неизвестных ошибок запрещено.
- Архитектурный virtual generic timer: читаются `CNTFRQ_EL0`, `CNTVCT_EL0`; выполняются два теста 5 и 20 мс с `CNTV_TVAL_EL0`, `CNTV_CTL_EL0` в режиме ENABLE|IMASK. Проверяются истечение периода (ISTATUS), фактические тики и отключение после каждого теста. Это **считывание статуса маскированного таймера, не обработка IRQ**. Все исключения IRQ/GIC пока замаскированы.
- Независимая диагностика после EBS через прямой framebuffer и PL011 по адресу, обнаруженному в проверенной ACPI SPCR; никакого UEFI I/O или захардкоженного адреса UART после EBS.

## Фактические испытания

Стенд QEMU 10.0.13 AArch64 `virt`, Cortex-A72 (TCG), 256 MiB, AAVMF/EDK2 2025.02, ramfb, виртуальный CD-ROM без подключённого системного диска и без сети. Обновлённый ISO не проверен непосредственно на VMware Fusion. Необходим линейный framebuffer GOP: при PixelBltOnly ранняя загрузка завершится до ExitBootServices.

| Проверка | Реальный результат |
|---|---|
| Строгая компиляция (LLVM 19.1.7), независимый разбор El Torito/FAT16/PE32+ | PASS |
| Повторная сборка в свежем каталоге | Побайтово идентичные ISO и EFI |
| Реальная холодная загрузка ISO и framebuffer после EBS | PASS |
| Арена из 16 выделенных страниц и проверка её исчерпания | PASS |
| Own vector table | VBAR_EL1=0x4E6B4800, 2048 байт, выровнена, EL1h SPSEL=1, DAIF masked |
| BRK/ERET | ESR=0xF2000361, ELR=0x4E6B51D0, SPSR=0x600003C5; проверка sampled GPR + NZCV PASS |
| Masked generic timer (CNTFRQ=62500000 Гц) | 312500 → 314959 тиков (~5.039 мс); 1250000 → 1260380 (~20.166 мс), оба PASS без IRQ |
| Отрицательный тест, отдельная сборка с M11_NEGATIVE_TEST | BRK #0x362 (не вооружён) зафиксирован как M11 UNEXPECTED EXCEPTION, выполнение не возвращалось к нормальному потоку |
| Диагностика | 83 memory descriptors, 222 MiB conventional memory, EL1; скрин 800×600 и raw UART согласуются |

[Реальный скриншот](evidence/kernel.png), [stdout тестов](evidence/kernel-test.txt), [raw serial](evidence/serial.log), [отрицательный тест](evidence/negative/test.txt) и [raw serial отрицательного теста](evidence/negative/serial.log), [разбор ISO](evidence/layout.txt), [сравнение сборок](evidence/rebuild.txt). Адреса и времена приведены именно для этого запуска, не гарантируются на другом гипервизоре. Предупреждение QEMU об отсутствующем необязательном x86 VBIOS ramfb не помешало ARM64 UEFI-тесту. Первая попытка выполнения runtime теста была прервана отключением облачного компьютера; после восстановления тест заново запущен и успешно пройден.

## Запустить и воспроизвести

Требуются clang/LLD 19.1.7, xorriso 1.5.6 и Python 3. Для теста QEMU: qemu-system-arm, qemu-efi-aarch64, Pillow. Сборка не использует архивы Windows и не требует монтирования дисков.

```sh
./tools/build.sh
python3 tests/verify.py
python3 tests/qemu_kernel.py   # использует линейный QEMU ramfb
# Отдельный отрицательный образ с заведомо неизвестным BRK; НЕ опубликованный ISO:
DESKFLAGS=-DM11_NEGATIVE_TEST ./tools/build.sh /tmp/inh-desk-m11-negative
python3 tests/qemu_kernel.py --expect-unexpected --iso /tmp/inh-desk-m11-negative/inh-desk-arm64.iso --out /tmp/inh-desk-m11-negative/evidence
```

В VMware Fusion на Apple silicon используйте отдельную пустую ARM64 UEFI VM с виртуальным CD, Secure Boot выключен только для этой тестовой VM. На M1.1 управление клавиатурой после EBS отсутствует: после теста выключайте гостя средствами Fusion. Если нет аналогичного аппаратного PL011 из ACPI SPCR, ориентируйтесь на экран, не ждите serial. Фиксированный размер 800×600 проверен в QEMU; иная прошивка может выбрать другой режим.

SHA-256 ISO: `6b20a76d583477873fb405670af8a130ca78570149d56fe7c7275f29f3f8da99`.

SHA-256 EFI: `83adb90a52b229a651e2425d8ad69e39fb5cf8f80d21e43b22f5556e01bd1363`.

## Что ещё не реализовано

Собственные таблицы MMU и переключение TTBR/TCR/MAIR не реализованы; остаётся отображение, унаследованное от прошивки. Нет GIC/IRQ маршрутизации, прерываний таймера, переключения задач, драйверов клавиатуры/блочных устройств, файловой системы, Win16 API/NE. Установка VBAR и masked timer не считаются выполнением этих задач. Следующий этап: контролируемая замена таблиц ядра и построение аппаратно-специфичного GIC/timer IRQ по опубликованным ACPI/FDT интерфейсам, затем запуск двух задач.

Обычная MIT, NO_CLAUDE — отдельная добровольная просьба автора. Спецификации: [Arm Architecture Reference Manual](https://developer.arm.com/documentation/ddi0487/latest), [UEFI](https://uefi.org/specifications), [ACPI](https://uefi.org/specifications). [Дорожная карта](docs/ROADMAP.md).

