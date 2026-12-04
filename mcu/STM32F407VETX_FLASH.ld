/*
 * 链接脚本：STM32F407VET6（v1.2 控制器板）
 *   FLASH : 512 KiB @ 0x08000000
 *   SRAM  : 128 KiB @ 0x20000000（SRAM1 112K + SRAM2 16K，连续编址）
 *   CCM   :  64 KiB @ 0x10000000（仅 CPU 可访问，DMA 不可用）
 *
 * 本文件按 STM32CubeMX 生成的 GCC 链接脚本结构重写，保留 CubeMX 的段布局与符号命名，
 * 使 CubeMX 重新生成工程时不会与生成层冲突；差异仅在器件容量（VET6 = 512K/128K/64K）。
 *
 * 关键约定（改动前请先读）：
 *   1. .ccmram 由业务代码 lwmem_porting.c 硬编码使用（(void*)0x10000000 起 64K），
 *      CCM 段必须落在 0x10000000 且可用长度不少于 64 KiB，否则 lwmem 会踩坏其它数据。
 *   2. .RamFunc 必须放进 RAM（.data 段内、LMA 在 FLASH），HAL 的
 *      HAL_FLASHEx_*FlashInterfaceClk() 等函数带 __RAM_FUNC 属性，用于擦写 Flash 期间
 *      继续从 RAM 取指；若被归到 .text（FLASH）会破坏擦写语义。
 *   3. 启动文件从 _sidata 拷贝 .data、从 __tdata_source 拷贝 .tdata，
 *      并把 .tbss/.bss 清零；这些符号名必须与 startup_stm32f407vetx.s 保持一致。
 */

/* 入口：复位向量指向 Startup 里的 Reset_Handler */
ENTRY(Reset_Handler)

/* 内存布局 */
MEMORY
{
  RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
  CCMRAM (xrw) : ORIGIN = 0x10000000, LENGTH = 64K
  FLASH  (rx)  : ORIGIN = 0x08000000, LENGTH = 512K
}

/* 主栈顶：RAM 最高地址（向下增长） */
_estack = ORIGIN(RAM) + LENGTH(RAM);

/* 预留堆/栈空间：仅用于让链接器在 RAM 不足时报错，运行时由 newlib/FreeRTOS 自行管理 */
_Min_Heap_Size  = 0x200;   /* 512 B：newlib sbrk 的最小余量 */
_Min_Stack_Size = 0x600;   /* 1.5 KiB：主栈（MSP，中断与 FreeRTOS 启动前使用） */

/* 栈底地址，便于调试器与栈溢出检测使用 */
_sstack = _estack - _Min_Stack_Size;

