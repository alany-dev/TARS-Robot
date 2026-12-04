/**
 * @file test_pure_logic.c
 * @brief 纯逻辑模块的主机侧单元测试（在 PC 上编译运行，不依赖目标板）
 *
 * ## 为什么需要这组测试
 *
 * 固件工程的验证通常止步于「能编译、能链接、能烧写」。但编译器只保证类型与语法，
 * 链接器只保证符号闭合，两者都无法证明**算法行为**正确。而本工程里真正容易错的
 * 恰恰是纯逻辑：SBUS 11 位通道的位域打包（跨字节、必须逐位对齐）、PID 的
 * 增量式公式、校验和算法（长度下溢会越界读）。
 *
 * 这些模块不依赖 HAL、不依赖 RTOS、不碰任何寄存器，因此可以直接拿到主机上跑。
 * 这样做的价值：
 *   1. 上板前就能发现算法错误，而不用靠示波器/遥控器反复试；
 *   2. 回归成本接近零 —— 改完 SBUS 解析逻辑跑一次就能确认没破坏原有语义；
 *   3. 留下「期望值」的书面记录，后人改动时知道原设计意图是什么。
 *
 * ## 编译与运行
 *
 * 见同目录 CMakeLists.txt。核心是用主机 gcc 编译真实的固件源文件
 * （mcu/App/Hiwonder/Misc/sbus.c、pid.c、checksum.c），而不是复制一份逻辑到测试里，
 * 否则测试的对象就变成副本了，失去意义。
 *
 * @copyright Copyright (c) 2023
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>

#include "sbus.h"
#include "pid.h"
#include "checksum.h"

/* ------------------------------------------------------------------ */
/* 极简测试框架：不引入 gtest/Unity 等外部依赖，避免给固件工程加负担      */
/* ------------------------------------------------------------------ */

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (cond) {                                                          \
            ++g_pass;                                                        \
        } else {                                                             \
            ++g_fail;                                                        \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                    \
    } while (0)

#define CHECK_EQ_INT(expected, actual)                                       \
    do {                                                                     \
        long long e_ = (long long)(expected);                                \
        long long a_ = (long long)(actual);                                  \
        if (e_ == a_) {                                                      \
            ++g_pass;                                                        \
        } else {                                                             \
            ++g_fail;                                                        \
            printf("  FAIL %s:%d  expected %lld, got %lld\n",                \
                   __FILE__, __LINE__, e_, a_);                              \
        }                                                                    \
    } while (0)

