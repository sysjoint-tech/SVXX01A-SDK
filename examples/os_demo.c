/* RT-Thread self-test. Check memory, synchronization, timing, files and math without changing VNA settings.
 * Build from UserSDK: python tools/sdk.py build ./examples/os_demo.c
 * Copy out/os_demo.elf to the TF card and launch it from the app manager.
 */
#include "os/os_api.h"

#define OS_DEMO_TMP_FILE   "/os_demo_tmp.bin"
#define WORKER_MSG_COUNT   20
#define EVENT_WORKER_DONE  (1UL << 0)

/* Clear static resource handles after cleanup. */
static rt_thread_t s_worker = RT_NULL;
static rt_timer_t s_timer = RT_NULL;
static rt_mq_t s_mq = RT_NULL;
static rt_event_t s_evt = RT_NULL;
static rt_sem_t s_worker_done = RT_NULL;
static rt_mutex_t s_mtx = RT_NULL;

static volatile rt_uint32_t s_timer_ticks = 0;
static volatile int s_shared_count = 0;
static volatile int s_stop_worker = 0;
static int *s_heap_ptr = RT_NULL;
static int s_tmp_created = 0;

static int s_pass_cnt = 0;
static int s_fail_cnt = 0;

static void check_item(int cond, const char *name)
{
    if (cond)
    {
        s_pass_cnt++;
        rt_kprintf("[os_demo][PASS] %s\n", name);
    }
    else
    {
        s_fail_cnt++;
        rt_kprintf("[os_demo][FAIL] %s\n", name);
    }
}

/* Only increment the counter in timer context. */
static void os_timer_cb(void *parameter)
{
    (void)parameter;
    s_timer_ticks++;
}

/* Protect the shared counter and post sequence numbers. */
static void os_worker_entry(void *parameter)
{
    int i;
    (void)parameter;

    for (i = 1; i <= WORKER_MSG_COUNT; i++)
    {
        if (s_stop_worker)
            break;

        if (rt_mutex_take(s_mtx, RT_WAITING_FOREVER) == RT_EOK)
        {
            s_shared_count++;
            rt_mutex_release(s_mtx);
        }

        if (rt_mq_send(s_mq, &i, sizeof(i)) != RT_EOK)
        {
            /* Do not block on a full queue. */
        }
        rt_thread_mdelay(10);
    }

    /* Signal completion of the batch. */
    rt_event_send(s_evt, EVENT_WORKER_DONE);

    /* Do not access shared resources after notification. */
    rt_sem_release(s_worker_done);
}

static void cleanup_all(void)
{
    s_stop_worker = 1;

    if (s_timer != RT_NULL)
    {
        rt_timer_stop(s_timer);
        rt_timer_delete(s_timer);
        s_timer = RT_NULL;
    }

    /* Stop the worker before releasing its resources. */
    if (s_worker != RT_NULL)
    {
        rt_sem_take(s_worker_done, RT_WAITING_FOREVER);
        s_worker = RT_NULL;
        rt_thread_mdelay(50); /* Allow thread cleanup. */
    }

    if (s_mq != RT_NULL)
    {
        rt_mq_delete(s_mq);
        s_mq = RT_NULL;
    }
    if (s_evt != RT_NULL)
    {
        rt_event_delete(s_evt);
        s_evt = RT_NULL;
    }
    if (s_worker_done != RT_NULL)
    {
        rt_sem_delete(s_worker_done);
        s_worker_done = RT_NULL;
    }
    if (s_mtx != RT_NULL)
    {
        rt_mutex_delete(s_mtx);
        s_mtx = RT_NULL;
    }

    if (s_heap_ptr != RT_NULL)
    {
        rt_free(s_heap_ptr);
        s_heap_ptr = RT_NULL;
    }

    if (s_tmp_created)
    {
        unlink(OS_DEMO_TMP_FILE);
        s_tmp_created = 0;
    }
}

