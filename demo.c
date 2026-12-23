#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <signal.h>
#include <poll.h>
#include <ctype.h>
#include <stdarg.h>
#include <errno.h>

static struct termios saved;
static volatile sig_atomic_t running = 1, resized;
static int count, selected, mouse = 1, paste;
static int columns = 80, rows = 24;
static char text[1024], events[5][256];
static size_t text_len;
static long action_version;

static int has_capability(const char *capabilities, const char *name) {
    size_t length = strlen(name);
    const char *word = capabilities;
    while (*word) {
        while (isspace((unsigned char)*word)) word++;
        const char *end = word;
        while (*end && !isspace((unsigned char)*end)) end++;
        if ((size_t)(end - word) == length && !strncmp(word, name, length)) return 1;
        word = end;
    }
    return 0;
}

static int check_action_environment(void) {
    const char *version = getenv("MAGISK_ACTION_VERSION");
    const char *capabilities = getenv("MAGISK_ACTION_CAPABILITIES");
    if (!version || !*version) {
        puts("未检测到 Magisk Action 接口版本，当前管理器可能是旧版或不支持交互输入。");
        puts("请使用支持 MAGISK_ACTION_VERSION 和 MAGISK_ACTION_CAPABILITIES 的 Magisk，");
        puts("然后从模块页面点击 Action。演示已退出，不会等待输入。");
        return 0;
    }

    char *end;
    errno = 0;
    action_version = strtol(version, &end, 10);
    if (errno || end == version || *end) {
        puts("无法识别 MAGISK_ACTION_VERSION，请更新 Magisk 的 Action 界面。");
        return 0;
    }
    if (action_version < 1) {
        puts("Magisk Action 接口版本过旧，此演示需要版本 1 或更新版本。");
        return 0;
    }

    const char *required[] = {"keyboard", "mouse", "paste", "resize"};
    int supported = 1;
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++) {
        if (!capabilities || !has_capability(capabilities, required[i])) {
            printf("当前 Action 界面缺少能力：%s\n", required[i]);
            supported = 0;
        }
    }
    if (!supported) {
        puts("请更新到支持键盘、触摸、粘贴和窗口尺寸同步的 Magisk Action 界面。");
        puts("演示已退出，不会等待输入。");
    }
    return supported;
}