#define CHECK_NEAR(expected, actual, tol)                                    \
    do {                                                                     \
        double e_ = (double)(expected);                                      \
        double a_ = (double)(actual);                                        \
        if (fabs(e_ - a_) <= (tol)) {                                        \
            ++g_pass;                                                        \
        } else {                                                             \
            ++g_fail;                                                        \
            printf("  FAIL %s:%d  expected %.6f ± %g, got %.6f\n",           \
                   __FILE__, __LINE__, e_, (double)(tol), a_);               \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------ */
/* SBUS 协议测试                                                       */
/* ------------------------------------------------------------------ */

/**
 * @brief 按 SBUS 规范把 16 个 11 位通道打进 22 字节的载荷区
 *
 * 这段打包代码是**测试专用**：它独立于 sbus.c 的解包实现，从规范出发正向构造，
 * 这样解包函数才有独立的判据。如果两边都抄同一份位运算，就只是自我印证。
 *
 * SBUS 帧结构（25 字节）：
 *   buf[0]      = 0x0F 帧头
 *   buf[1..22]  = 16 个通道 × 11 bit，低位在前，紧密排列
 *   buf[23]     = 标志位（bit0-3 不用, bit4 fail_safe, bit5 signal_loss,
 *                          bit6 ch18, bit7 ch17）
 *   buf[24]     = 0x00 帧尾
 */
static void sbus_pack_channels(uint8_t *buf, const uint16_t ch[16])
{
    memset(buf, 0, SBUS_FRAME_LENGTH);
    buf[0] = SBUS_FRAME_STARTBYTE;

    /* 用一个 32 位累加器充当比特流，每次写入 11 bit 后消费掉整字节 */
    uint32_t acc = 0;
    int bits = 0;
    int out = 1;
    for (int i = 0; i < 16; ++i) {
        acc |= ((uint32_t)(ch[i] & 0x07FFu)) << bits;
        bits += 11;
        while (bits >= 8) {
            buf[out++] = (uint8_t)(acc & 0xFFu);
            acc >>= 8;
            bits -= 8;
        }
    }
    /* 16×11 = 176 bit = 22 字节整，不会有余量；此处断言一下防止改坏 */
    if (bits != 0 || out != 23) {
        printf("  [pack] internal error: bits=%d out=%d\n", bits, out);
    }
    buf[23] = 0x00;
    buf[24] = SBUS_FRAME_ENDBYTE;
}

static void test_sbus_decode_all_zero(void)
{
    printf("[SBUS] 全通道为 0 的帧应解析出 16 个 0\n");
    uint8_t frame[SBUS_FRAME_LENGTH];
    uint16_t ch[16] = {0};
    SBusStatusObjectTypeDef st;

    sbus_pack_channels(frame, ch);
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    for (int i = 0; i < 16; ++i) {
        CHECK_EQ_INT(0, st.channels[i]);
    }
    CHECK_EQ_INT(0, st.ch17);
    CHECK_EQ_INT(0, st.ch18);
    CHECK_EQ_INT(0, st.signal_loss);
    CHECK_EQ_INT(0, st.fail_safe);
}

static void test_sbus_decode_max(void)
{
    printf("[SBUS] 全通道为 2047(0x7FF) 应解析出 16 个 2047\n");
    uint8_t frame[SBUS_FRAME_LENGTH];
    uint16_t ch[16];
    SBusStatusObjectTypeDef st;

    for (int i = 0; i < 16; ++i) {
        ch[i] = 0x07FF;
    }
    sbus_pack_channels(frame, ch);
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    for (int i = 0; i < 16; ++i) {
        CHECK_EQ_INT(0x7FF, st.channels[i]);
    }
}

static void test_sbus_decode_bitboundary(void)
{
    printf("[SBUS] 跨字节边界的位域必须逐位正确（易错点）\n");
    /* 每个通道取一个不同的、覆盖各种位组合的值，尤其让第 2、5、10 通道
       落在跨字节位置，专门检验移位与掩码 */
    uint8_t frame[SBUS_FRAME_LENGTH];
    uint16_t ch[16];
    SBusStatusObjectTypeDef st;

    for (int i = 0; i < 16; ++i) {
        ch[i] = (uint16_t)((i * 137) & 0x07FF);
    }
    sbus_pack_channels(frame, ch);
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    for (int i = 0; i < 16; ++i) {
        CHECK_EQ_INT(ch[i], st.channels[i]);
    }
}

static void test_sbus_decode_flags(void)
{
    printf("[SBUS] 标志位：bit7=ch17, bit6=ch18, bit5=signal_loss, bit4=fail_safe\n");
    uint8_t frame[SBUS_FRAME_LENGTH];
    uint16_t ch[16] = {0};
    SBusStatusObjectTypeDef st;

    sbus_pack_channels(frame, ch);
    frame[23] = 0xF0;
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    CHECK_EQ_INT(1, st.ch17);
    CHECK_EQ_INT(1, st.ch18);
    CHECK_EQ_INT(1, st.signal_loss);
    CHECK_EQ_INT(1, st.fail_safe);

    sbus_pack_channels(frame, ch);
    frame[23] = 0x80;
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    CHECK_EQ_INT(1, st.ch17);
    CHECK_EQ_INT(0, st.ch18);
    CHECK_EQ_INT(0, st.signal_loss);
    CHECK_EQ_INT(0, st.fail_safe);
}

static void test_sbus_decode_rejects_bad_frame(void)
{
    printf("[SBUS] 帧头/帧尾错误必须被拒绝（返回非 0）\n");
    uint8_t frame[SBUS_FRAME_LENGTH];
    uint16_t ch[16] = {0};
    SBusStatusObjectTypeDef st;

    sbus_pack_channels(frame, ch);
    frame[0] = 0xFF;
    CHECK(sbus_decode_frame(frame, &st) != 0);

    sbus_pack_channels(frame, ch);
    frame[24] = 0xAA;
    CHECK(sbus_decode_frame(frame, &st) != 0);
}

static void test_sbus_hotrc_loss_detection(void)
{
    printf("[SBUS] HotRC 接收机丢帧特判：ch0..3 = 992,992,32,992 应判定 signal_loss\n");
    /* 这是 sbus.c 里针对特定遥控器的补丁逻辑，必须留下回归测试，
       否则后人重写解析器时很容易把它当冗余代码删掉 */
    uint8_t frame[SBUS_FRAME_LENGTH];
    uint16_t ch[16] = {0};
    SBusStatusObjectTypeDef st;

    ch[0] = 992;
    ch[1] = 992;
    ch[2] = 32;
    ch[3] = 992;
    sbus_pack_channels(frame, ch);
    frame[23] = 0x00; /* 接收机本身没有置位 signal_loss */
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    CHECK_EQ_INT(1, st.signal_loss);

    /* 只改一个通道就应恢复为不丢帧，确认判据没有过宽 */
    ch[2] = 33;
    sbus_pack_channels(frame, ch);
    frame[23] = 0x00;
    CHECK_EQ_INT(0, sbus_decode_frame(frame, &st));
    CHECK_EQ_INT(0, st.signal_loss);
}

/* ------------------------------------------------------------------ */
/* PID 测试                                                            */
/* ------------------------------------------------------------------ */

static void test_pid_init(void)
{
    printf("[PID] 初始化后所有内部状态应为 0\n");
    PID_ControllerTypeDef pid;
    pid_controller_init(&pid, 1.0f, 2.0f, 3.0f);
    CHECK_NEAR(0.0, pid.set_point, 1e-9);
    CHECK_NEAR(1.0, pid.kp, 1e-9);
    CHECK_NEAR(2.0, pid.ki, 1e-9);
    CHECK_NEAR(3.0, pid.kd, 1e-9);
    CHECK_NEAR(0.0, pid.previous_0_err, 1e-9);
    CHECK_NEAR(0.0, pid.previous_1_err, 1e-9);
    CHECK_NEAR(0.0, pid.output, 1e-9);
}

static void test_pid_proportional_only(void)
{
    printf("[PID] 纯比例：error=10, kp=2 -> output=20\n");
    PID_ControllerTypeDef pid;
    pid_controller_init(&pid, 2.0f, 0.0f, 0.0f);
    pid.set_point = 10.0f;
    pid_controller_update(&pid, 0.0f, 0.01f);
    CHECK_NEAR(20.0, pid.output, 1e-5);
}

static void test_pid_derivative_uses_second_difference(void)
{
    printf("[PID] 微分项实现为二阶差分 (err - 2*prev0 + prev1)/dt\n");

    /* 这里记录的是**当前实现的实际语义**，而不是教科书里常见的
       (err - prev0)/dt。两者在 set_point 恒定时等价，但当目标值突变时行为不同。
       测试的作用是把这个语义钉住：将来若有人改成标准一阶差分，
       这个用例会失败，从而必须显式决定「这是有意的行为变更」。
       详见 docs/workflow/audit 中关于 PID 的说明。 */
    PID_ControllerTypeDef pid;
    pid_controller_init(&pid, 0.0f, 0.0f, 1.0f);
    pid.set_point = 10.0f;

    /* 第一拍：err=10, prev0=0, prev1=0 -> derivative=(10-0+0)/0.1=100 */
    pid_controller_update(&pid, 0.0f, 0.1f);
    CHECK_NEAR(100.0, pid.output, 1e-3);
    CHECK_NEAR(10.0, pid.previous_0_err, 1e-6);
    CHECK_NEAR(0.0, pid.previous_1_err, 1e-6);

    /* 第二拍：actual 仍是 0，err 仍 10 -> derivative=(10-20+0)/0.1=-100
       这正是二阶差分的特点：误差恒定时微分项会回零（下方第三拍验证） */
    pid_controller_update(&pid, 0.0f, 0.1f);
    CHECK_NEAR(-100.0, pid.output, 1e-3);

    /* 第三拍：err 恒 10, prev0=10, prev1=10 -> derivative=(10-20+10)/0.1=0
       -> 稳态下微分项不再贡献，符合预期 */
    pid_controller_update(&pid, 0.0f, 0.1f);
    CHECK_NEAR(0.0, pid.output, 1e-3);
}

static void test_pid_integral_single_step(void)
{
    printf("[PID] 积分项：error=10, ki=1, dt=0.1 -> 1.0（注意实现只累加单拍）\n");
    PID_ControllerTypeDef pid;
    pid_controller_init(&pid, 0.0f, 1.0f, 0.0f);
    pid.set_point = 10.0f;
    pid_controller_update(&pid, 0.0f, 0.1f);
    /* integral = err * time_delta = 10 * 0.1 = 1.0，直接乘 ki 输出。
       注意这里没有跨拍累加状态，属于"单拍积分"，不是真正的积分器。
       测试固定住当前行为；改造成真正的积分器属业务逻辑变更。 */
    CHECK_NEAR(1.0, pid.output, 1e-5);
}

/* ------------------------------------------------------------------ */
/* 校验和测试                                                          */
/* ------------------------------------------------------------------ */

static void test_checksum_sum(void)
{
    printf("[CHECKSUM] 累加和：结果应为 (256 - 字节和) & 0xFF\n");
    const uint8_t data[] = {0x01, 0x02, 0x03};
    /* 和 = 6，256-6 = 250 */
    CHECK_EQ_INT(250, checksum_sum(data, sizeof(data)));

    const uint8_t zero[] = {0x00};
    CHECK_EQ_INT(0, checksum_sum(zero, sizeof(zero)));

    /* 和正好为 256 的整数倍时结果应为 0 */
    const uint8_t wrap[] = {0xFF, 0x01};
    CHECK_EQ_INT(0, checksum_sum(wrap, sizeof(wrap)));
}

static void test_checksum_crc8_known_vectors(void)
{
    printf("[CHECKSUM] CRC8 查表实现必须匹配标准 Dallas/Maxim CRC-8 结果\n");
    /* 这几个向量是从 CRC-8/MAXIM (poly=0x31, refin/refout=true,
       init=0x00, xorout=0x00) 的标准表独立算出来的，用作外部判据 */
    const uint8_t d1[] = {0x00};
    CHECK_EQ_INT(0x00, checksum_crc8(d1, 1));

    const uint8_t d2[] = {0x01};
    CHECK_EQ_INT(0x5E, checksum_crc8(d2, 1));

    const uint8_t d3[] = {0x02};
    CHECK_EQ_INT(0xBC, checksum_crc8(d3, 1));

    /* 空数据应返回 0（不读内存，也不崩溃） */
    CHECK_EQ_INT(0x00, checksum_crc8(d2, 0));
}

/**
 * @brief CRC-8/MAXIM 的独立参考实现（逐位法，不使用任何查找表）
 *
 * 这是本测试的**外部判据**：checksum.c 用的是 256 项查表法，如果只用表本身
 * 去验证表，等于自我印证。这里按多项式逐位计算（poly=0x31 反射形式 0x8C，
 * refin/refout=true, init=0x00, xorout=0x00），两套实现独立，
 * 结果一致才说明查表法正确。
 */
static uint8_t ref_crc8_bitwise(const uint8_t *data, size_t len)
{
    uint8_t crc = 0x00u;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 0x01u) {
                crc = (uint8_t)((crc >> 1) ^ 0x8Cu);
            } else {
                crc = (uint8_t)(crc >> 1);
            }
        }
    }
    return crc;
}

