/* CSV export and calibration file operations. Only the worker touches the filesystem. */
#include "ui.h"

#define CSV_DIR "/mini_vna"
#define CSV_PATH CSV_DIR "/mini_vna_trace.csv"
#define CAL_DIR "/cal/normal"
#define OPEN_PATH CSV_DIR "/port_open.s1p"

static slot_result_t s_files;
volatile int s_slot_mode;
static int s_slot_wait, s_confirm = -1;

static int ensure_directory(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0) return S_ISDIR(st.st_mode) ? VNA_OK : VNA_ERR_IO;
    if (mkdir(path, 0755) == 0) return VNA_OK;
    /* Another task may have created the directory after our first check. */
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode) ? VNA_OK : VNA_ERR_IO;
}

/* Only the worker accesses storage. DFS uses absolute paths and the
 * firmware calibration functions use the corresponding FatFs drive. */
static cal_slot_t read_slot(int index, char *path, size_t size, int listing)
{
    struct stat st;
    cal_slot_t slot = {0};
    snprintf(path, size, "0:" CAL_DIR "/%d.cal", index);
    slot.occupied = stat(path + 2, &st) == 0;
    /* Avoid allocating the firmware parser's full calibration buffer for
     * empty slots. Always check FatFs again before saving or recalling. */
    if (listing && !slot.occupied) return slot;
    int rc = cal_file_parse(path, &slot.start, &slot.stop, &slot.points);
    if (rc != 3) slot.occupied = 1;
    slot.valid = rc == 0 && slot.start >= MIN_HZ && slot.start <= slot.stop &&
                 slot.stop <= max_hz() && slot.points >= VNA_SWEEP_MIN_POINTS &&
                 slot.points <= VNA_SWEEP_MAX_POINTS;
    return slot;
}

static const char *recall_slot(char *path, int running)
{
    int rc = set_run(0);
    if (rc == VNA_OK) rc = vna_sweep_wait_applied(3000);
    if (rc != VNA_OK || s_worker_stop || cal_recall(path) != 0) {
        if (running && !s_worker_stop) set_run(1);
        return "Recall failed. Check the file and sweep state.";
    }
    /* Recommit the loaded grid even in Hold to reject the previous DUT frame. */
    vna_sweep_cfg_t cfg;
    reset_acquisition();
    if (vna_sweep_get_cfg(&cfg) == VNA_OK) {
        cfg.run_enabled = running;
        if (vna_sweep_set_cfg(&cfg) == VNA_OK) return RT_NULL;
    }
    if (running) set_run(1);
    return "Calibration loaded. Check sweep settings.";
}

static const char *slot_command(request_t req)
{
    char path[40];
    if (req.cmd == CMD_LIST_SLOTS) {
        for (int i = 0; i < SLOT_COUNT && !s_worker_stop; ++i)
            s_files.slots[i] = read_slot(i, path, sizeof(path), 1);
        return RT_NULL;
    }
    if (req.a >= SLOT_COUNT) return "Invalid slot.";
    int i = (int)req.a;
    vna_state_t state;
    if (vna_get_state(&state) != VNA_OK || state.single_pending || state.cal_busy ||
        cal_pending() || (cal_step() && cal_step() != CAL_COMPLETE))
        return "Wait for the instrument to finish.";
    cal_slot_t *slot = &s_files.slots[i];
    *slot = read_slot(i, path, sizeof(path), 0);
    if (req.cmd == CMD_RECALL_SLOT) {
        if (!slot->valid || cal_step()) return "Calibration unavailable.";
        const char *error = recall_slot(path, state.running);
        if (error) return error;
    } else {
        if (slot->occupied && !req.b) {
            s_files.confirm = i;
            return RT_NULL;
        }
        if (!(state.cal_status & VNA_CAL_STATUS_APPLIED)) return "Apply a calibration before saving.";
        vna_sweep_cfg_t cfg;
        if (vna_sweep_get_cfg(&cfg) != VNA_OK || (cal_step() && !cal_same_sweep(&cfg)))
            return "Check the calibration sweep settings.";
        if (ensure_directory("/cal") != VNA_OK || ensure_directory(CAL_DIR) != VNA_OK ||
            cal_save(path) != 0) return "Save failed. Check the TF card.";
        *slot = read_slot(i, path, sizeof(path), 0);
        if (!slot->valid) return "Cannot verify the saved file.";
    }
    s_files.done = 1;
    snprintf(s_files.message, sizeof(s_files.message), "%s Local %d",
             req.cmd == CMD_SAVE_SLOT ? "Saved to" : "Recalled", i);
    return RT_NULL;
}

void storage_request(request_t req)
{
    s_files.done = 0;
    s_files.confirm = -1;
    s_files.message[0] = 0;
    const char *error = slot_command(req);
    if (error) snprintf(s_files.message, sizeof(s_files.message), "%s", error);
    ++s_files.reply;
}

