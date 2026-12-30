/* Wait for up to three frames without changing settings. Paused sweeps may time out.
 * Build from UserSDK: python tools/sdk.py build ./examples/usersdk_quickstart_my_app.c
 * Copy out/usersdk_quickstart_my_app.elf to the TF card and launch it from the app manager.
 */
#include "vna_sdk.h"

/* The application waits for notifications and does not retain frame pointers. */
static void on_frame(const vna_data_span_t *data, void *user)
{
    (void)data;
    (void)user;
}

/* The app manager calls main. */
int module_init(void)
{
    return 0;
}

int main(int argc, char **argv)
{
    vna_sub_t sub = 0;
    int i;
    (void)argc;
    (void)argv;

    if (vna_meas_subscribe_data(on_frame, RT_NULL, 0, &sub) != VNA_OK)
    {
        rt_kprintf("subscribe failed\n");
        return -1;
    }

    /* Wait up to one second per frame and print sequence and point counts. */
    for (i = 0; i < 3 && !app_elf_stop_requested(); ++i)
    {
        int rc = vna_meas_wait_data(sub, 1000);
        if (rc == VNA_OK)
        {
            vna_data_info_t info;
            if (vna_data_get_info(&info) == VNA_OK)
            {
                rt_kprintf("scan %d: seq=%u points=%u expanded=%u\n",
                           i + 1, (unsigned int)info.data_seq,
                           (unsigned int)info.points,
                           (unsigned int)info.expanded_points);
            }
        }
        else
        {
            rt_kprintf("wait failed: rc=%d\n", rc);
        }
    }

    (void)vna_meas_unsubscribe(sub);
    return 0;
}