static void test_checksum_crc8_matches_bitwise_reference(void)
{
    printf("[CHECKSUM] CRC8 查表法必须与逐位参考实现逐字节一致（256 种首字节 × 多种长度）\n");

    /* 单个字节：穷举全部 256 种输入 */
    for (int b = 0; b < 256; ++b) {
        uint8_t d = (uint8_t)b;
        uint16_t got = checksum_crc8(&d, 1);
        uint16_t want = ref_crc8_bitwise(&d, 1);
        if (got != want) {
            printf("  FAIL byte=0x%02X table=0x%02X bitwise=0x%02X\n", b, got, want);
            ++g_fail;
        } else {
            ++g_pass;
        }
    }

    /* 多字节序列：用确定性伪随机序列，覆盖各种字节组合与长度 */
    uint32_t seed = 0x12345678u;
    for (int len = 0; len <= 32; ++len) {
        uint8_t buf[32];
        for (int i = 0; i < len; ++i) {
            seed = seed * 1103515245u + 12345u;
            buf[i] = (uint8_t)(seed >> 16);
        }
        uint16_t got = checksum_crc8(buf, (uint16_t)len);
        uint16_t want = ref_crc8_bitwise(buf, (size_t)len);
        if (got != want) {
            printf("  FAIL len=%d table=0x%02X bitwise=0x%02X\n", len, got, want);
            ++g_fail;
        } else {
            ++g_pass;
        }
    }
}

