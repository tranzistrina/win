# inh Desk ARM64 — M1.2: собственные таблицы страниц ядра

**Независимый нативный ARM64 kernel bootstrap. Это не Microsoft Windows, не Win16-compatible OS и не интерактивный рабочий стол.** Предыдущие M0.1, M1.0, M1.1 сохранены отдельно. Исторический исходный код или двоичные файлы Windows/IBM не использованы.

## Реализовано

- UEFI AArch64 PE32+ `BOOTAA64.EFI` стартует с ISO El Torito. Проверяет карту EFI, линейный GOP и резервирует собственные пространства: 16 страниц для тестового аллокатора и 128 страниц для построения таблиц. После успешного ExitBootServices — собственный стэк и раннее ядро EL1 (см. M1.0/1.1).
- `src/mmu.h` строит новую многоуровневую **4-КиБ TTBR0_EL1 page table** из зарезервированной LoaderData памяти. Это действительно заменяет активную нижнюю таблицу трансляции, а не только анализирует карту EFI.
- Допускается лишь обнаруженный поддерживаемый классический EL1 translation regime: существующая включённая MMU, 4-КиБ granule, EPD0=0, EPD1=1 (TTBR1 walks уже отключены), поддерживаемые T0SZ/IPS, без LPA2/DS. Проверяются размеры и выравнивание. **TCR_EL1, MAIR_EL1, SCTLR_EL1 и уже отключённые TTBR1 walks сохраняются**, а не перепрограммируются под неизвестную платформу. В листовых дескрипторах используется существующий соответствующий MAIR AttrIndx 0..7 и shareability, полученные через AT/PAR.
- Каждая предлагаемая страница до commit должна иметь подтверждённое старое identity translation и, для writable, разрешение на запись. Никаких произвольных физических областей и guessed UART addresses. Границы base/length и доступная ёмкость пула проверяются. Загрузчик получает описание загруженного PE через EFI Loaded Image protocol и валидирует секции. Разрешения из PE: код RO executable, данные RW NX, заголовок/прочие non-writable области RO NX, EL0 access запрещён. Стек, память аллокатора, сами таблицы, framebuffer и PL011 MMIO — RW NX. Одновременный W+X лист запрещён.
- До switch отдельный walk по построенным (ещё не активным) дескрипторам проверяет адреса кода, BRK, VBAR-таблицы, SP и весь private stack, handoff и EFI map buffer, pool/arena, обе границы framebuffer и доступного PL011, отсутствие VA0. Ошибка отклоняет весь новый набор без смены TTBR0.
- Commit: `DSB ISHST; MSR TTBR0_EL1; ISB; TLBI VMALLE1IS; DSB ISH; ISB`. Сохраняется ASID, сбрасывается CnP; вновь прочитанные TTBR0/TCR/MAIR/SCTLR проверяются. Проверяются identity translations, отсутствие VA0 и запрет записи в код через AT, реальная запись/чтение в арене, повторный BRK/ERET по тому же VBAR_EL1, затем два предыдущих masked generic timer интервала.
- После commit не выполняются UEFI сервисы; прямой framebuffer и PL011, описанный ACPI SPCR, работают через новые таблицы. В конце — WFE; выключайте гостя средствами VM. 

## Реальные acceptance tests

Стенд: QEMU 10.0.13 AArch64 `virt`, Cortex-A72 (TCG), 256 MiB, AAVMF/EDK2 2025.02, ramfb, виртуальный CD-ROM без подключённого системного диска или сети.

