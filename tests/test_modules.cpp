// Host-based tests for DeskPet modules.
// Compile: g++ -std=c++17 -o test_modules test_modules.cpp && ./test_modules

#include <cassert>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

// ── Mock Arduino types ──────────────────────────────────────────────────────

static uint32_t mock_millis = 0;
uint32_t millis() { return mock_millis; }

// Inputs
enum class InputEvent { NONE, ROT_CW, ROT_CCW, BTN_SHORT, BTN_LONG };

// Timer types (mirroring timer.h)
enum class TimerState : uint8_t { IDLE, RUNNING, PAUSED, SETUP };

struct TimerData {
    TimerState state = TimerState::IDLE;
    uint32_t target_ms = 0;
    uint32_t remaining_ms = 0;
};

// ── Notify queue (mirroring notify.h/cpp) ───────────────────────────────────

class Notify {
public:
    static constexpr uint8_t MAX_QUEUE = 4;
    static constexpr uint32_t DEFAULT_MS = 4000;

    void begin() { head_ = 0; count_ = 0; }

    void push(const char* title, const char* body, uint32_t ms = DEFAULT_MS) {
        if (count_ < MAX_QUEUE) {
            Item& it = q_[(head_ + count_) % MAX_QUEUE];
            strncpy(it.title, title, sizeof(it.title) - 1);
            it.title[sizeof(it.title) - 1] = '\0';
            strncpy(it.body, body, sizeof(it.body) - 1);
            it.body[sizeof(it.body) - 1] = '\0';
            it.until = mock_millis + ms;
            count_++;
        } else {
            head_ = (head_ + 1) % MAX_QUEUE;
            count_--;
            push(title, body, ms);
        }
    }

    void tick() {
        while (count_ > 0 && q_[head_].until <= mock_millis) {
            head_ = (head_ + 1) % MAX_QUEUE;
            count_--;
        }
    }

    bool current(char* title, size_t tsize, char* body, size_t bsize) const {
        if (count_ == 0 || tsize == 0 || bsize == 0) return false;
        const Item& it = q_[head_];
        strncpy(title, it.title, tsize);
        title[tsize - 1] = '\0';
        strncpy(body, it.body, bsize);
        body[bsize - 1] = '\0';
        return true;
    }

private:
    struct Item {
        char title[20];
        char body[48];
        uint32_t until;
    };
    Item q_[MAX_QUEUE];
    uint8_t head_ = 0;
    uint8_t count_ = 0;
};

// ── Timer module (mirroring timer.cpp logic) ────────────────────────────────

static TimerData g_timer;
static const uint32_t TIMER_DEFAULT_SETUP_MS = 90 * 60 * 1000u; // 90 min
static const uint32_t TIMER_MAX_MS = 7200 * 1000u;              // 2 hours

void timer_update(uint32_t now) {
    if (g_timer.state == TimerState::RUNNING && g_timer.target_ms > 0) {
        if (now >= g_timer.target_ms) {
            g_timer.state = TimerState::IDLE;
            g_timer.target_ms = 0;
        }
    }
}

void timer_enter_setup() {
    g_timer.state = TimerState::SETUP;
    g_timer.remaining_ms = TIMER_DEFAULT_SETUP_MS;
}

bool timer_confirm_setup(uint32_t now) {
    if (g_timer.remaining_ms > 0) {
        g_timer.target_ms = now + g_timer.remaining_ms;
        g_timer.state = TimerState::RUNNING;
        return true;
    } else {
        g_timer.state = TimerState::IDLE;
        return false;
    }
}

void timer_pause(uint32_t now) {
    if (g_timer.state == TimerState::PAUSED) {
        g_timer.target_ms = now + g_timer.remaining_ms;
        g_timer.state = TimerState::RUNNING;
    } else {
        g_timer.remaining_ms = g_timer.target_ms - now;
        g_timer.state = TimerState::PAUSED;
    }
}

void timer_resume(uint32_t now) {
    if (g_timer.state == TimerState::PAUSED) {
        g_timer.target_ms = now + g_timer.remaining_ms;
        g_timer.state = TimerState::RUNNING;
    }
}

void timer_clear() {
    g_timer.state = TimerState::IDLE;
    g_timer.target_ms = 0;
    g_timer.remaining_ms = 0;
}

