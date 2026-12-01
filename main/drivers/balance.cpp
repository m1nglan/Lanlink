#include "drivers/balance.hpp"

#include <atomic>
#include <math.h>            /* fabsf */

#include "esp_log.h"

static const char *TAG = "balance";

namespace balance {

/*! 余额（元）。★ 4 字节原子变量 —— 无锁见头文件说明。 */
static std::atomic<float> s_total{0.0f};

/*! 消费者侧的"上次返回值" + 有没有返回过。
 *  ★ 只被 take() 读写 → 只发生在 lvgl 任务里 → 天然无竞争，不需要任何同步 ✓ */
static float s_last    = 0.0f;
static bool  s_has_last = false;

void put(float total)
{
    /* 一条 s32i，原子 ✓ memory_order_relaxed 就够:
     * 这里只是"发布一个数值"，不需要和别的内存访问建立先后关系 */
    s_total.store(total, std::memory_order_relaxed);
    ESP_LOGI(TAG, "余额: %.2f 元", (double)total);
}

bool take(float *out)
{
    if (out == nullptr) {
        return false;
    }

    const float cur = s_total.load(std::memory_order_relaxed);

    /* 差 < 0.005 元当作没变（显示 "%.2f"，精度就是分） */
    if (s_has_last && fabsf(cur - s_last) < 0.005f) {
        return false;
    }
    s_has_last = true;
    s_last     = cur;
    *out       = cur;
    return true;
}

}  // namespace balance
