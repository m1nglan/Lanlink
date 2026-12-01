#include "drivers/usage.hpp"

#include <string.h>          /* memcmp */

#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "usage";

namespace usage {

/* 快照 + 脏位 + 本模块私有的互斥量。
 * ★ 写者: websocket_task；读者: lvgl 任务。持锁时间 = 一次 memcmp/赋值(58B, ~50ns)。 */
static SemaphoreHandle_t s_lock = nullptr;
static info_t            s_snap = {};
static volatile bool     s_dirty = false;

/*! 兜底: 万一忘了调 init(), 至少不是空指针崩。 */
static void ensure_lock(void)
{
    if (s_lock == nullptr) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == nullptr) {
            ESP_LOGE(TAG, "创建互斥量失败");
        }
    }
}

void init(void)
{
    ensure_lock();
}

void put(const info_t *in)
{
    if (in == nullptr) {
        return;
    }
    ensure_lock();
    xSemaphoreTake(s_lock, portMAX_DELAY);

    /* ★ 内容没变就不置脏 —— 网关每 2 秒推一次, 但 CPU/内存往往几秒才变一点。
     *   不比较的话 LVGL 每 2 秒都要重刷一遍进度条和曲线 ✗ */
    if (memcmp(&s_snap, in, sizeof(*in)) != 0) {
        s_snap  = *in;
        s_dirty = true;
    }

    xSemaphoreGive(s_lock);
}

bool take(info_t *out)
{
    if (out == nullptr) {
        return false;
    }
    ensure_lock();
    xSemaphoreTake(s_lock, portMAX_DELAY);

    /* ★ 只在脏的时候才 memcpy —— 大部分轮次这里只读一个 bool 就返回。 */
    const bool d = s_dirty;
    if (d) {
        *out    = s_snap;
        s_dirty = false;
    }

    xSemaphoreGive(s_lock);
    return d;
}

}  // namespace usage