void timer_cancel_setup() {
    g_timer.state = TimerState::IDLE;
}

void timer_adjust(int32_t delta_minutes) {
    if (g_timer.state == TimerState::SETUP) {
        int32_t delta_ms = delta_minutes * 60 * 1000;
        int32_t new_val = (int32_t)g_timer.remaining_ms + delta_ms;
        if (new_val < 60 * 1000) new_val = 60 * 1000;
        if (new_val > TIMER_MAX_MS) new_val = TIMER_MAX_MS;
        g_timer.remaining_ms = (uint32_t)new_val;
    }
}

bool timer_start(uint32_t seconds) {
    if (seconds < 1 || seconds > 7200) return false;
    g_timer.state = TimerState::SETUP;
    g_timer.remaining_ms = seconds * 1000u;
    return true;
}

TimerState timer_get_state() { return g_timer.state; }

uint32_t timer_remaining_secs() {
    if (g_timer.state == TimerState::IDLE) return 0;
    uint32_t now = millis();
    if (g_timer.state == TimerState::RUNNING && g_timer.target_ms > 0) {
        return (g_timer.target_ms > now) ? (g_timer.target_ms - now) / 1000 : 0;
    }
    if (g_timer.state == TimerState::PAUSED || g_timer.state == TimerState::SETUP) {
        return g_timer.remaining_ms / 1000;
    }
    return 0;
}

// Simulate webserver timer POST handler logic
struct WebTimerResult {
    bool ok;
    bool switch_to_timer_screen;
    std::string error;
};

WebTimerResult webserver_timer_post(int seconds) {
    if (seconds < 1 || seconds > 7200) {
        return {false, false, "ERR n must be 1-7200"};
    }
    if (timer_start(seconds)) {
        return {true, true, ""};
    }
    return {false, false, "ERR timer_start failed"};
}

// ── Test helpers ────────────────────────────────────────────────────────────

static int passed = 0;
static int failed = 0;

#define TEST(name) void name()
#define RUN(name) do { printf("  %-40s ", #name); name(); } while(0)
#define ASSERT(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); failed++; return; } passed++; } while(0)
#define ASSERT_EQ(a, b, msg) ASSERT((a) == (b), msg)
#define ASSERT_STR(a, b, msg) ASSERT(strcmp((a), (b)) == 0, msg)

// ── Tests ───────────────────────────────────────────────────────────────────

TEST(timer_initial_state) {
    g_timer = {};
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "initial state is IDLE");
    ASSERT_EQ(0u, g_timer.target_ms, "target_ms starts at 0");
    ASSERT_EQ(0u, g_timer.remaining_ms, "remaining_ms starts at 0");
}

TEST(timer_start_valid) {
    mock_millis = 1000;
    g_timer = {};
    ASSERT(timer_start(300), "start 300s returns true");
    ASSERT_EQ(TimerState::SETUP, g_timer.state, "state is SETUP after start");
    ASSERT_EQ(300000u, g_timer.remaining_ms, "remaining_ms = 300*1000");
}

TEST(timer_start_invalid_zero) {
    g_timer = {};
    ASSERT(!timer_start(0), "start 0 returns false");
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "state unchanged on invalid start");
}

TEST(timer_start_invalid_too_large) {
    g_timer = {};
    ASSERT(!timer_start(7201), "start 7201 returns false");
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "state unchanged on invalid start");
}

TEST(timer_start_boundary_max) {
    g_timer = {};
    ASSERT(timer_start(7200), "start 7200s returns true");
    ASSERT_EQ(TimerState::SETUP, g_timer.state, "state is SETUP");
    ASSERT_EQ(7200000u, g_timer.remaining_ms, "remaining_ms = 7200*1000");
}

TEST(timer_enter_setup_default) {
    g_timer = {};
    timer_enter_setup();
    ASSERT_EQ(TimerState::SETUP, g_timer.state, "state is SETUP");
    ASSERT_EQ(TIMER_DEFAULT_SETUP_MS, g_timer.remaining_ms, "remaining_ms = 90min default");
}

TEST(timer_confirm_setup_starts_running) {
    mock_millis = 1000;
    g_timer = {};
    timer_enter_setup();
    bool started = timer_confirm_setup(mock_millis);
    ASSERT(started, "confirm with positive remaining returns true");
    ASSERT_EQ(TimerState::RUNNING, g_timer.state, "state is RUNNING");
    ASSERT_EQ(1000 + TIMER_DEFAULT_SETUP_MS, g_timer.target_ms, "target = now + remaining");
}