SECTIONS
{
  /* 中断向量表必须位于 FLASH 起始处（BOOT_ADD0 = 0x08000000） */
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
  } >FLASH

  /* 代码段 */
  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.glue_7)          /* ARM/Thumb 互调用胶合代码 */
    *(.glue_7t)
    *(.eh_frame)

    KEEP(*(.init))
    KEEP(*(.fini))

    . = ALIGN(4);
    _etext = .;
  } >FLASH

  /* 只读数据（常量、字符串、字库位图等） */
  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
  } >FLASH

  /* 异常展开表：链接器/调试器需要用，勿删 */
  .ARM.extab (READONLY) :
  {
    . = ALIGN(4);
    *(.ARM.extab* .gnu.linkonce.armextab.*)
    . = ALIGN(4);
  } >FLASH

  .ARM (READONLY) :
  {
    . = ALIGN(4);
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
    . = ALIGN(4);
  } >FLASH

  /* C 运行时初始化数组（构造函数/析构函数） */
  .preinit_array (READONLY) :
  {
    . = ALIGN(4);
    PROVIDE_HIDDEN(__preinit_array_start = .);
    KEEP(*(.preinit_array*))
    PROVIDE_HIDDEN(__preinit_array_end = .);
    . = ALIGN(4);
  } >FLASH

  .init_array (READONLY) :
  {
    . = ALIGN(4);
    PROVIDE_HIDDEN(__init_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    PROVIDE_HIDDEN(__init_array_end = .);
    . = ALIGN(4);
  } >FLASH

  .fini_array (READONLY) :
  {
    . = ALIGN(4);
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array*))
    PROVIDE_HIDDEN(__fini_array_end = .);
    . = ALIGN(4);
  } >FLASH

  /* 已初始化的 CCM 数据段：VMA 在 CCM（0x10000000），LMA 跟随 FLASH 顺序 */
  _siccmram = LOADADDR(.ccmram);

  .ccmram :
  {
    . = ALIGN(4);
    _sccmram = .;
    *(.ccmram)
    *(.ccmram*)
    . = ALIGN(4);
    _eccmram = .;
  } >CCMRAM AT> FLASH

  /* .data 的加载地址（启动文件据此把初值从 FLASH 拷到 RAM） */
  _sidata = LOADADDR(.data);

  /* 已初始化数据段；.RamFunc 也放这里，LMA 在 FLASH、VMA 在 RAM */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)
    *(.RamFunc)
    *(.RamFunc*)
    . = ALIGN(4);
  } >RAM AT> FLASH

  /* 线程局部存储：newlib 的 errno 等使用；无 TLS 数据时长度为 0，不占空间 */
  .tdata : ALIGN(4)
  {
    *(.tdata .tdata.* .gnu.linkonce.td.*)
    . = ALIGN(4);
    _edata = .;
    PROVIDE(__data_end = .);
    PROVIDE(__tdata_end = .);
  } >RAM AT> FLASH

  PROVIDE(__tdata_start  = ADDR(.tdata));
  PROVIDE(__tdata_size   = __tdata_end - __tdata_start);

  PROVIDE(__data_start = ADDR(.data));
  PROVIDE(__data_size  = __data_end - __data_start);

  PROVIDE(__tdata_source      = LOADADDR(.tdata));
  PROVIDE(__tdata_source_end  = LOADADDR(.tdata) + SIZEOF(.tdata));
  PROVIDE(__tdata_source_size = __tdata_source_end - __tdata_source);

  PROVIDE(__data_source      = LOADADDR(.data));
  PROVIDE(__data_source_end  = __tdata_source_end);
  PROVIDE(__data_source_size = __data_source_end - __data_source);

  /* 未初始化/清零段：启动文件把 [_sbss, _ebss) 清零 */
  .tbss (NOLOAD) : ALIGN(4)
  {
    _sbss = .;
    __bss_start__ = _sbss;
    *(.tbss .tbss.*)
    . = ALIGN(4);
    PROVIDE(__tbss_end = .);
  } >RAM

  PROVIDE(__tbss_start  = ADDR(.tbss));
  PROVIDE(__tbss_size   = __tbss_end - __tbss_start);
  PROVIDE(__tbss_offset = ADDR(.tbss) - ADDR(.tdata));

  PROVIDE(__tls_base  = __tdata_start);
  PROVIDE(__tls_end   = __tbss_end);
  PROVIDE(__tls_size  = __tls_end - __tls_base);
  PROVIDE(__tls_align = MAX(ALIGNOF(.tdata), ALIGNOF(.tbss)));
  PROVIDE(__tls_size_align = (__tls_size + __tls_align - 1) & ~(__tls_align - 1));
  PROVIDE(__arm32_tls_tcb_offset = MAX(8, __tls_align));
  PROVIDE(__arm64_tls_tcb_offset = MAX(16, __tls_align));

  .bss (NOLOAD) : ALIGN(4)
  {
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
    PROVIDE(__bss_end = .);
  } >RAM

  PROVIDE(__non_tls_bss_start = ADDR(.bss));
  PROVIDE(__bss_start = __tbss_start);
  PROVIDE(__bss_size  = __bss_end - __bss_start);

  /*
   * 堆栈保留区：只占位不放内容（NOLOAD），用于在链接期检查 RAM 是否还够。
   * end/_end 是 newlib sbrk 的堆起点（见 Core/Src/sysmem.c）。
   */
  ._user_heap_stack (NOLOAD) :
  {
    . = ALIGN(8);
    PROVIDE(end = .);
    PROVIDE(_end = .);
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM

  /* 丢弃标准库中会与裸机环境冲突的调试/注释段 */
  /DISCARD/ :
  {
    libc.a:* (*)
    libm.a:* (*)
    libgcc.a:* (*)
    *(.note.GNU-stack)
    *(.gnu_debuglink)
  }
}