static void stop(int sig) { (void)sig; running = 0; }
static void winch(int sig) { (void)sig; resized = 1; }
static void event(const char *fmt, ...) {
    memmove(events[1], events[0], sizeof(events[0]) * 4);
    va_list args;
    va_start(args, fmt);
    vsnprintf(events[0], sizeof(events[0]), fmt, args);
    va_end(args);
}
static void line(int row, const char *fmt, ...) {
    if (row > rows) return;
    printf("\033[%d;1H\033[2K", row);
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}
static void mouse_mode(void) {
    printf(mouse ? "\033[?1002h\033[?1006h" : "\033[?1002l\033[?1006l");
}
static void draw(void) {
    struct winsize size;
    if (ioctl(0, TIOCGWINSZ, &size) == 0) {
        columns = size.ws_col; rows = size.ws_row;
    }
    printf("\033[2J");
    line(1, "\033[1;36mMagisk Action 输入演示\033[0m");
    line(2, "Action API: %ld   keyboard mouse paste resize", action_version);
    line(3, "方向键选按钮，Enter 确认；也可直接触摸");
    line(4, "右上角打开键盘，输入中文或粘贴文字");
    printf("\033[6;1H");
    const char *buttons[] = {"[+ Add]", "[- Sub]", mouse ? "[Mouse:ON]" : "[Mouse:OFF]", "[ Exit ]"};
    const int positions[] = {1, 11, 21, 37};
    for (int i = 0; i < 4; i++) {
        printf("\033[6;%dH%s%s\033[0m", positions[i], i == selected ? "\033[30;46m" : "", buttons[i]);
    }
    line(8, "计数: \033[1;33m%d\033[0m    窗口: %d x %d", count, columns, rows);
    line(10, "输入: %s\033[7m \033[0m", text);
    line(12, "Enter 提交文字；空输入时执行选中按钮");
    line(13, "触摸按钮操作；拖动看坐标；滚轮改计数");
    line(14, "Ctrl+R 清空，Ctrl+C 退出；键栏可横滑");
    line(16, "\033[1m最近事件\033[0m");
    for (int i = 0; i < 5; i++) line(17 + i, "%s", events[i]);
    fflush(stdout);
}
static void activate(int button) {
    selected = button;
    switch (button) {
        case 0: count++; event("Add -> %d", count); break;
        case 1: count--; event("Sub -> %d", count); break;
        case 2: mouse = !mouse; mouse_mode(); event("Mouse %s", mouse ? "ON" : "OFF"); break;
        case 3: running = 0; break;
    }
}
static void append(unsigned char ch) {
    if (text_len + 1 >= sizeof(text)) return;
    if (ch == '\r' || ch == '\n') ch = ' ';
    if (ch < 32 || ch == 127) return;
    text[text_len++] = (char)ch;
    text[text_len] = 0;
}
static void key(unsigned char ch) {
    if (paste) { append(ch); return; }
    if (ch == 3) { running = 0; return; }
    if (ch == 18) { count = 0; text_len = 0; text[0] = 0; event("Ctrl+R reset"); return; }
    if (ch == 127 || ch == 8) {
        if (text_len) {
            do { text_len--; } while (text_len && ((unsigned char)text[text_len] & 0xc0) == 0x80);
            text[text_len] = 0;
        }
        return;
    }
    if (ch == '\r' || ch == '\n') {
        if (text_len) {
            event("Text: %.220s", text);
            text_len = 0; text[0] = 0;
        } else activate(selected);
        return;
    }
    append(ch);
}
static void escape(const char *seq) {
    size_t len = strlen(seq);
    if (!strcmp(seq, "[200~")) { paste = 1; event("Paste start"); return; }
    if (!strcmp(seq, "[201~")) { paste = 0; event("Paste end (%zu bytes)", text_len); return; }
    if (seq[0] == '[' && seq[1] == '<') {
        int button, x, y; char type;
        if (sscanf(seq, "[<%d;%d;%d%c", &button, &x, &y, &type) == 4) {
            event("Touch: col=%d row=%d code=%d %s", x, y, button, type == 'm' ? "release" : "press/move");
            if (type == 'M' && (button & 64)) { count += (button & 1) ? -1 : 1; return; }
            if (type == 'M' && (button & 3) == 0 && !(button & 32) && y == 6) {
                if (x >= 1 && x <= 7) activate(0);
                else if (x >= 11 && x <= 17) activate(1);
                else if (x >= 21 && x <= 33) activate(2);
                else if (x >= 37 && x <= 44) activate(3);
            }
        }
        return;
    }
    if (len >= 2 && (seq[0] == '[' || seq[0] == 'O')) {
        switch (seq[len - 1]) {
            case 'A': case 'D': selected = (selected + 3) % 4; break;
            case 'B': case 'C': selected = (selected + 1) % 4; break;
            case '~': if (!strcmp(seq, "[3~")) { text_len = 0; text[0] = 0; } break;
        }
    }
    event("Key: ESC%s", seq);
}
int main(void) {
    // Check the declared interface before changing terminal settings.
    if (!check_action_environment()) return 1;
    if (!isatty(0) || !isatty(1) || tcgetattr(0, &saved)) {
        puts("请从 Magisk 的交互式 Action 页面运行此演示，stdin 和 stdout 必须连接到终端。");
        return 1;
    }
    struct termios raw = saved;
    cfmakeraw(&raw);
    if (tcsetattr(0, TCSANOW, &raw)) return 1;
    signal(SIGINT, stop); signal(SIGTERM, stop); signal(SIGHUP, stop); signal(SIGWINCH, winch);
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("\033[?1049h\033[?25l\033[?7l\033[?1h\033[?2004h");
    mouse_mode(); event("Ready. Tap Add or open the keyboard."); draw();
    char sequence[128]; size_t seq_len = 0; int escaped = 0;
    while (running) {
        if (resized) { resized = 0; event("SIGWINCH: terminal resized"); draw(); }
        struct pollfd fd = {STDIN_FILENO, POLLIN, 0};
        int ready = poll(&fd, 1, 100);
        if (ready < 0) continue;
        if (!ready) {
            if (escaped) { escaped = 0; seq_len = 0; event("Key: Esc"); draw(); }
            continue;
        }
        unsigned char bytes[512]; ssize_t n = read(0, bytes, sizeof(bytes));
        if (n <= 0) break;
        for (ssize_t i = 0; i < n && running; i++) {
            unsigned char ch = bytes[i];
            if (ch == 27) { escaped = 1; seq_len = 0; continue; }
            if (!escaped) { key(ch); continue; }
            if (seq_len + 1 >= sizeof(sequence)) { escaped = 0; seq_len = 0; continue; }
            sequence[seq_len++] = (char)ch; sequence[seq_len] = 0;
            if (seq_len == 1 && ch != '[' && ch != 'O') {
                event("Alt+%c", isprint(ch) ? ch : '?'); escaped = 0;
            } else if (seq_len > 1 && ch >= 0x40 && ch <= 0x7e) {
                escape(sequence); escaped = 0; seq_len = 0;
            }
        }
        draw();
    }
    printf("\033[?1002l\033[?1006l\033[?2004l\033[?1l\033[?7h\033[?25h\033[?1049l");
    tcsetattr(0, TCSANOW, &saved);
    puts("\r\n演示已结束。返回模块页面，再次点击 Action 可重新开始。\r");
    return 0;
}