TEST(timer_confirm_setup_zero_cancelled) {
    mock_millis = 1000;
    g_timer = {};
    g_timer.state = TimerState::SETUP;
    g_timer.remaining_ms = 0;
    bool started = timer_confirm_setup(mock_millis);
    ASSERT(!started, "confirm with zero remaining returns false");
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "state goes to IDLE on zero confirm");
}

TEST(timer_pause_running) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(600); // 10 min
    mock_millis = 2000;
    timer_confirm_setup(mock_millis); // start running
    mock_millis = 3000;
    timer_pause(mock_millis);
    ASSERT_EQ(TimerState::PAUSED, g_timer.state, "state is PAUSED");
    ASSERT_EQ(599000u, g_timer.remaining_ms, "remaining = target - now");
}

TEST(timer_resume_from_paused) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(600);
    mock_millis = 2000;
    timer_confirm_setup(mock_millis);
    mock_millis = 3000;
    timer_pause(mock_millis);
    // remaining should be ~599s worth
    uint32_t saved_remaining = g_timer.remaining_ms;

    mock_millis = 4000;
    timer_resume(mock_millis);
    ASSERT_EQ(TimerState::RUNNING, g_timer.state, "state is RUNNING after resume");
    ASSERT_EQ(4000u + saved_remaining, g_timer.target_ms, "target = now + remaining");
}

TEST(test_timer_clear) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(600);
    timer_confirm_setup(mock_millis);
    timer_clear();
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "state is IDLE after clear");
    ASSERT_EQ(0u, g_timer.target_ms, "target_ms cleared");
    ASSERT_EQ(0u, g_timer.remaining_ms, "remaining_ms cleared");
}

TEST(test_timer_cancel_setup) {
    mock_millis = 1000;
    g_timer = {};
    timer_enter_setup();
    timer_cancel_setup();
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "state is IDLE after cancel");
}

TEST(timer_adjust_positive) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(300); // 5 min setup
    timer_adjust(2);  // +2 min
    ASSERT_EQ(TimerState::SETUP, g_timer.state, "still in SETUP");
    ASSERT_EQ(420000u, g_timer.remaining_ms, "remaining = 7min");
}

TEST(timer_adjust_negative) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(300); // 5 min setup
    timer_adjust(-3); // -3 min
    ASSERT_EQ(120000u, g_timer.remaining_ms, "remaining = 2min");
}

TEST(timer_adjust_clamp_min) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(60); // 1 min setup
    timer_adjust(-5); // -5 min → should clamp to 60s
    ASSERT_EQ(60000u, g_timer.remaining_ms, "remaining clamped to 60s minimum");
}

TEST(timer_adjust_clamp_max) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(7200); // 2h setup
    timer_adjust(5);   // +5 min → should clamp to 7200s
    ASSERT_EQ(TIMER_MAX_MS, g_timer.remaining_ms, "remaining clamped to 7200s maximum");
}

TEST(timer_update_expires) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(5); // 5 seconds
    timer_confirm_setup(mock_millis);
    ASSERT_EQ(TimerState::RUNNING, g_timer.state, "state is RUNNING");

    mock_millis = 6001; // past target
    timer_update(mock_millis);
    ASSERT_EQ(TimerState::IDLE, g_timer.state, "state is IDLE after expiry");
}

TEST(timer_remaining_secs_running) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(300);
    timer_confirm_setup(mock_millis);
    ASSERT_EQ(300u, timer_remaining_secs(), "remaining secs from running target");
}

TEST(timer_remaining_secs_idle) {
    g_timer = {};
    ASSERT_EQ(0u, timer_remaining_secs(), "remaining is 0 when idle");
}

TEST(timer_remaining_secs_paused) {
    mock_millis = 1000;
    g_timer = {};
    timer_start(600);
    timer_confirm_setup(mock_millis);
    mock_millis = 2000;
    timer_pause(mock_millis);
    ASSERT_EQ(599u, timer_remaining_secs(), "remaining secs from paused remaining_ms");
}

// ── Notify queue tests ──────────────────────────────────────────────────────

