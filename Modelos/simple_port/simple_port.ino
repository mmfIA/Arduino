#include <Arduino.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>
#include "lvgl_v8_port.h"
#include <max6675.h>
#include <QuickPID.h>

using namespace esp_panel::drivers;
using namespace esp_panel::board;

#define PIN_SO       11
#define PIN_CS       10
#define PIN_SCK      12
#define SSR_PIN      13
#define LCD_BL_PIN    2

MAX6675 termopar(PIN_SCK, PIN_CS, PIN_SO);
Board *board = nullptr;

float temperatura    = 0;
int   setpoint       = 50;
bool  sistema_ligado = false;

float Input, Output, Setpoint;
float Kp = 8.0, Ki = 0.05, Kd = 15.0;
QuickPID myPID(&Input, &Output, &Setpoint);

unsigned long lastRead  = 0;
unsigned long lastUI    = 0;
unsigned long lastCycle = 0;

static int bfAccumulator = 0;

static bool          tela_ligada  = true;
static int           brilho_atual = 100;
static bool          tocando      = false;
static unsigned long toque_inicio = 0;
#define TOQUE_LONGO_MS 1000

lv_obj_t *label_temp;
lv_obj_t *label_set;
lv_obj_t *label_status;
lv_obj_t *label_heat;
lv_obj_t *label_output;
lv_obj_t *label_bright;
lv_obj_t *slider_bright;
lv_obj_t *chart;
lv_chart_series_t *ser;
lv_chart_series_t *ser_set;

static void aplicar_brilho(int pct) {
    analogWrite(LCD_BL_PIN, (pct * 255) / 100);
}

static void update_chart_range() {
    int yMax = setpoint + 30;
    if ((int)temperatura > yMax - 5) yMax = (int)temperatura + 15;
    if (yMax < 60) yMax = 60;
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, yMax);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 8, 4, 6, 2, true, 40);
}

static void cb_aumentar(lv_event_t *e) {
    setpoint++;
    Setpoint = setpoint;
    update_chart_range();
}

static void cb_diminuir(lv_event_t *e) {
    if (setpoint > 20) setpoint--;
    Setpoint = setpoint;
    update_chart_range();
}

static void cb_toggle(lv_event_t *e) {
    sistema_ligado = !sistema_ligado;
    if (sistema_ligado) {
        Input         = temperatura;
        Output        = 0;
        bfAccumulator = 0;
        myPID.SetMode(myPID.Control::automatic);
    } else {
        myPID.SetMode(myPID.Control::manual);
        Output        = 0;
        bfAccumulator = 0;
        digitalWrite(SSR_PIN, LOW);
    }
}

static void cb_brightness(lv_event_t *e) {
    lv_obj_t *sl = lv_event_get_target(e);
    brilho_atual = lv_slider_get_value(sl);
    if (tela_ligada) aplicar_brilho(brilho_atual);
    char buf[20];
    snprintf(buf, sizeof(buf), "Brilho: %d%%", brilho_atual);
    lv_label_set_text(label_bright, buf);
}

static void cb_toque_press(lv_event_t *e) {
    tocando      = true;
    toque_inicio = millis();
}

static void cb_toque_release(lv_event_t *e) {
    tocando = false;
}