static void demo_memory(void)
{
    rt_size_t total0 = 0, used0 = 0, max_used0 = 0;
    rt_size_t total1 = 0, used1 = 0, max_used1 = 0;
    int i;
    long sum = 0;

    rt_memory_info(&total0, &used0, &max_used0);
    s_heap_ptr = (int *)rt_calloc(64, sizeof(int));
    check_item(s_heap_ptr != RT_NULL, "rt_calloc: allocate 64 integers");
    if (s_heap_ptr == RT_NULL)
        return;

    for (i = 0; i < 64; i++)
        s_heap_ptr[i] = i + 1;

    s_heap_ptr = (int *)rt_realloc(s_heap_ptr, 128 * sizeof(int));
    check_item(s_heap_ptr != RT_NULL, "rt_realloc: grow to 128 integers");
    if (s_heap_ptr == RT_NULL)
        return;

    for (i = 64; i < 128; i++)
        s_heap_ptr[i] = i + 1;
    for (i = 0; i < 128; i++)
        sum += s_heap_ptr[i];

    /* Sum 1 through 128 = 8256. */
    check_item(sum == 8256L, "Data preserved after resize, sum = 8256");
    rt_memory_info(&total1, &used1, &max_used1);
    rt_kprintf("[os_demo] heap total=%u used(before=%u now=%u) max=%u bytes\n",
               (unsigned int)total1, (unsigned int)used0, (unsigned int)used1, (unsigned int)max_used1);

    /* Memory and string checks */
    {
        rt_uint8_t src[16], dst[16];
        rt_memset(src, 0x5A, sizeof(src));
        rt_memset(dst, 0, sizeof(dst));
        rt_memcpy(dst, src, sizeof(src));
        check_item(rt_memcmp(src, dst, sizeof(src)) == 0, "rt_memset/rt_memcpy/rt_memcmp");
    }

    rt_free(s_heap_ptr);
    s_heap_ptr = RT_NULL;
}

static void demo_ipc_thread_timer(void)
{
    int expected = 0;
    int msg = 0;
    int recv_cnt = 0;
    int guard = 0;
    rt_uint32_t recved = 0;
    rt_err_t ev_ret;

    s_timer = rt_timer_create("os_t", os_timer_cb, RT_NULL,
                              rt_tick_from_millisecond(50),
                              RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER);
    check_item(s_timer != RT_NULL, "rt_timer_create: 50 ms periodic timer");

    s_mtx = rt_mutex_create("os_m", RT_IPC_FLAG_FIFO);
    s_worker_done = rt_sem_create("os_s", 0, RT_IPC_FLAG_FIFO);
    s_mq = rt_mq_create("os_q", sizeof(int), 32, RT_IPC_FLAG_FIFO);
    s_evt = rt_event_create("os_e", RT_IPC_FLAG_FIFO);
    check_item(s_mtx && s_worker_done && s_mq && s_evt, "Create mutex, semaphore, queue and event");

    if (s_timer == RT_NULL || s_mtx == RT_NULL || s_worker_done == RT_NULL || s_mq == RT_NULL || s_evt == RT_NULL)
        return;

    rt_timer_start(s_timer);

    s_worker = rt_thread_create("os_w", os_worker_entry, RT_NULL,
                                8192, 25, 10);
    check_item(s_worker != RT_NULL, "rt_thread_create: start worker");
    if (s_worker == RT_NULL)
        return;

    if (rt_thread_startup(s_worker) != RT_EOK)
    {
        check_item(0, "rt_thread_startup");
        rt_thread_delete(s_worker);
        s_worker = RT_NULL;
        return;
    }

    /* Receive 20 sequence numbers. */
    while (recv_cnt < WORKER_MSG_COUNT && guard < 200)
    {
        rt_ssize_t n = rt_mq_recv(s_mq, &msg, sizeof(msg), rt_tick_from_millisecond(50));
        if (n > 0)
        {
            recv_cnt++;
            expected += msg;
        }
        guard++;
    }

    /* Wait for the completion bit and clear it on receipt. */
    ev_ret = rt_event_recv(s_evt, EVENT_WORKER_DONE,
                           RT_EVENT_FLAG_OR | RT_EVENT_FLAG_CLEAR,
                           rt_tick_from_millisecond(2000), &recved);

    check_item(recv_cnt == WORKER_MSG_COUNT, "rt_mq_recv: receive 20 messages");
    check_item(expected == WORKER_MSG_COUNT * (WORKER_MSG_COUNT + 1) / 2,
               "Message checksum = 210");
    check_item(ev_ret == RT_EOK && recved == EVENT_WORKER_DONE, "rt_event_recv: completion bit received");

    if (rt_mutex_take(s_mtx, RT_WAITING_FOREVER) == RT_EOK)
    {
        check_item(s_shared_count == WORKER_MSG_COUNT, "Shared counter = 20 under mutex");
        rt_mutex_release(s_mtx);
    }

    rt_thread_mdelay(120);
    check_item(s_timer_ticks >= 2, "Periodic timer callback fired repeatedly");
    rt_kprintf("[os_demo] timer fired %u times, mq msgs=%d\n",
               (unsigned int)s_timer_ticks, recv_cnt);
}