void storage_snapshot(slot_result_t *out)
{
    *out = s_files;
}

int save_csv(char *note, size_t size)
{
    vna_state_t state;
    vna_data_info_t frame;
    int rc = vna_get_state(&state);
    if (rc == VNA_OK) rc = vna_data_get_info(&frame);
    if (rc == VNA_OK && (!frame_matches(&frame, &state) || state.single_pending || state.cal_busy)) {
        snprintf(note, size, "CSV not saved. Wait for a complete sweep.");
        return rc;
    }
    if (rc != VNA_OK) return rc;
    rc = ensure_directory(CSV_DIR);
    if (rc != VNA_OK) {
        snprintf(note, size, "Cannot open or create " CSV_DIR ". Check the TF card.");
        return rc;
    }
    rc = vna_data_export_csv(CSV_PATH);
    if (rc == VNA_OK)
        snprintf(note, size, "Saved " CSV_PATH);
    else if (rc == VNA_ERR_IO)
        snprintf(note, size, "CSV write failed. Check the TF card.");
    return rc;
}

/* Fixed-point text keeps the target's newlib-nano printf away from floating
 * point conversions and 64-bit length modifiers. */
static void fixed_text(char *out, size_t size, double v)
{
    uint64_t scaled = (uint64_t)(fabs(v) * 1e9 + 0.5);
    snprintf(out, size, "%s%lu.%09lu", v < 0 && scaled ? "-" : "",
             (unsigned long)(scaled / 1000000000u), (unsigned long)(scaled % 1000000000u));
}

static int write_text(int fd, const char *text)
{
    size_t len = strlen(text);
    return write(fd, text, len) == (int)len ? VNA_OK : VNA_ERR_IO;
}

/* Write one OPEN capture as a single-port Touchstone file. Only strictly
 * rising, finite records are kept; the parser needs at least three. */