void setup() {
    Serial.begin(115200);

    pinMode(SSR_PIN, OUTPUT);
    digitalWrite(SSR_PIN, LOW);

    board = new Board();
    board->init();
    board->begin();

    analogWrite(LCD_BL_PIN, 255);

    lvgl_port_init(board->getLCD(), board->getTouch());

    Setpoint = setpoint;
    Input    = 25.0f;
    Output   = 0.0f;

    myPID.SetTunings(Kp, Ki, Kd);
    myPID.SetOutputLimits(0, 100);
    myPID.SetSampleTimeUs(500000);
    myPID.SetDerivativeMode(myPID.dMode::dOnMeas);
    myPID.SetProportionalMode(myPID.pMode::pOnError);
    myPID.SetAntiWindupMode(myPID.iAwMode::iAwClamp);
    myPID.SetMode(myPID.Control::manual);

    lvgl_port_lock(-1);

    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);

    lv_obj_add_event_cb(scr, cb_toque_press,   LV_EVENT_PRESSED,  NULL);
    lv_obj_add_event_cb(scr, cb_toque_release, LV_EVENT_RELEASED, NULL);

    label_temp = lv_label_create(scr);
    lv_obj_align(label_temp, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_set_style_text_color(label_temp, lv_color_white(), 0);
    lv_label_set_text(label_temp, "TEMP: --.- C");

    label_set = lv_label_create(scr);
    lv_obj_align(label_set, LV_ALIGN_TOP_LEFT, 10, 35);
    lv_obj_set_style_text_color(label_set, lv_palette_main(LV_PALETTE_CYAN), 0);
    lv_label_set_text(label_set, "SET:  -- C");

    label_status = lv_label_create(scr);
    lv_obj_align(label_status, LV_ALIGN_TOP_LEFT, 10, 60);
    lv_obj_set_style_text_color(label_status, lv_palette_main(LV_PALETTE_GREY), 0);
    lv_label_set_text(label_status, "OFF");

    label_output = lv_label_create(scr);
    lv_obj_align(label_output, LV_ALIGN_TOP_LEFT, 10, 85);
    lv_obj_set_style_text_color(label_output, lv_palette_main(LV_PALETTE_ORANGE), 0);
    lv_label_set_text(label_output, "OUT: 0%");

    label_heat = lv_label_create(scr);
    lv_obj_align(label_heat, LV_ALIGN_TOP_LEFT, 10, 110);
    lv_obj_set_style_text_color(label_heat, lv_palette_main(LV_PALETTE_RED), 0);
    lv_label_set_text(label_heat, "");

    label_bright = lv_label_create(scr);
    lv_obj_align(label_bright, LV_ALIGN_TOP_LEFT, 10, 138);
    lv_obj_set_style_text_color(label_bright, lv_color_white(), 0);
    lv_label_set_text(label_bright, "Brilho: 100%");

    slider_bright = lv_slider_create(scr);
    lv_obj_set_size(slider_bright, 175, 14);
    lv_obj_align(slider_bright, LV_ALIGN_TOP_LEFT, 10, 162);
    lv_slider_set_range(slider_bright, 10, 100);
    lv_slider_set_value(slider_bright, 100, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider_bright, cb_brightness, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_set_style_bg_color(slider_bright, lv_palette_main(LV_PALETTE_BLUE), LV_PART_INDICATOR | 0);
    lv_obj_set_style_bg_color(slider_bright, lv_color_white(), LV_PART_KNOB | 0);

    lv_obj_t *btn_plus = lv_btn_create(scr);
    lv_obj_set_size(btn_plus, 60, 50);
    lv_obj_align(btn_plus, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_add_event_cb(btn_plus, cb_aumentar, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_plus = lv_label_create(btn_plus);
    lv_label_set_text(lbl_plus, "+");
    lv_obj_center(lbl_plus);

    lv_obj_t *btn_minus = lv_btn_create(scr);
    lv_obj_set_size(btn_minus, 60, 50);
    lv_obj_align(btn_minus, LV_ALIGN_BOTTOM_LEFT, 80, -10);
    lv_obj_add_event_cb(btn_minus, cb_diminuir, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_minus = lv_label_create(btn_minus);
    lv_label_set_text(lbl_minus, "-");
    lv_obj_center(lbl_minus);

    lv_obj_t *btn_toggle = lv_btn_create(scr);
    lv_obj_set_size(btn_toggle, 110, 50);
    lv_obj_align(btn_toggle, LV_ALIGN_BOTTOM_LEFT, 150, -10);
    lv_obj_add_event_cb(btn_toggle, cb_toggle, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(btn_toggle, lv_palette_main(LV_PALETTE_GREEN), 0);
    lv_obj_t *lbl_toggle = lv_label_create(btn_toggle);
    lv_label_set_text(lbl_toggle, "ON / OFF");
    lv_obj_center(lbl_toggle);

    chart = lv_chart_create(scr);
    lv_obj_set_size(chart, 295, 220);
    lv_obj_align(chart, LV_ALIGN_RIGHT_MID, -5, 0);
    lv_obj_set_style_bg_color(chart, lv_color_make(15, 15, 15), 0);
    lv_obj_set_style_border_color(chart, lv_color_white(), 0);
    lv_obj_set_style_border_width(chart, 1, 0);

    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, 60);
    lv_chart_set_div_line_count(chart, 5, 6);

    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_X, 8, 4, 6, 1, true, 20);
    lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 8, 4, 6, 2, true, 40);

    ser     = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_RED),  LV_CHART_AXIS_PRIMARY_Y);
    ser_set = lv_chart_add_series(chart, lv_palette_main(LV_PALETTE_BLUE), LV_CHART_AXIS_PRIMARY_Y);

    update_chart_range();

    lvgl_port_unlock();

    Serial.println("VERSAO A — analogWrite.");
}