TEST(notify_empty_initially) {
    Notify n;
    n.begin();
    char t[20], b[48];
    bool has_item = n.current(t, sizeof(t), b, sizeof(b));
    ASSERT(!has_item, "empty queue returns false");
}

TEST(notify_push_and_current) {
    Notify n;
    n.begin();
    mock_millis = 1000;
    n.push("TITLE", "BODY TEXT", 5000);
    char t[20], b[48];
    bool tmp = n.current(t, sizeof(t), b, sizeof(b));
    ASSERT(tmp, "current returns true after push");
    ASSERT_STR("TITLE", t, "title matches");
    ASSERT_STR("BODY TEXT", b, "body matches");
}

TEST(notify_tick_expires) {
    Notify n;
    n.begin();
    mock_millis = 1000;
    n.push("EXPIRE", "soon", 2000);
    char t2[2], b2[2];
    bool tmp = n.current(t2, sizeof(t2), b2, sizeof(b2));
    ASSERT(tmp, "visible before expiry");

    mock_millis = 3001; // past expiry
    n.tick();
    char t[20], b[48];
    bool has_after = n.current(t, sizeof(t), b, sizeof(b));
    ASSERT(!has_after, "expired item not visible after tick");
}

TEST(notify_queue_overflow_drops_oldest) {
    Notify n;
    n.begin();
    mock_millis = 1000;
    // Fill queue (MAX_QUEUE = 4)
    n.push("1", "one", 60000);
    n.push("2", "two", 60000);
    n.push("3", "three", 60000);
    n.push("4", "four", 60000);

    // Push a 5th — should drop oldest
    n.push("5", "five", 60000);

    char t[20], b[48];
    bool tmp = n.current(t, sizeof(t), b, sizeof(b));
    ASSERT(tmp, "has item after overflow");
    ASSERT_STR("2", t, "oldest dropped, second item now current");
}

TEST(notify_queue_truncates_title) {
    Notify n;
    n.begin();
    mock_millis = 1000;
    n.push("THIS_TITLE_IS_WAY_TOO_LONG_FOR_THE_BUFFER", "body", 5000);
    char t[20], b[48];
    n.current(t, sizeof(t), b, sizeof(b));
    ASSERT(strlen(t) == 19, "title truncated to 19 chars");
    ASSERT(t[strlen(t)] == '\0', "null-terminated");
}

TEST(notify_queue_truncates_body) {
    Notify n;
    n.begin();
    mock_millis = 1000;
    n.push("title", "THIS_BODY_IS_WAY_TOO_LONG_FOR_THE_BUFFER_AND_SHOULD_BE_TRUNCATED_TO_FIT", 5000);
    char t[20], b[48];
    n.current(t, sizeof(t), b, sizeof(b));
    ASSERT(strlen(b) == 47, "body truncated to 47 chars");
}

// ── Webserver timer POST simulation tests ───────────────────────────────────

TEST(webserver_timer_post_valid) {
    g_timer = {};
    auto result = webserver_timer_post(300);
    ASSERT(result.ok, "POST /timer?n=300 succeeds");
    ASSERT(result.switch_to_timer_screen, "requests screen switch");
    ASSERT_EQ(TimerState::SETUP, g_timer.state, "timer in SETUP after web POST");
}

TEST(webserver_timer_post_zero) {
    g_timer = {};
    auto result = webserver_timer_post(0);
    ASSERT(!result.ok, "POST /timer?n=0 fails");
    ASSERT_STR("ERR n must be 1-7200", result.error.c_str(), "correct error message");
}

TEST(webserver_timer_post_too_large) {
    g_timer = {};
    auto result = webserver_timer_post(7201);
    ASSERT(!result.ok, "POST /timer?n=7201 fails");
    ASSERT_STR("ERR n must be 1-7200", result.error.c_str(), "correct error message");
}

TEST(webserver_timer_post_boundary_max) {
    g_timer = {};
    auto result = webserver_timer_post(7200);
    ASSERT(result.ok, "POST /timer?n=7200 succeeds (boundary)");
}

// ── LED module tests ────────────────────────────────────────────────────────

static uint32_t led_until = 0;
static bool led_on = false;

void led_trigger(uint32_t duration_ms) {
    led_until = mock_millis + duration_ms;
}

bool led_is_active(uint32_t now) {
    return now < led_until;
}

