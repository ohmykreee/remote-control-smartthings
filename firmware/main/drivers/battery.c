#include "battery.h"

#include "board.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

static const char *TAG = "battery";

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static float s_volts = 0.0f;
static int s_percent = 0;
static bool s_ready;

esp_err_t battery_init(void)
{
    adc_oneshot_unit_init_cfg_t unit = {
        .unit_id = ADC_UNIT_1,
        .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    esp_err_t err = adc_oneshot_new_unit(&unit, &s_adc);
    if (err != ESP_OK) return err;
    adc_oneshot_chan_cfg_t ch = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    err = adc_oneshot_config_channel(s_adc, ADC_CHANNEL_0, &ch);
    if (err != ESP_OK) return err;

    adc_cali_curve_fitting_config_t cali = {
        .unit_id = ADC_UNIT_1,
        .chan = ADC_CHANNEL_0,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali, &s_cali) != ESP_OK) {
        ESP_LOGW(TAG, "no calibration, using raw scaling");
        s_cali = NULL;
    }
    s_ready = true;
    return ESP_OK;
}

static int volts_to_percent(float v)
{
    static const float kVolts[] = {3.30f, 3.45f, 3.55f, 3.65f, 3.72f, 3.78f, 3.85f, 3.95f, 4.05f, 4.20f};
    static const int kPercent[] = {0, 3, 8, 18, 30, 45, 60, 78, 90, 100};
    const int n = (int)(sizeof(kVolts) / sizeof(kVolts[0]));
    if (v <= kVolts[0]) return 0;
    if (v >= kVolts[n - 1]) return 100;
    for (int i = 1; i < n; i++) {
        if (v <= kVolts[i]) {
            const float span = kVolts[i] - kVolts[i - 1];
            const float t = (v - kVolts[i - 1]) / (span > 0 ? span : 1);
            return (int)(kPercent[i - 1] + t * (kPercent[i] - kPercent[i - 1]) + 0.5f);
        }
    }
    return 100;
}

void battery_read(float *volts, int *percent)
{
    if (s_ready) {
        int raw = 0, mv = 0;
        if (adc_oneshot_read(s_adc, ADC_CHANNEL_0, &raw) == ESP_OK && raw > 0) {
            if (s_cali) {
                adc_cali_raw_to_voltage(s_cali, raw, &mv);
            } else {
                mv = raw * 3300 / 4095;
            }
            /* 200K / 100K divider: pack = pin * 3 */
            const float v = (float)mv / 1000.0f * 3.0f;
            if (v > 2.5f && v < 4.6f) {
                s_volts = s_volts > 0 ? s_volts * 0.6f + v * 0.4f : v;
                s_percent = volts_to_percent(s_volts);
            }
        }
    }
    if (volts) *volts = s_volts;
    if (percent) *percent = s_percent;
}

float battery_volts(void)
{
    return s_volts;
}

int battery_percent(void)
{
    return s_percent;
}