void loop() {
    unsigned long now = millis();

    if (tocando && (now - toque_inicio >= TOQUE_LONGO_MS)) {
        tocando     = false;
        tela_ligada = !tela_ligada;
        aplicar_brilho(tela_ligada ? brilho_atual : 0);
    }

    if (now - lastRead >= 500) {
        lastRead = now;
        float t = termopar.readCelsius();
        if (!isnan(t) && t > -10.0f && t < 500.0f) {
            temperatura = t;
            Input       = t;
        }
    }

    bool protecao_ativa = (temperatura > (float)(setpoint + 25));
    if (protecao_ativa) digitalWrite(SSR_PIN, LOW);

    if (sistema_ligado) myPID.Compute();

    if (now - lastCycle >= 100) {
        lastCycle = now;

        if (sistema_ligado && !protecao_ativa) {
            bfAccumulator += (int)Output;
            bool heat = false;
            if (bfAccumulator >= 100) {
                bfAccumulator -= 100;
                heat = true;
            }
            digitalWrite(SSR_PIN, heat ? HIGH : LOW);

            lvgl_port_lock(-1);
            lv_label_set_text(label_heat, heat ? "AQUECENDO" : "");
            lv_obj_set_style_text_color(label_heat, lv_palette_main(LV_PALETTE_RED), 0);
            lvgl_port_unlock();

        } else {
            bfAccumulator = 0;
            digitalWrite(SSR_PIN, LOW);

            lvgl_port_lock(-1);
            if (protecao_ativa) {
                lv_label_set_text(label_heat, "! PROTECAO");
                lv_obj_set_style_text_color(label_heat, lv_palette_main(LV_PALETTE_YELLOW), 0);
            } else {
                lv_label_set_text(label_heat, "");
            }
            lvgl_port_unlock();
        }
    }

    if (now - lastUI >= 500) {
        lastUI = now;

        char buf_temp[24], buf_set[20], buf_out[16];
        snprintf(buf_temp, sizeof(buf_temp), "TEMP: %.1f C", temperatura);
        snprintf(buf_set,  sizeof(buf_set),  "SET:  %d C",   setpoint);
        snprintf(buf_out,  sizeof(buf_out),  "OUT:  %.0f%%", Output);

        lvgl_port_lock(-1);

        lv_label_set_text(label_temp,   buf_temp);
        lv_label_set_text(label_set,    buf_set);
        lv_label_set_text(label_output, buf_out);

        if (!sistema_ligado) {
            lv_label_set_text(label_status, "OFF");
            lv_obj_set_style_text_color(label_status, lv_palette_main(LV_PALETTE_GREY), 0);
        } else if (protecao_ativa) {
            lv_label_set_text(label_status, "PROTECAO");
            lv_obj_set_style_text_color(label_status, lv_palette_main(LV_PALETTE_YELLOW), 0);
        } else {
            lv_label_set_text(label_status, "PID ATIVO");
            lv_obj_set_style_text_color(label_status, lv_palette_main(LV_PALETTE_GREEN), 0);
        }

        update_chart_range();
        lv_chart_set_next_value(chart, ser,     (lv_coord_t)temperatura);
        lv_chart_set_next_value(chart, ser_set, (lv_coord_t)setpoint);
        lv_chart_refresh(chart);

        lvgl_port_unlock();

        Serial.printf("T=%.1f SP=%d OUT=%.0f\n", temperatura, setpoint, Output);
    }
}