| Проверка | Реальный результат |
|---|---|
| Строгая компиляция LLVM 19.1.7 и статический разбор ISO/PE | PASS |
| Раздельная повторная сборка ISO и EFI | Байт-в-байт идентична |
| Precommit walk критичных leaf descriptors | PASS |
| Замена активного TTBR0 | **0x47FFF000 → 0x4E61C000** |
| Собственные таблицы | 8 страниц таблиц, 697 identity-mapped страниц (4 КиБ), включая весь 128-страничный pool |
| Сохранённые регистры | TCR=0x0000000480803514; MAIR=0xFFBB4400, SCTLR=0x30D0198D |
| После switch identity translation и память | PASS |
| VA0 translation fault, code write fault через AT | PASS |
| VBAR 0x4E6B2800, BRK перед/после той же ловушки | ESR=0xF2000361, ELR=0x4E6B31D0, SPSR=0x600003C5 в обоих тестах, PASS |
| Masked virtual timer 62.5 МГц (не IRQ) | 312500 → 315732 ticks; 1250000 → 1265263 ticks, PASS |
| Отрицательный ISO 1: невыравненный image proposal | Причина 5, TTBR0 UNCHANGED, без commit; BRK/timer работают |
| Отрицательный ISO 2: W+X code page proposal | Причина 0xA, TTBR0 UNCHANGED, без commit; BRK/timer работают |
| Реальный framebuffer и независимый raw UART | PASS, 83 EFI descriptors, 222 MiB conventional memory, EL1 |

Точный readback до swap в этом запуске: `M12 OLD TCR=0000000480803514 MAIR=00000000FFBB4400 TTBR0=0000000047FFF000 SCTLR=0000000030D0198D`. Адреса и времена зависимы от запуска.

[Реальный screenshot](evidence/kernel.png), [stdout](evidence/kernel-test.txt), [raw serial](evidence/serial.log), [negative alignment](evidence/negative-align/test.txt), [negative W+X](evidence/negative-wx/test.txt), [static ISO](evidence/layout.txt), [rebuild](evidence/rebuild.txt). Необязательный отсутствующий x86 VBIOS ramfb не мешает нативному ARM64 UEFI boot. Первичная опытная сборка без независимого leaf walk также прошла; результирующие логи относятся к окончательному образу.

## Воспроизвести

Требуются clang/LLD 19.1.7, xorriso 1.5.6, Python 3; для теста также QEMU ARM64, qemu-efi-aarch64 и Pillow. Сборка не использует архивы Windows и не требует монтирования дисков.

```sh
./tools/build.sh
python3 tests/verify.py
python3 tests/qemu_kernel.py   # cold boot CD via EDK2, QEMU ramfb
# Два отдельные тестовые сборки: НЕ основное ISO для запуска.
DESKFLAGS=-DM12_NEGATIVE_TEST=1 ./tools/build.sh /tmp/m12-align
python3 tests/qemu_kernel.py --expect-reject 5 --iso /tmp/m12-align/inh-desk-arm64.iso --out /tmp/m12-align/evidence
DESKFLAGS=-DM12_NEGATIVE_TEST=2 ./tools/build.sh /tmp/m12-wx
python3 tests/qemu_kernel.py --expect-reject 10 --iso /tmp/m12-wx/inh-desk-arm64.iso --out /tmp/m12-wx/evidence
```

ISO SHA-256 `cb87b285d6a78907d257f7a5e3012470247e61bec69c172f52348da33c9fda8f`. EFI SHA-256 `b619c634231859a340b3b60a3e5cf4c1e86e691739fe3d54138e710d6d840788`.

## Ограничения

M1.2 **не проверен в VMware Fusion на физическом Mac**. Он осознанно требует найденный поддерживаемый EL1 regime и линейный framebuffer. При неизвестном режиме/геометрии вместо слепой смены базовых регистров отвергает переход. Перед сменой page tables старые адреса должны быть identity-mapped (включая table pool); если это не так, новая таблица не устанавливается. После EBS уже нельзя возвращаться к firmware протоколам. Новый TTBR0 покрывает только перечисленные критичные низкие адреса; нет таблиц пользовательских процессов, нового ASID manager, demand paging, полноценного менеджера физической памяти, нового режима TCR/MAIR, SMP, IRQ/GIC, драйвера клавиатуры или дисков, файловой системы и Win16 API. Проверка запрета доступа через AT не подразумевает обработку полноценного data abort; обработчик ненамеренных исключений сейчас аварийно останавливает ядро.

Обычная MIT, NO_CLAUDE — отдельная добровольная просьба автора. Спецификации: [Arm Architecture Reference Manual](https://developer.arm.com/documentation/ddi0487/latest), [UEFI](https://uefi.org/specifications), [ACPI](https://uefi.org/specifications). [Дорожная карта](docs/ROADMAP.md).