TEST(led_trigger_sets_flash_window) {
    mock_millis = 1000;
    led_until = 0;
    led_trigger(500);
    ASSERT(led_is_active(1200), "LED active within flash window");
}

TEST(led_triggers_expire) {
    mock_millis = 1000;
    led_until = 0;
    led_trigger(500);
    ASSERT(!led_is_active(1500), "LED inactive after flash window");
}

TEST(led_retrigger_overwrites) {
    mock_millis = 1000;
    led_until = 0;
    led_trigger(200);
    ASSERT(led_is_active(1150), "LED active at old expiry");
    mock_millis = 1100;
    led_trigger(300);
    ASSERT(led_is_active(1399), "LED active at new expiry after retrigger");
    ASSERT(!led_is_active(1450), "LED inactive past new expiry");
}

// ── Screen name tests ───────────────────────────────────────────────────────

enum class Screen : uint8_t { HOME, ENV, GAS, INFO, TIMER };
constexpr uint8_t SCREEN_COUNT = 5;

const char* screen_name(Screen s) {
    switch (s) {
        case Screen::HOME: return "PET";
        case Screen::ENV:  return "WEATHER";
        case Screen::GAS:  return "GAS";
        case Screen::INFO: return "INFO";
        case Screen::TIMER: return "TIMER";
    }
    return "?";
}

TEST(screen_name_home) {
    ASSERT(strcmp(screen_name(Screen::HOME), "PET") == 0, "HOME -> PET");
}

TEST(screen_name_env) {
    ASSERT(strcmp(screen_name(Screen::ENV), "WEATHER") == 0, "ENV -> WEATHER");
}

TEST(screen_name_gas) {
    ASSERT(strcmp(screen_name(Screen::GAS), "GAS") == 0, "GAS -> GAS");
}

TEST(screen_name_info) {
    ASSERT(strcmp(screen_name(Screen::INFO), "INFO") == 0, "INFO -> INFO");
}

TEST(screen_name_timer) {
    ASSERT(strcmp(screen_name(Screen::TIMER), "TIMER") == 0, "TIMER -> TIMER");
}

TEST(screen_name_unknown) {
    ASSERT(strcmp(screen_name((Screen)99), "?") == 0, "Unknown screen -> ?");
}

// ── Main ────────────────────────────────────────────────────────────────────

int main() {
    printf("=== Timer Module Tests ===\n");
    RUN(timer_initial_state);
    RUN(timer_start_valid);
    RUN(timer_start_invalid_zero);
    RUN(timer_start_invalid_too_large);
    RUN(timer_start_boundary_max);
    RUN(timer_enter_setup_default);
    RUN(timer_confirm_setup_starts_running);
    RUN(timer_confirm_setup_zero_cancelled);
    RUN(timer_pause_running);
    RUN(timer_resume_from_paused);
    RUN(test_timer_clear);
    RUN(test_timer_cancel_setup);
    RUN(timer_adjust_positive);
    RUN(timer_adjust_negative);
    RUN(timer_adjust_clamp_min);
    RUN(timer_adjust_clamp_max);
    RUN(timer_update_expires);
    RUN(timer_remaining_secs_running);
    RUN(timer_remaining_secs_idle);
    RUN(timer_remaining_secs_paused);

    printf("\n=== Notify Queue Tests ===\n");
    RUN(notify_empty_initially);
    RUN(notify_push_and_current);
    RUN(notify_tick_expires);
    RUN(notify_queue_overflow_drops_oldest);
    RUN(notify_queue_truncates_title);
    RUN(notify_queue_truncates_body);

    printf("\n=== Webserver Timer POST Tests ===\n");
    RUN(webserver_timer_post_valid);
    RUN(webserver_timer_post_zero);
    RUN(webserver_timer_post_too_large);
    RUN(webserver_timer_post_boundary_max);

    printf("\n=== LED Module Tests ===\n");
    RUN(led_trigger_sets_flash_window);
    RUN(led_triggers_expire);
    RUN(led_retrigger_overwrites);

    printf("\n=== Screen Name Tests ===\n");
    RUN(screen_name_home);
    RUN(screen_name_env);
    RUN(screen_name_gas);
    RUN(screen_name_info);
    RUN(screen_name_timer);
    RUN(screen_name_unknown);

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