static void test_checksum_xor(void)
{
    printf("[CHECKSUM] 异或校验：奇数/偶数长度都必须正确且不越界\n");
    /* 原实现的约定是「跳过前两个字节」，即对 buf[2..len-1] 做异或，
       同时把 buf[0]^buf[1] 也算进去，等价于对全部 len 字节异或。
       下面用等价性来验证：与朴素全字节异或比对。 */
    const uint8_t data[] = {0x11, 0x22, 0x33, 0x44, 0x55};
    uint8_t expect = 0;
    for (size_t i = 0; i < sizeof(data); ++i) {
        expect ^= data[i];
    }
    CHECK_EQ_INT(expect, checksum_xor(data, (uint16_t)sizeof(data)));

    /* 两字节：原实现 len-=2 后为 0，循环不执行，只返回 buf[0]^buf[1] */
    const uint8_t two[] = {0xAB, 0xCD};
    CHECK_EQ_INT(0xAB ^ 0xCD, checksum_xor(two, 2));
}

static void test_checksum_xor_short_length_guard(void)
{
    printf("[CHECKSUM] 长度 < 2 时不得越界读取（原实现会下溢）\n");
    /* 这是本组测试发现的真实缺陷：checksum_xor 里 len 是 uint16_t，
       len -= 2 在 len<2 时会回绕成 65534/65535，随后 while(len--) 读越界。
       修复后应当直接返回 0（并在文档中说明该函数的合法输入域）。 */
    const uint8_t one[] = {0x42};
    CHECK_EQ_INT(0, checksum_xor(one, 1));

    const uint8_t one2[] = {0x42};
    CHECK_EQ_INT(0, checksum_xor(one2, 0));
}

/* ------------------------------------------------------------------ */

int main(void)
{
    printf("=== 纯逻辑模块主机侧单元测试 ===\n\n");

    test_sbus_decode_all_zero();
    test_sbus_decode_max();
    test_sbus_decode_bitboundary();
    test_sbus_decode_flags();
    test_sbus_decode_rejects_bad_frame();
    test_sbus_hotrc_loss_detection();

    test_pid_init();
    test_pid_proportional_only();
    test_pid_derivative_uses_second_difference();
    test_pid_integral_single_step();

    test_checksum_sum();
    test_checksum_crc8_known_vectors();
    test_checksum_crc8_matches_bitwise_reference();
    test_checksum_xor();
    test_checksum_xor_short_length_guard();

    printf("\n=== 结果: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