static void demo_files(void)
{
    int fd = -1;
    int n_wr = 0, n_rd = 0;
    rt_uint8_t wbuf[64];
    rt_uint8_t rbuf[64];
    struct stat st;
    int st_ret;
    char cwd_buf[64];

    rt_memset(wbuf, 0x31, sizeof(wbuf));
    rt_memset(rbuf, 0, sizeof(rbuf));

    fd = open(OS_DEMO_TMP_FILE, O_RDWR | O_CREAT | O_TRUNC, 0666);
    check_item(fd >= 0, "open: create /os_demo_tmp.bin");
    if (fd < 0)
        return;
    s_tmp_created = 1;

    n_wr = write(fd, wbuf, sizeof(wbuf));
    lseek(fd, 0, SEEK_SET);
    n_rd = read(fd, rbuf, sizeof(rbuf));
    close(fd);
    fd = -1;

    st_ret = stat(OS_DEMO_TMP_FILE, &st);
    check_item(n_wr == (int)sizeof(wbuf) && n_rd == (int)sizeof(rbuf) &&
               rt_memcmp(wbuf, rbuf, sizeof(wbuf)) == 0,
               "write/lseek/read: 64 bytes match");
    check_item(st_ret == 0 && (int)st.st_size == (int)sizeof(wbuf), "stat: file size = 64 bytes");

    check_item(unlink(OS_DEMO_TMP_FILE) == 0, "unlink: remove temporary file");
    s_tmp_created = 0;

    if (getcwd(cwd_buf, sizeof(cwd_buf)) != RT_NULL)
        rt_kprintf("[os_demo] Current directory: %s\n", cwd_buf);

    /* List at most four entries from the TF card root. */
    {
        DIR *dp = opendir("/");
        int shown = 0;
        check_item(dp != RT_NULL, "opendir: open root directory /");
        if (dp != RT_NULL)
        {
            struct dirent *de;
            while ((de = readdir(dp)) != RT_NULL && shown < 4)
            {
                rt_kprintf("[os_demo]   root entry: %s (type=%u)\n", de->d_name, (unsigned int)de->d_type);
                shown++;
            }
            closedir(dp);
        }
    }
}

static void demo_tick_time_math(void)
{
    rt_tick_t t0 = rt_tick_get();
    rt_tick_t dt_ms;
    time_t now;
    struct tm *ptm = RT_NULL;
    char line[96];
    double val;

    rt_thread_mdelay(50);
    dt_ms = rt_tick_get() - t0;
    check_item(dt_ms >= 40, "Tick count and rt_thread_mdelay(50)");
    rt_kprintf("[os_demo] tick elapsed=%u ticks, 50ms = %u ticks (tick_per_sec=%d)\n",
               (unsigned int)dt_ms, (unsigned int)rt_tick_from_millisecond(50), (int)RT_TICK_PER_SECOND);

    now = time(NULL);
    ptm = localtime(&now);
    if (ptm != RT_NULL)
    {
        snprintf(line, sizeof(line), "RTC: %d-%02d-%02d %02d:%02d:%02d",
                 ptm->tm_year + 1900, ptm->tm_mon + 1, ptm->tm_mday,
                 ptm->tm_hour, ptm->tm_min, ptm->tm_sec);
        rt_kprintf("[os_demo] %s\n", line);
        check_item(ptm->tm_mon >= 0 && ptm->tm_mon <= 11 && ptm->tm_mday >= 1 && ptm->tm_mday <= 31,
                   "RTC time/localtime fields in range");
    }
    else
    {
        check_item(0, "localtime returned a valid pointer");
    }

    /* Print scaled integers to avoid floating-point formatting. */
    val = sqrt(2.0) + sin(0.0);
    rt_kprintf("[os_demo] libm sqrt(2)+sin(0) x10000 = %d\n", (int)(val * 10000.0));
    check_item((int)(val * 10000.0) == 14142, "sqrt/sin accuracy");

    /* Restore the previous critical level. */
    {
        static volatile int crit_counter = 0;
        rt_base_t level = rt_enter_critical();
        crit_counter++;
        rt_exit_critical_safe(level);
        check_item(crit_counter == 1, "rt_enter_critical / rt_exit_critical_safe pairing");
    }
}

int module_init(void)
{
    /* The app manager calls main. */
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    rt_kprintf("\n========== os_demo: OS self-test (no UI or VNA changes) ==========\n");
    demo_tick_time_math();
    demo_memory();
    demo_ipc_thread_timer();
    if (!app_elf_stop_requested())
        demo_files();

    rt_kprintf("[os_demo] PASS=%d, FAIL=%d. Returning to the app manager.\n", s_pass_cnt, s_fail_cnt);
    return (s_fail_cnt == 0) ? 0 : -1;
}

void app_exit(void)
{
    cleanup_all();
    rt_kprintf("[os_demo] app_exit: resources and temporary files cleaned up.\n");
}