int save_open_s1p(const uint64_t *hz, const float (*s11)[2], int count)
{
    if (ensure_directory(CSV_DIR) != VNA_OK) return OPEN_WRITE_FAILED;
    int fd = open(OPEN_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return OPEN_WRITE_FAILED;
    int rc = write_text(fd, "! miniVNA port extension OPEN capture\n# MHz S RI R 50\n");
    int records = 0;
    uint64_t last = 0;
    for (int i = 0; rc == VNA_OK && i < count; ++i) {
        double re = s11[i][0], im = s11[i][1];
        if ((records && hz[i] <= last) || !isfinite(re) || !isfinite(im) ||
            fabs(re) > 999999.0 || fabs(im) > 999999.0)
            continue;
        char a[24], b[24], line[96];
        fixed_text(a, sizeof(a), re);
        fixed_text(b, sizeof(b), im);
        snprintf(line, sizeof(line), "%lu.%06lu %s %s\n", (unsigned long)(hz[i] / MHZ),
                 (unsigned long)(hz[i] % MHZ), a, b);
        rc = write_text(fd, line);
        last = hz[i];
        ++records;
    }
    if (close(fd) != 0) rc = VNA_ERR_IO;
    if (rc != VNA_OK) return OPEN_WRITE_FAILED;
    return records >= 3 ? records : OPEN_TOO_FEW;
}

enum { SLOT_H = 86, SLOT_GAP = 6, SLOT_PANEL_H = 364 };

/* The picker panel and its overwrite question share one area. */
lv_area_t slot_area(void)
{
    int y = (s_h - SLOT_PANEL_H) / 2;
    return (lv_area_t){12, y, s_w - 13, y + SLOT_PANEL_H - 1};
}

static lv_area_t slot_bounds(int i)
{
    int width = (s_w - 48) / SLOT_COLS;
    int x = (s_w - width * SLOT_COLS + SLOT_GAP) / 2 + i % SLOT_COLS * width;
    int y = (s_h - SLOT_PANEL_H) / 2 + 60 + i / SLOT_COLS * SLOT_H;
    return (lv_area_t){x, y, x + width - SLOT_GAP - 1, y + SLOT_H - SLOT_GAP - 1};
}

static void draw_slot_range(const cal_slot_t *slot, int x, int y, int w)
{
    char a[24], b[24], text[56];
    /* Keep exact Hz precision whenever the label fits. */
    for (uint32_t unit = 1; unit <= MHZ; unit *= 10) {
        mhz_text(a, sizeof(a), (slot->start + unit / 2) / unit * unit);
        mhz_text(b, sizeof(b), (slot->stop + unit / 2) / unit * unit);
        snprintf(text, sizeof(text), "%s-%s MHz", a, b);
        int n = strlen(text);
        if (lv_txt_get_width(text, n, &freetype_font_16, 0, LV_TXT_FLAG_NONE) <= w) {
            label(x, y, w, CENTER, 16, CYAN, text);
            return;
        }
        if (lv_txt_get_width(text, n, &freetype_font_10, 0, LV_TXT_FLAG_NONE) <= w) break;
    }
    label(x, y, w, CENTER, 10, CYAN, text);
}

void draw_slots(void)
{
    const slot_result_t *files = &s_ui_snap.files;
    int y = (s_h - SLOT_PANEL_H) / 2;
    int save = s_slot_mode == CMD_SAVE_SLOT;
    box(12, y, s_w - 24, SLOT_PANEL_H, 10, PANEL);
    label(30, y + 29, 300, LEFT, 20, TEXT, save ? "Save Calibration" : "Recall Calibration");
    if (!s_slot_wait) label(s_w - 124, y + 29, 94, RIGHT, 18, CYAN, "Cancel");
    if (s_slot_wait) {
        label(24, s_h / 2, s_w - 48, CENTER, 20, MUTED, "Accessing calibration files...");
        return;
    }
    for (int i = 0; i < SLOT_COUNT; ++i) {
        lv_area_t a = slot_bounds(i);
        int w = a.x2 - a.x1 + 1, h = a.y2 - a.y1 + 1;
        const cal_slot_t *slot = &files->slots[i];
        char name[16];
        snprintf(name, sizeof(name), "Local %d", i);
        box(a.x1, a.y1, w, h, 6, slot->valid ? FOCUS : save ? GRID : BG);
        label(a.x1, a.y1 + (slot->valid ? 25 : h / 2), w, CENTER, 18,
              save || slot->valid ? TEXT : MUTED, name);
        if (slot->valid) draw_slot_range(slot, a.x1 + 2, a.y1 + 55, w - 4);
    }
    label(28, y + 338, s_w - 56, LEFT, 16, files->message[0] ? GOLD : MUTED,
          files->message[0] ? files->message : save ? "Select a destination."
          : "Select a calibration to load its sweep settings.");
    if (s_confirm >= 0) {
        char text[56];
        int x = s_w / 2 - 198, top = s_h / 2 - 78;
        lv_area_t shade = {12, y, s_w - 13, y + SLOT_PANEL_H - 1};
        dim_area(&shade, 10, LV_OPA_70);
        snprintf(text, sizeof(text), "Overwrite Local %d?", s_confirm);
        box(x - 2, top - 2, 400, 160, 10, RULE);
        box(x, top, 396, 156, 9, PANEL);
        label(x, top + 44, 396, CENTER, 20, TEXT, text);
        box(x + 18, top + 86, 170, 50, 6, GRID);
        box(x + 208, top + 86, 170, 50, 6, GOLD);
        label(x + 18, top + 111, 170, CENTER, 18, TEXT, "Cancel");
        label(x + 208, top + 111, 170, CENTER, 18, BG, "Overwrite");
    }
}

void open_slots(int mode)
{
    if (!post_request((request_t){CMD_LIST_SLOTS, 0, 0})) return;
    s_slot_mode = mode;
    s_slot_wait = 1;
    s_confirm = -1;
}

void slot_click(int x, int y)
{
    if (s_slot_wait) return;
    if (s_confirm >= 0) {
        x -= s_w / 2 - 198;
        y -= s_h / 2 - 78;
        if (y < 86 || y >= 136) return;
        if (x >= 18 && x < 188) s_confirm = -1;
        else if (x >= 208 && x < 378)
            s_slot_wait = post_request((request_t){CMD_SAVE_SLOT, s_confirm, 1});
        return;
    }
    int top = (s_h - SLOT_PANEL_H) / 2;
    if (x >= s_w - 124 && y >= top && y < top + 56) {
        s_slot_mode = 0;
        return;
    }
    for (int i = 0; i < SLOT_COUNT; ++i) {
        lv_area_t a = slot_bounds(i);
        if (x < a.x1 || x > a.x2 || y < a.y1 || y > a.y2) continue;
        const cal_slot_t *slot = &s_ui_snap.files.slots[i];
        if (s_slot_mode == CMD_RECALL_SLOT && !slot->valid) return;
        if (s_slot_mode == CMD_SAVE_SLOT && slot->occupied) s_confirm = i;
        else s_slot_wait = post_request((request_t){s_slot_mode, i, 0});
        return;
    }
}

int storage_reply(const mini_snap_t *next)
{
    if (!s_slot_wait || s_ui_snap.files.reply == next->files.reply) return 0;
    s_slot_wait = 0;
    s_confirm = next->files.confirm;
    if (next->files.done) {
        s_slot_mode = 0;
        notice(next->files.message);
    }
    return 1;
}
