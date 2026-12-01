#pragma once

/* ================================================================
 * usage —— 网关推的服务器监控快照（"最新值 + 脏标记"）
 *
 * [链] websocket_task:  WS 回调 → usage::put(&u)   解析 + 加锁写快照 + 置脏位
 *      lvgl 任务:       drain_queues → usage::take(&out)   有更新才拷一份出来上屏
 *
 * ★★ 为什么不走 resp_q（之前就是走队列的，改掉了）：
 *   ① usage 每 2 秒一条 × resp_q 深 16 = 32 秒缓冲。队列一满，post_resp_msg 只打
 *      一条告警就**丢消息** —— 而被丢的会是 RESP_KEY(按键) 和 RESP_ASR_STATUS
 *      (会话状态) ✗ 症状是"按了没反应", 完全静默, 极难查
 *   ② 它只关心"现在是多少", 排队处理旧值纯属白做 ✗
 *   ③ 搬走之后 resp_q 回归本来语义(按键 + 状态码, 每条都不能丢) ✓
 *
 * ★ 为什么需要锁（和 weather 一样）：
 *   快照 58 字节, Xtensa 一次最多搬 4 字节 → 是 15 次 load/store, 不是原子的。
 *   写者(websocket_task) 和读者(lvgl 任务) 一旦窗口重叠, 就会读到"半新半旧"的值
 *   → 屏幕上出现图标和数字对不上的组合 ✗
 *   ⚠️ 这把锁(下面 s_lock)是**本模块私有**的，只保护 s_snap + s_dirty 这两个变量，
 *      和 LVGL 的那把(s_lvgl_lock)、WS 的那把(client->lock) 完全无关。
 *      模块内部绝不调用任何会拿别的锁的东西 → 它永远是最内层锁 → 不会死锁 ✓
 * ================================================================ */

#include <stdint.h>

namespace usage {

/*! 服务器监控快照 —— 网关 {"type":"usage"}，切到 usage 服务后每 2 秒自动推送。
 *
 *  报文 (MD/APIserver.md §5):
 *    {"type":"usage","usage":true,"t":..., "cpu":12, "cpu_str":"0.3/2 Core",
 *     "ram_used":"1.7G/2G","ram_pct":92,
 *     "disk_used":"33.3G/39.0G","disk_pct":85, "rx":4,"tx":2}
 *  ⚠️ ram_used / disk_used / cpu_str 是【字符串】，其它是整数。 */
typedef struct {
    int16_t cpu;           /*!< CPU 占用 %    */
    int16_t ram_pct;       /*!< 内存占用 %    */
    int16_t disk_pct;      /*!< 磁盘占用 %    */
    int16_t rx;            /*!< 下行 KB/s     */
    int16_t tx;            /*!< 上行 KB/s     */
    char    ram_used[16];  /*!< "1.7G/2G"     */
    char    disk_used[16]; /*!< "33.3G/39.0G" */
    char    cpu_str[16];   /*!< "0.3/2 Core"  */
} info_t;                  /*!< 58 字节 */

/*! 建互斥量。由 UiBridge::init() 调一次 —— 不在 put/take 里懒创建,
 *  否则两个任务同时首次进来会建出两把锁 ✗ */
void init(void);

/*! 写入快照（websocket_task 的 WS 回调里调，非阻塞）。
 *  内容没变就不置脏（网关每 2 秒推一次, 但 CPU/内存往往几秒才变一点）。 */
void put(const info_t *in);

/*! 取快照。**有更新才返回 true 并把数据拷进 out**；没更新直接 false（零拷贝）。
 *  只能在 lvgl 任务里调。 */
bool take(info_t *out);

}  // namespace usage
