/**
 * @file lwmem_porting.h
 * @author Lu Yongping (Lucas@hiwonder.com)
 * @brief lwmem 接口移植及内存空间定义
 * @version 0.1
 * @date 2023-06-02
 *
 * @copyright Copyright (c) 2023
 *
 */

#ifndef __LWMEM_PORTING_H__
#define __LWMEM_PORTING_H__

#include "lwmem.h"

/**
 * @brief 内存区域表。
 *
 * 约束（来自 lwmem 的要求，改动前务必确认）：
 *   1. 表项必须按起始地址递增排列，且互不重叠；
 *   2. 最后一项必须是 { NULL, 0 } 作为结束标记；
 *   3. regions[0] 是 CCMRAM（0x10000000，64 KiB），regions[1] 是普通 SRAM 数组。
 *      CCM 地址低于 SRAM 地址，因此 CCM 必须排在前面，否则 lwmem_assignmem()
 *      会因区域乱序而初始化失败。
 */
extern lwmem_region_t lwmem_regions[];

/* 区域索引：语义化命名，避免业务代码里散落 magic number。 */
#define LWMEM_REGION_CCM_INDEX  0
#define LWMEM_REGION_RAM_INDEX  1

#define LWMEM_CCM_REGION (&lwmem_regions[LWMEM_REGION_CCM_INDEX])
#define LWMEM_RAM_REGION (&lwmem_regions[LWMEM_REGION_RAM_INDEX])

/* 指定区域分配：从 CCMRAM / 普通 SRAM 中取内存。 */
#define LWMEM_CCM_MALLOC(size)    lwmem_malloc_ex(NULL, LWMEM_CCM_REGION, (size))
#define LWMEM_RAM_MALLOC(size)    lwmem_malloc_ex(NULL, LWMEM_RAM_REGION, (size))

/**
 * @brief 释放内存。
 *
 * lwmem_free_ex() 会依据指针归属自动找到所属区域，因此不需要区分来源。
 * 传入 NULL 是安全的（内部直接返回）。
 */
#define LWMEM_FREE(ptr)           lwmem_free_ex(NULL, (ptr))

/**
 * @brief 重分配 / 查询块大小。
 *
 * 供 LVGL 的自定义内存接口使用（lv_conf.h 的 LV_MEM_CUSTOM_REALLOC /
 * LV_MEM_CUSTOM_GET_SIZE）。注意：lvmem 的 realloc 跨区域搬迁后指针可能
 * 落在另一个 region，调用方只能通过 LWMEM_FREE 释放，不要假设区域不变。
 */
#define LWMEM_REALLOC(ptr, size)  lwmem_realloc_ex(NULL, NULL, (ptr), (size))
#define LWMEM_GET_SIZE(ptr)       lwmem_get_size_ex(NULL, (ptr))

#endif /* __LWMEM_PORTING_H__ */
